#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <unistd.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "task31.sock"
#define MAX_CLIENTS 32
#define BUFFER_SIZE 128

static volatile sig_atomic_t stopped = 0;

static void stop_server(int signal_number)
{
    (void)signal_number;
    stopped = 1;
}

static int set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL);
    if (flags == -1)
        return -1;

    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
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
    int result = 1;
    int bound = 0;
    int i;

    struct sockaddr_un address;
    struct sigaction action;
    struct pollfd fds[MAX_CLIENTS + 1];

    char buffer[BUFFER_SIZE];

    memset(&action, 0, sizeof(action));
    action.sa_handler = stop_server;
    sigemptyset(&action.sa_mask);

    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1) {
        perror("sigaction");
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);

    listener = socket(AF_UNIX, SOCK_STREAM, 0);

    if (listener == -1) {
        perror("socket");
        return 1;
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
        set_nonblocking(listener) == -1) {
        perror("listen/fcntl");
        goto cleanup;
    }

    fds[0].fd = listener;
    fds[0].events = POLLIN;
    fds[0].revents = 0;

    for (i = 1; i <= MAX_CLIENTS; i++) {
        fds[i].fd = -1;
        fds[i].events = POLLIN;
        fds[i].revents = 0;
    }

    fprintf(stderr, "Server is waiting for clients...\n");

    while (!stopped) {
        int free_slot = -1;
        int ready;

        for (i = 1; i <= MAX_CLIENTS; i++) {
            if (fds[i].fd == -1) {
                free_slot = i;
                break;
            }
        }

        fds[0].events = free_slot != -1 ? POLLIN : 0;

        ready = poll(fds, MAX_CLIENTS + 1, -1);

        if (ready == -1) {
            if (errno == EINTR)
                continue;

            perror("poll");
            goto close_clients;
        }

        if (stopped)
            break;

        if (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) {
            fprintf(stderr, "Listening socket error\n");
            goto close_clients;
        }

        if (free_slot != -1 && (fds[0].revents & POLLIN)) {
            int client = accept(listener, NULL, NULL);

            if (client == -1) {
                if (errno != EINTR &&
                    errno != EAGAIN &&
                    errno != EWOULDBLOCK)
                    perror("accept");
            } else if (set_nonblocking(client) == -1) {
                perror("fcntl client");
                close(client);
            } else {
                fds[free_slot].fd = client;
                fds[free_slot].events = POLLIN;
                fds[free_slot].revents = 0;

                fprintf(stderr,
                        "Client connected (slot %d)\n",
                        free_slot);
            }
        }

        for (i = 1; i <= MAX_CLIENTS; i++) {
            ssize_t count;
            size_t j;

            if (fds[i].fd == -1)
                continue;

            if (!(fds[i].revents &
                  (POLLIN | POLLHUP | POLLERR | POLLNVAL)))
                continue;

            if (fds[i].revents & POLLNVAL) {
                close(fds[i].fd);
                fds[i].fd = -1;
                continue;
            }

            count = read(fds[i].fd, buffer, sizeof(buffer));

            if (count > 0) {
                for (j = 0; j < (size_t)count; j++) {
                    buffer[j] = (char)toupper(
                        (unsigned char)buffer[j]);
                }

                if (write_all(STDOUT_FILENO, buffer,
                              (size_t)count) == -1) {
                    perror("write stdout");
                    goto close_clients;
                }
            } else if (count == 0) {
                fprintf(stderr,
                        "Client disconnected (slot %d)\n", i);

                close(fds[i].fd);
                fds[i].fd = -1;
            } else if (errno != EINTR &&
                       errno != EAGAIN &&
                       errno != EWOULDBLOCK) {
                perror("read");
                close(fds[i].fd);
                fds[i].fd = -1;
            }
        }
    }

    result = 0;

close_clients:
    for (i = 1; i <= MAX_CLIENTS; i++) {
        if (fds[i].fd != -1)
            close(fds[i].fd);
    }

cleanup:
    if (listener != -1)
        close(listener);

    if (bound)
        unlink(SOCKET_PATH);

    return result;
}
