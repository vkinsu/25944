#include "msocket.h"

int main(void)
{
    signal(SIGPIPE, SIG_IGN);

    int fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if (fd == -1) {
        perror("socket");
        return 1;
    }

    if (connect(fd, (const struct sockaddr *)&addr,
                sizeof(addr)) == -1) {
        perror("connect");
        close(fd);
        return 1;
    }

    unsigned char buf[256];

    for (;;) {
        ssize_t n = read(STDIN_FILENO, buf, sizeof(buf));

        if (n == 0) {
            close(fd);
            return 0;
        }

        if (n < 0 && errno == EINTR)
            continue;

        if (n < 0) {
            perror("read");
            break;
        }

        if (write_all(fd, buf, (size_t)n) == -1) {
            perror("write");
            break;
        }
    }

    close(fd);
    return 1;
}
