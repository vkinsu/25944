#include <stdio.h>
#include <sys/types.h>
#include <unistd.h>

int main(void) {
    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        return 1;
    } else if (pid == 0) {
        // Потомок: заменяем себя на cat, который печатает файл 
        execlp("cat", "cat", "child.txt", (char *)NULL);
        perror("execlp");
        _exit(127);
    } else {
        /* Родитель: печатаем свой текст много раз, не ждём потомка */
        for (int i = 1; i <= 1000000; i++) {
            printf("я родительский процесс %d\n", i);
        }
        return 0;
    }
}
