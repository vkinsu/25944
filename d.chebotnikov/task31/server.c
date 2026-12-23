#include <sys/select.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t stopped = 0;

static void stop_server(int signal_number)
{
    (void)signal_number;
    stopped = 1;
}

static int print_uppercase(char *buffer, size_t length)
{
    size_t i;
    ssize_t count;
    const char *position;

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
    char path[sizeof address.sun_path];
    char buffer[1024];
    fd_set master, ready;
    int server_fd, client_fd, max_fd, fd, result;
    ssize_t count;

    if (snprintf(path, sizeof path, "/tmp/task31_%ld.sock",
                 (long)getuid()) >= (int)sizeof path) {
        fprintf(stderr, "Socket path is too long\n");
        return EXIT_FAILURE;
    }

    memset(&action, 0, sizeof action);
    action.sa_handler = stop_server;
    sigemptyset(&action.sa_mask);
    sigaction(SIGINT, &action, NULL);
    sigaction(SIGTERM, &action, NULL);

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
        listen(server_fd, 16) == -1) {
        perror("bind/listen");
        close(server_fd);
        unlink(path);
        return EXIT_FAILURE;
    }

    FD_ZERO(&master);
    FD_SET(server_fd, &master);
    max_fd = server_fd;
    printf("Server is listening on %s (Ctrl-C to stop)\n", path);
    fflush(stdout);

    while (!stopped) {
        ready = master;
        result = select(max_fd + 1, &ready, NULL, NULL, NULL);
        if (result == -1) {
            if (errno == EINTR)
                continue;
            perror("select");
            break;
        }

        if (FD_ISSET(server_fd, &ready)) {
            client_fd = accept(server_fd, NULL, NULL);
            if (client_fd == -1) {
                if (errno != EINTR)
                    perror("accept");
            } else if (client_fd >= FD_SETSIZE) {
                fprintf(stderr, "Too many clients\n");
                close(client_fd);
            } else {
                FD_SET(client_fd, &master);
                if (client_fd > max_fd)
                    max_fd = client_fd;
            }
        }

        for (fd = 0; fd <= max_fd; ++fd) {
            if (fd == server_fd || !FD_ISSET(fd, &ready))
                continue;
            count = read(fd, buffer, sizeof buffer);
            if (count > 0) {
                if (print_uppercase(buffer, (size_t)count) == -1) {
                    perror("write");
                    stopped = 1;
                    break;
                }
            } else if (count == 0 || errno != EINTR) {
                if (count == -1)
                    perror("read");
                close(fd);
                FD_CLR(fd, &master);
                while (max_fd > server_fd && !FD_ISSET(max_fd, &master))
                    --max_fd;
            }
        }
    }

    for (fd = 0; fd <= max_fd; ++fd)
        if (FD_ISSET(fd, &master))
            close(fd);
    unlink(path);
    return EXIT_SUCCESS;
}
