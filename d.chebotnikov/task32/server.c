#include <sys/socket.h>
#include <sys/un.h>
#include <sys/file.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MAX_CLIENTS 128

static volatile sig_atomic_t stopped = 0;

static void input_ready(int signal_number)
{
    (void)signal_number;
}

static void stop_server(int signal_number)
{
    (void)signal_number;
    stopped = 1;
}

static int make_asynchronous(int fd)
{
    int flags;

    if (fcntl(fd, F_SETOWN, getpid()) == -1)
        return -1;
    flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1)
        return -1;
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK | FASYNC);
}

static int print_uppercase(char *buffer, size_t length)
{
    size_t i;
    ssize_t count;
    char *position;

    for (i = 0; i < length; ++i)
        buffer[i] = (char)toupper((unsigned char)buffer[i]);
    position = buffer;
    while (length != 0) {
        count = write(STDOUT_FILENO, position, length);
        if (count == -1) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        position += count;
        length -= (size_t)count;
    }
    return 0;
}

int main(void)
{
    struct sockaddr_un address;
    struct sigaction action;
    sigset_t blocked, previous_mask;
    char path[sizeof address.sun_path], buffer[1024];
    int server_fd, clients[MAX_CLIENTS];
    int client_fd, slot, i;
    ssize_t count;

    if (snprintf(path, sizeof path, "/tmp/task32_%ld.sock",
                 (long)getuid()) >= (int)sizeof path)
        return EXIT_FAILURE;

    memset(&action, 0, sizeof action);
    sigemptyset(&action.sa_mask);
    action.sa_handler = input_ready;
    sigaction(SIGIO, &action, NULL);
    action.sa_handler = stop_server;
    sigaction(SIGINT, &action, NULL);
    sigaction(SIGTERM, &action, NULL);

    sigemptyset(&blocked);
    sigaddset(&blocked, SIGIO);
    if (sigprocmask(SIG_BLOCK, &blocked, &previous_mask) == -1) {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }

    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }
    memset(&address, 0, sizeof address);
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, path);
    unlink(path);
    if (bind(server_fd, (struct sockaddr *)&address, sizeof address) == -1 ||
        listen(server_fd, 16) == -1 ||
        make_asynchronous(server_fd) == -1) {
        perror("server setup");
        close(server_fd);
        unlink(path);
        return EXIT_FAILURE;
    }

    for (i = 0; i < MAX_CLIENTS; ++i)
        clients[i] = -1;
    printf("Asynchronous server is listening on %s (Ctrl-C to stop)\n", path);
    fflush(stdout);

    while (!stopped) {
        for (;;) {
            client_fd = accept(server_fd, NULL, NULL);
            if (client_fd == -1) {
                if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
                    perror("accept");
                break;
            }
            slot = -1;
            for (i = 0; i < MAX_CLIENTS; ++i) {
                if (clients[i] == -1) {
                    slot = i;
                    break;
                }
            }
            if (slot == -1 || make_asynchronous(client_fd) == -1) {
                if (slot != -1)
                    perror("client setup");
                close(client_fd);
            } else {
                clients[slot] = client_fd;
            }
        }

        for (i = 0; i < MAX_CLIENTS; ++i) {
            if (clients[i] == -1)
                continue;
            for (;;) {
                count = read(clients[i], buffer, sizeof buffer);
                if (count > 0) {
                    if (print_uppercase(buffer, (size_t)count) == -1) {
                        perror("write");
                        stopped = 1;
                        break;
                    }
                } else if (count == 0) {
                    close(clients[i]);
                    clients[i] = -1;
                    break;
                } else {
                    if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
                        perror("read");
                        close(clients[i]);
                        clients[i] = -1;
                    }
                    break;
                }
            }
        }

        if (!stopped)
            sigsuspend(&previous_mask);
    }

    for (i = 0; i < MAX_CLIENTS; ++i)
        if (clients[i] != -1)
            close(clients[i]);
    close(server_fd);
    unlink(path);
    return EXIT_SUCCESS;
}
