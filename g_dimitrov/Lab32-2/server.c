#define _POSIX_C_SOURCE 200112L
#define __EXTENSIONS__ 1
#define _DEFAULT_SOURCE 1
#include <aio.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#define SOCKET_PATH "task32.sock"
#define MAX_CLIENTS 64
#define BUFFER_SIZE 64
#define AIO_SIGNAL SIGUSR1

#ifdef __sun
#define ASYNC_FLAG FASYNC
#else
#define ASYNC_FLAG O_ASYNC
#endif

struct client {
    int fd;
    struct aiocb request;
    unsigned char buffer[BUFFER_SIZE];
    size_t length;
    int pending;
    int eof;
};

static void notification(int signo, siginfo_t *info, void *context)
{
    (void)signo;
    (void)info;
    (void)context;
}

static int open_listener(void)
{
    struct sockaddr_un address;
    int fd, flags;

    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == -1)
        return -1;

    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, SOCKET_PATH);
    if (bind(fd, (struct sockaddr *)&address, sizeof(address)) == -1) {
        close(fd);
        return -1;
    }

    flags = fcntl(fd, F_GETFL);
    if (flags == -1 || listen(fd, MAX_CLIENTS) == -1 ||
        fcntl(fd, F_SETOWN, getpid()) == -1 ||
        fcntl(fd, F_SETFL, flags | O_NONBLOCK | ASYNC_FLAG) == -1) {
        int error = errno;
        close(fd);
        unlink(SOCKET_PATH);
        errno = error;
        return -1;
    }
    return fd;
}

static int queue_read(struct client *client)
{
    struct aiocb *request = &client->request;

    memset(request, 0, sizeof(*request));
    request->aio_fildes = client->fd;
    request->aio_buf = client->buffer + client->length;
    request->aio_nbytes = sizeof(client->buffer) - client->length;
    request->aio_sigevent.sigev_notify = SIGEV_SIGNAL;
    request->aio_sigevent.sigev_signo = AIO_SIGNAL;

    if (aio_read(request) == -1) {
        perror("aio_read");
        return -1;
    }
    client->pending = 1;
    return 0;
}

static int collect_read(struct client *client, struct timespec *start,
                        int *started)
{
    int error = aio_error(&client->request);
    ssize_t count, i;
    size_t offset = client->length;

    if (error == EINPROGRESS)
        return 0;

    count = aio_return(&client->request);
    client->pending = 0;
    if (error != 0 || count < 0) {
        if (error > 0)
            errno = error;
        perror("aio_read completion");
        return -1;
    }

    if (count == 0) {
        client->eof = 1;
        return 1;
    }

    if (!*started) {
        if (clock_gettime(CLOCK_MONOTONIC, start) == -1) {
            perror("clock_gettime");
            return -1;
        }
        *started = 1;
    }

    for (i = 0; i < count; i++) {
        unsigned char ch = client->buffer[offset + (size_t)i];
        if (isprint(ch) || ch == '\n')
            client->buffer[client->length++] = (unsigned char)toupper(ch);
    }
    return 1;
}

static int print_message(struct client *client)
{
    unsigned char *newline = memchr(client->buffer, '\n', client->length);
    size_t count = 0;

    if (newline != NULL)
        count = (size_t)(newline - client->buffer) + 1;
    else if (client->eof || client->length == sizeof(client->buffer))
        count = client->length;

    if (count == 0)
        return 0;

    if (fwrite(client->buffer, 1, count, stdout) != count ||
        (client->eof && newline == NULL && putchar('\n') == EOF) ||
        fflush(stdout) == EOF) {
        perror("stdout");
        return -1;
    }

    client->length -= count;
    memmove(client->buffer, client->buffer + count, client->length);
    return 1;
}

static void close_client(struct client *client)
{
    if (client->pending) {
        const struct aiocb *list[] = { &client->request };
        aio_cancel(client->fd, &client->request);
        shutdown(client->fd, SHUT_RDWR);
        while (aio_error(&client->request) == EINPROGRESS)
            aio_suspend(list, 1, NULL);
        aio_return(&client->request);
    }
    close(client->fd);
    memset(client, 0, sizeof(*client));
    client->fd = -1;
}

static int stop_pending(void)
{
    sigset_t pending;
    if (sigpending(&pending) == -1)
        return 1;
    return sigismember(&pending, SIGTERM) || sigismember(&pending, SIGINT) ||
           sigismember(&pending, SIGHUP) || sigismember(&pending, SIGQUIT);
}

