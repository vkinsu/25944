#include <sys/socket.h>
#include <sys/un.h>
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int write_all(int fd, const char *data, size_t length)
{
    ssize_t count;

    while (length != 0) {
        count = write(fd, data, length);
        if (count == -1) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        data += count;
        length -= (size_t)count;
    }
    return 0;
}

int main(void)
{
    struct sockaddr_un address;
    char path[sizeof address.sun_path];
    char buffer[1024];
    int server_fd, client_fd;
    ssize_t count;
    size_t i;

    if (snprintf(path, sizeof path, "/tmp/task30_%ld.sock",
                 (long)getuid()) >= (int)sizeof path) {
        fprintf(stderr, "Socket path is too long\n");
        return EXIT_FAILURE;
    }

    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }

    memset(&address, 0, sizeof address);
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, path);
    unlink(path);

    if (bind(server_fd, (struct sockaddr *)&address, sizeof address) == -1) {
        perror("bind");
        close(server_fd);
        return EXIT_FAILURE;
    }
    if (listen(server_fd, 1) == -1) {
        perror("listen");
        close(server_fd);
        unlink(path);
        return EXIT_FAILURE;
    }

    printf("Server is listening on %s\n", path);
    fflush(stdout);

    do {
        client_fd = accept(server_fd, NULL, NULL);
    } while (client_fd == -1 && errno == EINTR);

    if (client_fd == -1) {
        perror("accept");
        close(server_fd);
        unlink(path);
        return EXIT_FAILURE;
    }

    while ((count = read(client_fd, buffer, sizeof buffer)) != 0) {
        if (count == -1) {
            if (errno == EINTR)
                continue;
            perror("read");
            close(client_fd);
            close(server_fd);
            unlink(path);
            return EXIT_FAILURE;
        }
        for (i = 0; i < (size_t)count; ++i)
            buffer[i] = (char)toupper((unsigned char)buffer[i]);
        if (write_all(STDOUT_FILENO, buffer, (size_t)count) == -1) {
            perror("write");
            close(client_fd);
            close(server_fd);
            unlink(path);
            return EXIT_FAILURE;
        }
    }

    close(client_fd);
    close(server_fd);
    unlink(path);
    return EXIT_SUCCESS;
}
