#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static int wait_for_child(pid_t pid)
{
    int status;

    while (waitpid(pid, &status, 0) == -1) {
        if (errno != EINTR) {
            perror("waitpid");
            return -1;
        }
    }

    if (WIFEXITED(status) && WEXITSTATUS(status) != 0) {
        fprintf(stderr, "cat exit code: %d\n", WEXITSTATUS(status));
        return -1;
    }
    if (WIFSIGNALED(status)) {
        fprintf(stderr, "cat terminated by signal: %d\n", WTERMSIG(status));
        return -1;
    }
    return 0;
}

static int run_version(const char *file, int wait_before_last_line)
{
    pid_t pid;

    printf("Parent: starting cat for %s\n", file);
    fflush(stdout);

    pid = fork();
    if (pid == -1) {
        perror("fork");
        return EXIT_FAILURE;
    }

    if (pid == 0) {
        execlp("cat", "cat", file, (char *)NULL);
        perror("cat");
        _exit(127);
    }

    if (!wait_before_last_line) {
        printf("Parent: last line printed before waiting for child %ld\n",
            (long)pid);
        fflush(stdout);

        /* Wait only to keep the two demonstrations from mixing. */
        return wait_for_child(pid);
    }

    printf("Parent: waiting for child process %ld\n", (long)pid);
    fflush(stdout);

    if (wait_for_child(pid) == -1)
        return -1;

    printf("Parent: last line printed after child process has finished\n");
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s file\n", argv[0]);
        return EXIT_FAILURE;
    }

    puts("=== Version 1: parent prints its last line before waitpid ===");
    if (run_version(argv[1], 0) == -1)
        return EXIT_FAILURE;

    puts("\n=== Version 2: parent prints its last line after waitpid ===");
    if (run_version(argv[1], 1) == -1)
        return EXIT_FAILURE;

    return EXIT_SUCCESS;
}
