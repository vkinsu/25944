#include "common.h"
#include <ctype.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <poll.h>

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

static int print_upper(int fd)
{
    char buffer[256];
    ssize_t count;
    do {
        count = read(fd, buffer, sizeof buffer);
    } while (count == -1 && errno == EINTR);

    if (count == -1)
        return -1;
    if (count == 0)
        return 0;
    for (ssize_t index = 0; index < count; ++index)
        buffer[index] = toupper((unsigned char)buffer[index]);
    if (write_all(STDOUT_FILENO, buffer, count) == -1) {
        perror("write stdout");
        return -2;
    }
    return 1;
}

#define MAX_CLIENTS 64

static int serve(int listener)
{
    struct pollfd sockets[MAX_CLIENTS + 1];
    sockets[0] = (struct pollfd){listener, POLLIN, 0};
    for (int index = 1; index <= MAX_CLIENTS; ++index)
        sockets[index] = (struct pollfd){-1, POLLIN, 0};

    int result = 0;
    for (;;) {
        if (poll(sockets, MAX_CLIENTS + 1, -1) == -1) {
            if (errno == EINTR)
                continue;
            perror("poll");
            result = 1;
            break;
        }

        for (int index = 1; index <= MAX_CLIENTS; ++index) {
            if (!sockets[index].revents)
                continue;
            int state = print_upper(sockets[index].fd);
            if (state <= 0) {
                if (state == -1)
                    perror("read");
                close(sockets[index].fd);
                sockets[index].fd = -1;
            }
            if (state == -2) {
                result = 1;
                goto done;
            }
        }

        if (sockets[0].revents & POLLIN) {
            int client = accept(listener, NULL, NULL);
            if (client == -1) {
                if (errno == EINTR)
                    continue;
                perror("accept");
                result = 1;
                break;
            }
            int index = 1;
            while (index <= MAX_CLIENTS && sockets[index].fd != -1)
                ++index;
            if (index <= MAX_CLIENTS)
                sockets[index].fd = client;
            else
                close(client);
        }
    }

done:
    for (int index = 1; index <= MAX_CLIENTS; ++index)
        if (sockets[index].fd != -1)
            close(sockets[index].fd);
    return result;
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
