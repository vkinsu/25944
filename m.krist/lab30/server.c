#include "../common/unix_socket.h"

#include <errno.h>
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    struct unix_listener listener;
    struct uppercase_state uppercase = {0};
    char text[TEXT_BUFFER_SIZE];
    ssize_t received;
    int client = -1;
    int status = 0;

    if (argc != 2) {
        fprintf(stderr, "Usage: %s SOCKET_PATH\n", argv[0]);
        return 1;
    }
    if (setup_socket_signals() == -1 || start_listener(&listener, argv[1]) == -1) {
        return 1;
    }
    fprintf(stderr, "Ready: %s (one client)\n", argv[1]);
    while (!socket_stopped) {
        client = accept(listener.descriptor, NULL, NULL);
        if (client >= 0) {
            break;
        }
        if (errno != EINTR) {
            perror("accept");
            status = 1;
            break;
        }
    }
    while (client >= 0 && !socket_stopped) {
        received = read(client, text, sizeof(text));
        if (received == 0) {
            if (finish_uppercase(&uppercase) == -1) {
                status = 1;
            }
            break; /* Клиент закрыл соединение — завершаем сервер. */
        }
        if (received == -1) {
            if (errno == EINTR) {
                continue;
            }
            perror("read client");
            status = 1;
            break;
        }
        if (print_uppercase(&uppercase, text, (size_t)received) == -1) {
            status = 1;
            break;
        }
    }
    if (client >= 0) {
        close(client);
    }
    if (stop_listener(&listener) == -1) {
        status = 1;
    }
    return status;
}
