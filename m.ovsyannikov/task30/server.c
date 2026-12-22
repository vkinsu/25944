#include <sys/socket.h>
#include <sys/un.h>
#include <stdio.h>
#include <unistd.h>
#include <ctype.h>
#include <signal.h>

#define SOCKET_PATH "socket"

static void stop_server(int sig)
{
    unlink(SOCKET_PATH);
    _exit(128 + sig);
}

int main(void)
{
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

    if (bind(sock, (struct sockaddr *)&addr, sizeof(addr)) == -1)
    {
        perror("bind");
        close(sock);
        return 1;
    }

    signal(SIGINT, stop_server);
    signal(SIGTERM, stop_server);

    if (listen(sock, 1) == -1)
    {
        perror("listen");
        close(sock);
        unlink(addr.sun_path);
        return 1;
    }

    int client = accept(sock, NULL, NULL);

    if (client == -1)
    {
        perror("accept");
        close(sock);
        unlink(addr.sun_path);
        return 1;
    }

    unsigned char buf[100];
    ssize_t n;

    while ((n = read(client, buf, sizeof(buf))) > 0)
    {
        for (ssize_t i = 0; i < n; i++)
        {
            putchar(toupper(buf[i]));
        }

        fflush(stdout);
    }

    if (n == -1)
    {
        perror("read");
    }

    close(client);
    close(sock);
    unlink(addr.sun_path);

    return n == -1;
}
