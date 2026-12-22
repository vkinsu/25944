#include "../common/unix_socket.h"

#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    struct unix_listener listener;
    struct pollfd sockets[MAX_CLIENTS + 1];
    struct uppercase_state uppercase[MAX_CLIENTS + 1] = {{0}};
    char text[TEXT_BUFFER_SIZE];
    ssize_t received;
    int client;
    int slot;
    int i;
    int status = 0;

    if (argc != 2) {
        fprintf(stderr, "Usage: %s SOCKET_PATH\n", argv[0]);
        return 1;
    }
    if (setup_socket_signals() == -1 || start_listener(&listener, argv[1]) == -1) {
        return 1;
    }
    if (set_nonblocking(listener.descriptor) == -1) {
        stop_listener(&listener);
        return 1;
    }
    for (i = 0; i <= MAX_CLIENTS; i++) {
        sockets[i].fd = -1; /* poll игнорирует свободные ячейки. */
        sockets[i].events = POLLIN;
        sockets[i].revents = 0;
    }
    sockets[0].fd = listener.descriptor;
    fprintf(stderr, "Ready: %s (poll, Ctrl+C to stop)\n", argv[1]);
    while (!socket_stopped && status == 0) {
        /* Спим, пока хотя бы один сокет не будет готов к чтению. */
        if (poll(sockets, MAX_CLIENTS + 1, -1) == -1) {
            if (errno == EINTR) {
                continue;
            }
            perror("poll");
            status = 1;
            break;
        }
        if (sockets[0].revents & (POLLERR | POLLHUP | POLLNVAL)) {
            fprintf(stderr, "Listening socket failed\n");
            status = 1;
            break;
        }
        if (sockets[0].revents & POLLIN) {
            client = accept(listener.descriptor, NULL, NULL);
            if (client >= 0) {
                for (slot = 1; slot <= MAX_CLIENTS; slot++) {
                    if (sockets[slot].fd == -1) {
                        break;
                    }
                }
                if (slot > MAX_CLIENTS) {
                    fprintf(stderr, "Server full (%d clients)\n", MAX_CLIENTS);
                    close(client);
                } else if (set_nonblocking(client) == -1) {
                    close(client);
                } else {
                    uppercase[slot].pending = 0;
                    sockets[slot].fd = client;
                    sockets[slot].revents = 0;
                }
            } else if (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) {
                perror("accept");
                status = 1;
            }
        }
        for (i = 1; i <= MAX_CLIENTS && !socket_stopped; i++) {
            if (sockets[i].fd == -1 || sockets[i].revents == 0) {
                continue;
            }
            if (sockets[i].revents & POLLNVAL) {
                fprintf(stderr, "Invalid client descriptor\n");
                status = 1;
                break;
            }
            /* При POLLHUP сначала дочитываем данные, затем получаем EOF. */
            received = read(sockets[i].fd, text, sizeof(text));
            if (received > 0) {
                if (print_uppercase(&uppercase[i], text, (size_t)received) == -1) {
                    status = 1;
                    break;
                }
            } else if (received == 0) {
                if (finish_uppercase(&uppercase[i]) == -1) {
                    status = 1;
                }
                close(sockets[i].fd);
                sockets[i].fd = -1;
            } else if (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) {
                perror("read client");
                close(sockets[i].fd);
                sockets[i].fd = -1;
            }
        }
    }
    for (i = 1; i <= MAX_CLIENTS; i++) {
        if (sockets[i].fd >= 0) {
            close(sockets[i].fd);
        }
    }
    if (stop_listener(&listener) == -1) {
        status = 1;
    }
    return status;
}