int main(int argc, char **argv)
{
    const int events[] = {SIGIO, AIO_SIGNAL, SIGTERM, SIGINT, SIGHUP, SIGQUIT};
    struct client clients[MAX_CLIENTS] = {{0}};
    struct sigaction action;
    struct timespec start, end;
    sigset_t signals;
    int listener, fd, flags, error, signo, i, step, slot, first, next = 0;
    int accepted = 0, active = 0, started = 0, limit = 0, progress;
    int result = EXIT_SUCCESS;
    double elapsed = 0.0;

    if (argc == 2) {
        char *end_arg;
        long count = strtol(argv[1], &end_arg, 10);
        if (end_arg != argv[1] && *end_arg == '\0' &&
            count > 0 && count <= 1000000)
            limit = (int)count;
    }
    if (argc > 2 || (argc == 2 && limit == 0)) {
        fprintf(stderr, "Usage: %s [number_of_clients]\n", argv[0]);
        return EXIT_FAILURE;
    }

    sigemptyset(&signals);
    for (i = 0; i < (int)(sizeof(events) / sizeof(events[0])); i++)
        sigaddset(&signals, events[i]);
    error = pthread_sigmask(SIG_BLOCK, &signals, NULL);
    if (error != 0) {
        fprintf(stderr, "pthread_sigmask: %s\n", strerror(error));
        return EXIT_FAILURE;
    }

    memset(&action, 0, sizeof(action));
    action.sa_sigaction = notification;
    action.sa_flags = SA_SIGINFO;
    action.sa_mask = signals;
    for (i = 0; i < (int)(sizeof(events) / sizeof(events[0])); i++) {
        if (sigaction(events[i], &action, NULL) == -1) {
            perror("sigaction");
            return EXIT_FAILURE;
        }
    }
    signal(SIGPIPE, SIG_IGN);

    for (i = 0; i < MAX_CLIENTS; i++)
        clients[i].fd = -1;
    listener = open_listener();
    if (listener == -1) {
        perror("listener setup");
        return EXIT_FAILURE;
    }

    while (!stop_pending() && !(limit && accepted == limit && !active)) {
        progress = 0;
        if (!limit || accepted < limit) {
            fd = accept(listener, NULL, NULL);
            if (fd >= 0) {
                progress = 1;
                for (slot = 0; slot < MAX_CLIENTS && clients[slot].fd != -1; slot++)
                    ;
                if (slot == MAX_CLIENTS) {
                    close(fd);
                } else {
                    flags = fcntl(fd, F_GETFL);
                    if (flags == -1 ||
                        fcntl(fd, F_SETFL, flags & ~(O_NONBLOCK | ASYNC_FLAG)) == -1) {
                        perror("client flags");
                        close(fd);
                        result = EXIT_FAILURE;
                        break;
                    }
                    clients[slot].fd = fd;
                    if (queue_read(&clients[slot]) == -1) {
                        result = EXIT_FAILURE;
                        break;
                    }
                    accepted++;
                    active++;
                }
            } else if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
                perror("accept");
                result = EXIT_FAILURE;
                break;
            }
        }

        first = next;
        for (i = 0; i < MAX_CLIENTS; i++) {
            struct client *client;
            slot = (first + i) % MAX_CLIENTS;
            client = &clients[slot];
            if (client->fd == -1)
                continue;

            if (client->pending) {
                step = collect_read(client, &start, &started);
                if (step < 0)
                    goto failure;
                if (step == 0)
                    continue;
                progress = 1;
            }

            step = print_message(client);
            if (step < 0)
                goto failure;
            if (step > 0) {
                next = (slot + 1) % MAX_CLIENTS;
                progress = 1;
            } else if (client->eof) {
                close_client(client);
                active--;
                if (started && active == 0)
                    clock_gettime(CLOCK_MONOTONIC, &end);
                progress = 1;
            } else if (queue_read(client) == -1) {
                goto failure;
            }
        }

        if (!progress) {
            error = sigwait(&signals, &signo);
            if (error != 0) {
                fprintf(stderr, "sigwait: %s\n", strerror(error));
                goto failure;
            }
            if (signo != SIGIO && signo != AIO_SIGNAL)
                break;
        }
    }
    goto done;

failure:
    result = EXIT_FAILURE;

done:
    if (started) {
        if (active > 0)
            clock_gettime(CLOCK_MONOTONIC, &end);
        elapsed = (end.tv_sec - start.tv_sec) +
                  (end.tv_nsec - start.tv_nsec) / 1000000000.0;
    }
    close(listener);
    unlink(SOCKET_PATH);
    for (i = 0; i < MAX_CLIENTS; i++)
        if (clients[i].fd != -1)
            close_client(&clients[i]);

    printf("Lab32 (AIO) время выполнения: %.6f с\n", elapsed);
    return result;
}