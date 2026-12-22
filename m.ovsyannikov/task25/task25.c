
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sys/wait.h>

int main()
{
    int pipefd[2];
    pid_t pid;
    char line[1000];
    char str[100];
    int n;

    if (pipe(pipefd) == -1)
    {
        perror("pipe");
        exit(1);
    }

    pid = fork();

    if (pid == -1)
    {
        perror("fork");
        exit(1);
    }

    if (pid == 0)
    {
        close(pipefd[0]);

        if (fgets(line, sizeof(line), stdin) != NULL)
        {
            write(pipefd[1], line, strlen(line));
        }

        close(pipefd[1]);
        exit(0);
    }
    else
    {
        close(pipefd[1]);

        while ((n = read(pipefd[0], str, sizeof(str))) > 0)
        {
            for (int i = 0; i < n; i++)
            {
                str[i] = (char)toupper((unsigned char)str[i]);
                printf("%c", str[i]);
            }
        }

        close(pipefd[0]);
        wait(NULL);
    }

    return 0;
}
