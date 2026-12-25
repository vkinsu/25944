#include "common.h"
#include <aio.h>
#include <ctype.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#ifdef __sun
#include <sys/ioctl.h>
#include <sys/filio.h>
#endif

static void stop_server(int sig)
{
    (void)sig;
    unlink(SOCKET_PATH);
    _exit(0);
}

static int open_listener(void)
{
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == -1) {
        perror("socket");
        return -1;
    }

    struct sockaddr_un address = {0};
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, SOCKET_PATH);
    if (bind(fd, (struct sockaddr *)&address, sizeof address) == -1) {
        perror("bind " SOCKET_PATH);
        close(fd);
        return -1;
    }

    if (listen(fd, SOMAXCONN) == -1) {
        perror("listen");
        close(fd);
        unlink(SOCKET_PATH);
        return -1;
    }

    struct sigaction action = {0};
    action.sa_handler = stop_server;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1) {
        perror("sigaction");
        close(fd);
        unlink(SOCKET_PATH);
        return -1;
    }
    return fd;
}

#define MAX_CLIENTS 64

struct client {
    struct aiocb request;
    char buffer[256];
    int active;
};

static int start_read(struct client *client, int fd)
{
    memset(&client->request, 0, sizeof client->request);
    client->request.aio_fildes = fd;
    client->request.aio_buf = client->buffer;
    client->request.aio_nbytes = sizeof client->buffer;
    client->request.aio_sigevent.sigev_notify = SIGEV_SIGNAL;
    client->request.aio_sigevent.sigev_signo = SIGUSR1;
    if (aio_read(&client->request) == -1) {
        perror("aio_read");
        return -1;
    }
    client->active = 1;
    return 0;
}

static int enable_listener_notifications(int fd)
{
    int flags = fcntl(fd, F_GETFL);
    if (flags == -1 || fcntl(fd, F_SETOWN, (int)getpid()) == -1)
        return -1;
#ifdef __sun
    int enabled = 1;
    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1)
        return -1;
    return ioctl(fd, FIOASYNC, &enabled);
#else
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK | O_ASYNC);
#endif
}

static int accept_clients(int listener, struct client clients[MAX_CLIENTS])
{
    for (int index = 0; index < MAX_CLIENTS; ++index) {
        if (clients[index].active)
            continue;
        int fd;
        do {
            fd = accept(listener, NULL, NULL);
        } while (fd == -1 && errno == EINTR);

        if (fd == -1) {
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                return 0;
            if (errno == ECONNABORTED)
                continue;
            perror("accept");
            return -1;
        }

        int flags = fcntl(fd, F_GETFL);
        if (flags == -1 ||
            ((flags & O_NONBLOCK) && fcntl(fd, F_SETFL, flags & ~O_NONBLOCK) == -1)) {
            perror("fcntl client");
            close(fd);
            return -1;
        }
        if (start_read(&clients[index], fd) == -1) {
            close(fd);
            return -1;
        }
    }
    return 0;
}

static int finish_read(struct client *client)
{
    int error = aio_error(&client->request);
    if (error == EINPROGRESS)
        return 0;
    if (error == -1) {
        perror("aio_error");
        return -1;
    }

    int fd = client->request.aio_fildes;
    ssize_t count = aio_return(&client->request);
    client->active = 0;
    if (error != 0 || count <= 0) {
        if (error != 0) {
            errno = error;
            perror("aio read");
        } else if (count < 0) {
            perror("aio_return");
        }
        close(fd);
        return 0;
    }

    for (ssize_t index = 0; index < count; ++index)
        client->buffer[index] = toupper((unsigned char)client->buffer[index]);
    if (write_all(STDOUT_FILENO, client->buffer, count) == -1) {
        perror("write stdout");
        close(fd);
        return -1;
    }

    if (start_read(client, fd) == -1) {
        close(fd);
        return -1;
    }
    return 0;
}

static int serve(int listener)
{
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGIO);
    sigaddset(&signals, SIGUSR1);
    if (sigprocmask(SIG_BLOCK, &signals, NULL) == -1 ||
        enable_listener_notifications(listener) == -1) {
        perror("signal setup");
        return 1;
    }

    static struct client clients[MAX_CLIENTS];
    for (;;) {
        for (int index = 0; index < MAX_CLIENTS; ++index)
            if (clients[index].active && finish_read(&clients[index]) == -1)
                return 1;

        if (accept_clients(listener, clients) == -1)
            return 1;

        if (sigwaitinfo(&signals, NULL) == -1 && errno != EINTR) {
            perror("sigwaitinfo");
            return 1;
        }
    }
}

int main(void)
{
    int listener = open_listener();
    if (listener == -1)
        return 1;
    int result = serve(listener);
    close(listener);
    unlink(SOCKET_PATH);
    return result;
}
