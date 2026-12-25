#include "common.h"
#include <signal.h>
#include <stdio.h>
#include <string.h>

static int send_input(int fd)
{
    char buffer[256];
    for (;;) {
        ssize_t count = read(STDIN_FILENO, buffer, sizeof buffer);
        if (count == 0)
            return 0;
        if (count == -1) {
            if (errno == EINTR)
                continue;
            perror("stdin");
            return 1;
        }
        if (write_all(fd, buffer, count) == -1) {
            perror("write");
            return 1;
        }
    }
}

int main(int argc, char **argv)
{
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == -1) {
        perror("socket");
        return 1;
    }

    struct sockaddr_un address = {0};
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, SOCKET_PATH);
    if (connect(fd, (struct sockaddr *)&address, sizeof address) == -1) {
        perror("connect");
        close(fd);
        return 1;
    }

    signal(SIGPIPE, SIG_IGN);
    if (argc == 1) {
        int result = send_input(fd);
        close(fd);
        return result;
    }

    for (int index = 1; index < argc; ++index) {
        if ((index > 1 && write_all(fd, " ", 1) == -1) ||
            write_all(fd, argv[index], strlen(argv[index])) == -1) {
            perror("write");
            close(fd);
            return 1;
        }
    }
    int result = write_all(fd, "\n", 1);
    if (result == -1)
        perror("write");
    close(fd);
    return result == -1;
}
