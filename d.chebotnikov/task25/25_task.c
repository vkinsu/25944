#include <sys/types.h>
#include <sys/wait.h>
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int write_all(int descriptor, const char *data, size_t length)
{
    ssize_t written;

    while (length != 0) {
        written = write(descriptor, data, length);
        if (written == -1) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        data += written;
        length -= (size_t)written;
    }
    return 0;
}

static void convert_and_print(int descriptor)
{
    char buffer[256];
    ssize_t count;
    size_t i;

    for (;;) {
        count = read(descriptor, buffer, sizeof buffer);
        if (count == 0)
            break;
        if (count == -1) {
            if (errno == EINTR)
                continue;
            perror("read");
            _exit(EXIT_FAILURE);
        }

        for (i = 0; i < (size_t)count; ++i)
            buffer[i] = (char)toupper((unsigned char)buffer[i]);

        if (write_all(STDOUT_FILENO, buffer, (size_t)count) == -1) {
            perror("write");
            _exit(EXIT_FAILURE);
        }
    }
}

int main(int argc, char **argv)
{
    const char *text;
    int descriptors[2], status;
    pid_t pid;

    if (argc > 2) {
        fprintf(stderr, "Usage: %s [text]\n", argv[0]);
        return EXIT_FAILURE;
    }

    text = argc == 2 ? argv[1] : "Hello from Parent through a PiPe!";

    if (pipe(descriptors) == -1) {
        perror("pipe");
        return EXIT_FAILURE;
    }

    pid = fork();
    if (pid == -1) {
        perror("fork");
        close(descriptors[0]);
        close(descriptors[1]);
        return EXIT_FAILURE;
    }

    if (pid == 0) {
        close(descriptors[1]);
        convert_and_print(descriptors[0]);
        close(descriptors[0]);
        _exit(EXIT_SUCCESS);
    }

    close(descriptors[0]);
    if (write_all(descriptors[1], text, strlen(text)) == -1 ||
        write_all(descriptors[1], "\n", 1) == -1) {
        perror("write");
        close(descriptors[1]);
        waitpid(pid, NULL, 0);
        return EXIT_FAILURE;
    }
    close(descriptors[1]);

    while (waitpid(pid, &status, 0) == -1) {
        if (errno != EINTR) {
            perror("waitpid");
            return EXIT_FAILURE;
        }
    }

    if (!WIFEXITED(status) || WEXITSTATUS(status) != EXIT_SUCCESS) {
        fprintf(stderr, "Child process failed\n");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
