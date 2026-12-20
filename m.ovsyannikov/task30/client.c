#include <sys/socket.h>
#include <sys/un.h>
#include <stdio.h>
#include <unistd.h>
#include <signal.h>

#define SOCKET_PATH "socket"

int main(void)
{
    signal(SIGPIPE, SIG_IGN);

    int sock = socket(AF_UNIX, SOCK_STREAM, 0);

    if (sock == -1)
    {
        perror("socket");
        return 1;
    }

    struct sockaddr_un addr = {
#ifdef __APPLE__
        .sun_len = sizeof(struct sockaddr_un),
#endif
        .sun_family = AF_UNIX,
        .sun_path = SOCKET_PATH
    };

    if (connect(sock, (struct sockaddr *)&addr, sizeof(addr)) == -1)
    {
        perror("connect");
        close(sock);
        return 1;
    }

    char buf[100];
    ssize_t n;

    while ((n = read(STDIN_FILENO, buf, sizeof(buf))) > 0)
    {
        ssize_t sent = 0;

        while (sent < n)
        {
            ssize_t k = write(sock, buf + sent, n - sent);

            if (k == -1)
            {
                perror("write");
                close(sock);
                return 1;
            }

            sent += k;
        }
    }

    if (n == -1)
    {
        perror("read");
    }

    close(sock);

    return n == -1;
}
