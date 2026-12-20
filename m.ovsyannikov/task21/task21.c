
#include <stdio.h>
#include <signal.h>
#include <unistd.h>

volatile sig_atomic_t k = 0;
volatile sig_atomic_t quit = 0;

void mysignal(int var)
{
    if (var == SIGINT)
    {
        k++;
        write(1, "\a", 1);
    }
    else if (var == SIGQUIT)
    {
        quit = 1;
    }
}

int main()
{
    struct sigaction sa;

    sa.sa_handler = mysignal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGQUIT, &sa, NULL);

    sigset_t signals, oldmask;

    sigemptyset(&signals);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGQUIT);

    sigprocmask(SIG_BLOCK, &signals, &oldmask);

    while (!quit)
    {
        sigsuspend(&oldmask);
    }

    sigprocmask(SIG_SETMASK, &oldmask, NULL);

    printf("\nКоличество сигналов: %d\n", (int)k);

    return 0;
}
