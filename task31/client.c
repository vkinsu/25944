#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <signal.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "task31.sock"
#define SIZE 64

int send_text(int sock, const char *text, size_t length)
{
    size_t sent = 0;

    while (sent < length) {
        ssize_t result = write(sock, text + sent, length - sent);

        if (result == -1) {
            if (errno == EINTR)
                continue;

            perror("write");
            return -1;
        }

        if (result == 0)
            return -1;

        sent += (size_t)result;
    }

    return 0;
}

int main(int argc, char *argv[])
{
    int sock;
    int status = 0;
    struct sockaddr_un address;
    char text[SIZE];

    if (argc > 2) {
        fprintf(stderr, "Usage: %s [text]\n", argv[0]);
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);

    sock = socket(AF_UNIX, SOCK_STREAM, 0);

    if (sock == -1) {
        perror("socket");
        return 1;
    }

    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, SOCKET_PATH);

    if (connect(sock, (struct sockaddr *)&address,
                sizeof(address)) == -1) {
        perror("connect");
        close(sock);
        return 1;
    }

    if (argc == 2) {
        if (send_text(sock, argv[1], strlen(argv[1])) == -1 ||
            send_text(sock, "\n", 1) == -1)
            status = 1;
    } else {
        if (isatty(STDIN_FILENO))
            printf("Enter text (Ctrl+D to finish):\n");

        while (fgets(text, sizeof(text), stdin) != NULL) {
            if (send_text(sock, text, strlen(text)) == -1) {
                status = 1;
                break;
            }
        }

        if (ferror(stdin)) {
            perror("stdin");
            status = 1;
        }
    }

    if (shutdown(sock, SHUT_WR) == -1) {
        perror("shutdown");
        status = 1;
    }

    close(sock);

    return status;
}
