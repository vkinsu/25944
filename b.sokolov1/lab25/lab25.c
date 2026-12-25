#include <sys/types.h>
#include <sys/wait.h>
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int writeFull(int descriptor, const char *data, size_t length)
{
    while (length > 0) {
        ssize_t written = write(descriptor, data, length);
        if (written <= 0)
            return -1;
        data += written;
        length -= written;
    }
    return 0;
}

static void low_to_up(int descriptor)
{
    char buffer[256];
    for (;;) {
        ssize_t count = read(descriptor, buffer, sizeof buffer);
        if (count == 0)
            break;
        if (count == -1) {
            perror("read");
            _exit(1);
        }

        for (ssize_t i = 0; i < count; ++i)
            buffer[i] = toupper((unsigned char)buffer[i]);

        if (writeFull(1, buffer, count) == -1) {
            perror("write");
            _exit(1);
        }
    }
}

static int write_text(int descriptor, int argc, char **argv)
{
    for (int index = 1; index < argc; ++index) {
        if (index > 1 && writeFull(descriptor, " ", 1) == -1)
            return -1;
        if (writeFull(descriptor, argv[index], strlen(argv[index])) == -1)
            return -1;
    }
    return writeFull(descriptor, "\n", 1);
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "не введён текст\n");
        return 1;
    }

    int descriptors[2];
    if (pipe(descriptors) == -1) {
        perror("pipe");
        return 1;
    }

    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
        close(descriptors[0]);
        close(descriptors[1]);
        return 1;
    }

    if (pid == 0) {
        close(descriptors[1]);
        low_to_up(descriptors[0]);
        close(descriptors[0]);
        _exit(0);
    }

    close(descriptors[0]);
    int write_failed = write_text(descriptors[1], argc, argv) == -1;
    if (write_failed)
        perror("write");
    close(descriptors[1]);

    if (waitpid(pid, NULL, 0) == -1) {
        perror("waitpid");
        return 1;
    }

    if (write_failed)
        return 1;

    return 0;
}
