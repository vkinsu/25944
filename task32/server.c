#define __EXTENSIONS__ 1
#define _DEFAULT_SOURCE 1
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "task32.sock"
#define MAX_CLIENTS 32
#define BUFFER_SIZE 128

static volatile sig_atomic_t stopped = 0;

static void io_signal(int signal_number)
{
    (void)signal_number;
}

static void stop_server(int signal_number)
{
    (void)signal_number;
    stopped = 1;
}

static int set_async(int fd)
{
    int flags = fcntl(fd, F_GETFL);

    if (flags == -1)
        return -1;

    if (fcntl(fd, F_SETOWN, (int)getpid()) == -1)
        return -1;

    return fcntl(fd, F_SETFL, flags | O_NONBLOCK | FASYNC);
}

static int write_all(int fd, const char *data, size_t length)
{
    size_t written = 0;

    while (written < length) {
        ssize_t n = write(fd, data + written, length - written);

        if (n == -1 && errno == EINTR)
            continue;

        if (n <= 0)
            return -1;

        written += (size_t)n;
    }

    return 0;
}

int main(void)
{
    int listener = -1;
    int clients[MAX_CLIENTS];
    int status = 1;
    int bound = 0;
    int i;

    struct sockaddr_un address;
    struct sigaction action;
    sigset_t blocked, old_mask, wait_mask;
    char buffer[BUFFER_SIZE];

    for (i = 0; i < MAX_CLIENTS; i++)
        clients[i] = -1;

    memset(&action, 0, sizeof(action));
    sigemptyset(&action.sa_mask);

    action.sa_handler = io_signal;

    if (sigaction(SIGIO, &action, NULL) == -1) {
        perror("sigaction SIGIO");
        return 1;
    }

    action.sa_handler = stop_server;

    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1) {
        perror("sigaction stop");
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);

    sigemptyset(&blocked);
    sigaddset(&blocked, SIGIO);
    sigaddset(&blocked, SIGINT);
    sigaddset(&blocked, SIGTERM);

    if (sigprocmask(SIG_BLOCK, &blocked, &old_mask) == -1) {
        perror("sigprocmask");
        return 1;
    }

    wait_mask = old_mask;
    sigdelset(&wait_mask, SIGIO);
    sigdelset(&wait_mask, SIGINT);
    sigdelset(&wait_mask, SIGTERM);

    listener = socket(AF_UNIX, SOCK_STREAM, 0);

    if (listener == -1) {
        perror("socket");
        goto cleanup;
    }

    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, SOCKET_PATH);

    if (bind(listener, (struct sockaddr *)&address,
             sizeof(address)) == -1) {
        perror("bind");
        goto cleanup;
    }

    bound = 1;

    if (listen(listener, MAX_CLIENTS) == -1 ||
        set_async(listener) == -1) {
        perror("listen/fcntl");
        goto cleanup;
    }

    fprintf(stderr,
            "Server is waiting for clients (SIGIO)...\n");

    while (!stopped) {
        int activity = 0;

        for (;;) {
            int slot = -1;
            int fd;

            for (i = 0; i < MAX_CLIENTS; i++) {
                if (clients[i] == -1) {
                    slot = i;
                    break;
                }
            }

            if (slot == -1)
                break;

            fd = accept(listener, NULL, NULL);

            if (fd == -1) {
                if (errno != EAGAIN &&
                    errno != EWOULDBLOCK &&
                    errno != EINTR)
                    perror("accept");

                break;
            }

            if (set_async(fd) == -1) {
                perror("fcntl client");
                close(fd);
                continue;
            }

            clients[slot] = fd;
            activity = 1;

            fprintf(stderr,
                    "Client connected (slot %d)\n", slot + 1);
        }

        for (i = 0; i < MAX_CLIENTS; i++) {
            ssize_t n;
            size_t j;

            if (clients[i] == -1)
                continue;

            n = read(clients[i], buffer, sizeof(buffer));

            if (n > 0) {
                for (j = 0; j < (size_t)n; j++) {
                    buffer[j] = (char)toupper(
                        (unsigned char)buffer[j]);
                }

                if (write_all(STDOUT_FILENO, buffer,
                              (size_t)n) == -1) {
                    perror("write stdout");
                    goto cleanup;
                }

                activity = 1;
            } else if (n == 0) {
                fprintf(stderr,
                        "Client disconnected (slot %d)\n",
                        i + 1);

                close(clients[i]);
                clients[i] = -1;
                activity = 1;
            } else if (errno != EAGAIN &&
                       errno != EWOULDBLOCK &&
                       errno != EINTR) {
                perror("read");

                close(clients[i]);
                clients[i] = -1;
                activity = 1;
            }
        }

        if (!activity && !stopped)
            sigsuspend(&wait_mask);
    }

    status = 0;

cleanup:
    for (i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i] != -1)
            close(clients[i]);
    }

    if (listener != -1)
        close(listener);

    if (bound)
        unlink(SOCKET_PATH);

    sigprocmask(SIG_SETMASK, &old_mask, NULL);

    return status;
}
