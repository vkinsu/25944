#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "task30.sock"
#define BUFFER_SIZE 128

static volatile sig_atomic_t stopped = 0;

static void stop_server(int signal_number)
{
    (void)signal_number;
    stopped = 1;
}

static int write_all(int fd, const char *data, size_t length)
{
    size_t written = 0;

    while (written < length) {
        ssize_t n = write(fd, data + written, length - written);

        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }

        if (n == 0)
            return -1;

        written += (size_t)n;
    }

    return 0;
}

int main(void)
{
    int server_fd = -1;
    int client_fd = -1;
    int result = 1;
    int bound = 0;

    struct sockaddr_un address;
    struct sigaction action;

    char buffer[BUFFER_SIZE];
    ssize_t bytes_read;
    size_t i;

    memset(&action, 0, sizeof(action));
    action.sa_handler = stop_server;
    sigemptyset(&action.sa_mask);

    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1) {
        perror("sigaction");
        return 1;
    }

    server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd == -1) {
        perror("socket");
        return 1;
    }

    memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, SOCKET_PATH);

    if (bind(server_fd, (struct sockaddr *)&address,
             sizeof(address)) == -1) {
        perror("bind");
        goto cleanup;
    }

    bound = 1;

    if (listen(server_fd, 1) == -1) {
        perror("listen");
        goto cleanup;
    }

    fprintf(stderr, "Server is waiting for a client...\n");

    do {
        client_fd = accept(server_fd, NULL, NULL);
    } while (client_fd == -1 && errno == EINTR && !stopped);

    if (client_fd == -1) {
        if (stopped)
            result = 0;
        else
            perror("accept");
        goto cleanup;
    }

    fprintf(stderr, "Client connected.\n");

    while (!stopped) {
        bytes_read = read(client_fd, buffer, sizeof(buffer));

        if (bytes_read == 0) {
            fprintf(stderr, "Client disconnected.\n");
            result = 0;
            break;
        }

        if (bytes_read == -1) {
            if (errno == EINTR)
                continue;

            perror("read");
            break;
        }

        for (i = 0; i < (size_t)bytes_read; i++) {
            buffer[i] = (char)toupper((unsigned char)buffer[i]);
        }

        if (write_all(STDOUT_FILENO, buffer,
                      (size_t)bytes_read) == -1) {
            perror("write");
            break;
        }
    }

    if (stopped)
        result = 0;

cleanup:
    if (client_fd != -1)
        close(client_fd);

    if (server_fd != -1)
        close(server_fd);

    if (bound)
        unlink(SOCKET_PATH);

    return result;
}
