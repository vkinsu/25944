#include "msocket.h"
#include <ctype.h>
#include <fcntl.h>
#include <sys/ioctl.h>

#ifdef __sun
#include <sys/filio.h>
#endif

#define MAX_CLIENTS 64

static volatile sig_atomic_t ready = 1;

static void on_io(int sig)
{
    (void)sig;
    ready = 1;
}

static void stop_server(int sig)
{
    unlink(SOCKET_PATH);
    _exit(128 + sig);
}

static int enable_async(int fd)
{
    int one = 1;
    pid_t pid = getpid();

    int flags = fcntl(fd, F_GETFL);

    if (flags < 0 ||
        fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0)
        return -1;

    if (ioctl(fd, FIOSETOWN, &pid) < 0)
        return -1;

    return ioctl(fd, FIOASYNC, &one);
}

static int would_block(void)
{
    return errno == EAGAIN || errno == EWOULDBLOCK;
}

static int serve(int listener, const sigset_t *mask)
{
    int clients[MAX_CLIENTS];
    int count = 0;
    unsigned char buf[256];

    for (;;) {
        while (!ready)
            sigsuspend(mask);

        ready = 0;

        while (count < MAX_CLIENTS) {
            int fd = accept(listener, NULL, NULL);

            if (fd < 0) {
                if (would_block())
                    break;

                if (errno == EINTR || errno == ECONNABORTED)
                    continue;

                perror("accept");
                return 1;
            }

            if (enable_async(fd) < 0) {
                perror("ioctl client");
                close(fd);
                return 1;
            }

            clients[count++] = fd;
        }

        for (int i = count - 1; i >= 0; --i) {

            ssize_t n = read(clients[i], buf, sizeof(buf));

            if (n < 0 && would_block())
                continue;

            ready = 1;

            if (n < 0 && errno == EINTR)
                continue;

            if (n <= 0) {
                if (n < 0)
                    perror("read");

                close(clients[i]);
                clients[i] = clients[--count];

                continue;
            }

            for (ssize_t j = 0; j < n; ++j) {
                buf[j] = (unsigned char)toupper(buf[j]);
            }

            if (write_all(STDOUT_FILENO, buf, (size_t)n) < 0) {
                perror("stdout");
                return 1;
            }
        }
    }
}

int main(void)
{
    sigset_t blocked, mask;
    struct sigaction action = {0};

    sigemptyset(&blocked);
    sigaddset(&blocked, SIGIO);

    sigemptyset(&action.sa_mask);
    action.sa_handler = on_io;

    if (sigprocmask(SIG_BLOCK, &blocked, &mask) < 0 ||
        sigaction(SIGIO, &action, NULL) < 0) {
        perror("SIGIO");
        return 1;
    }

    sigdelset(&mask, SIGIO);

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if (fd < 0) {
        perror("socket");
        return 1;
    }

    if (bind(fd, (const struct sockaddr *)&addr,
             sizeof(addr)) < 0) {
        perror("bind");
        close(fd);
        return 1;
    }

    action.sa_handler = stop_server;

    sigaction(SIGINT, &action, NULL);
    sigaction(SIGTERM, &action, NULL);
    sigaction(SIGHUP, &action, NULL);

    signal(SIGPIPE, SIG_IGN);

    int status = 1;

    if (listen(fd, MAX_CLIENTS) < 0) {
        perror("listen");
    }
    else if (enable_async(fd) < 0) {
        perror("ioctl server");
    }
    else {
        fprintf(stderr, "Server ready\n");
        status = serve(fd, &mask);
    }

    close(fd);
    unlink(SOCKET_PATH);

    return status;
}
