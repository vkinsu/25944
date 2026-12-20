#include "msocket.h"
#include <ctype.h>
#include <fcntl.h>
#include <poll.h>

#define MAX_CLIENTS 64

static void stop_server(int sig)
{
    unlink(SOCKET_PATH);
    _exit(128 + sig);
}

static int nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL);

    if (flags == -1)
        return -1;

    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

static int temporary_error(void)
{
    return errno == EINTR ||
           errno == EAGAIN ||
           errno == EWOULDBLOCK;
}

static int serve(int listener)
{
    struct pollfd fds[MAX_CLIENTS + 1];

    fds[0] = (struct pollfd){listener, POLLIN, 0};

    int count = 1;

    for (;;) {
        // Проверяем наличие свободного места для клиента
        fds[0].events = count <= MAX_CLIENTS ? POLLIN : 0;

        if (poll(fds, count, -1) < 0) {
            if (errno == EINTR)
                continue;

            perror("poll");
            return 1;
        }

        if (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) {
            fprintf(stderr, "Listening socket failed\n");
            return 1;
        }

        // Обрабатываем подключённых клиентов
        for (int i = count - 1; i >= 1; --i) {

            if (!(fds[i].revents &
                (POLLIN | POLLHUP | POLLERR | POLLNVAL)))
                continue;

            unsigned char buf[256];

            ssize_t n = read(fds[i].fd, buf, sizeof(buf));

            if (n < 0 && temporary_error())
                continue;

            // Клиент отключился или произошла ошибка
            if (n <= 0) {
                if (n < 0)
                    perror("read");

                close(fds[i].fd);

                fds[i] = fds[--count];

                continue;
            }

            // Переводим текст в верхний регистр
            for (ssize_t j = 0; j < n; ++j) {
                buf[j] = (unsigned char)toupper(buf[j]);
            }

            // Выводим результат на экран
            if (write_all(STDOUT_FILENO, buf, (size_t)n) == -1) {
                perror("stdout");
                return 1;
            }
        }

        // Принимаем нового клиента
        if (count <= MAX_CLIENTS &&
            (fds[0].revents & POLLIN)) {

            int fd = accept(listener, NULL, NULL);

            if (fd < 0) {
                if (temporary_error() || errno == ECONNABORTED)
                    continue;

                perror("accept");
                return 1;
            }

            if (nonblocking(fd) == -1) {
                perror("fcntl");
                close(fd);
                continue;
            }

            fds[count++] = (struct pollfd){fd, POLLIN, 0};
        }
    }
}

int main(void)
{
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if (fd == -1) {
        perror("socket");
        return 1;
    }

    if (bind(fd, (const struct sockaddr *)&addr,
             sizeof(addr)) == -1) {
        perror("bind");
        close(fd);
        return 1;
    }

    signal(SIGINT, stop_server);
    signal(SIGTERM, stop_server);
    signal(SIGHUP, stop_server);
    signal(SIGPIPE, SIG_IGN);

    int status = 1;

    if (nonblocking(fd) == -1) {
        perror("fcntl");
    }
    else if (listen(fd, MAX_CLIENTS) == -1) {
        perror("listen");
    }
    else {
        fprintf(stderr, "Server ready\n");
        status = serve(fd);
    }

    close(fd);
    unlink(SOCKET_PATH);

    return status;
}
