#include <sys/types.h>
#include <sys/wait.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    pid_t pid;
    int status, code;

    if (argc < 2) {
        fprintf(stderr, "Usage: %s command [arguments ...]\n", argv[0]);
        return EXIT_FAILURE;
    }

    pid = fork();
    if (pid == -1) {
        perror("fork");
        return EXIT_FAILURE;
    }

    if (pid == 0) {
        execvp(argv[1], &argv[1]);
        perror(argv[1]);
        _exit(127);
    }

    while (waitpid(pid, &status, 0) == -1) {
        if (errno != EINTR) {
            perror("waitpid");
            return EXIT_FAILURE;
        }
    }

    if (WIFEXITED(status)) {
        code = WEXITSTATUS(status);
        printf("Command exit code: %d\n", code);
        return code;
    }

    if (WIFSIGNALED(status)) {
        code = 128 + WTERMSIG(status);
        printf("Command terminated by signal: %d\n", WTERMSIG(status));
        printf("Command exit code: %d\n", code);
        return code;
    }

    fprintf(stderr, "Command did not terminate normally\n");
    return EXIT_FAILURE;
}
