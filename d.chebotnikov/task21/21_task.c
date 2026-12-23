#include <sys/types.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

static volatile sig_atomic_t signal_count;
static volatile sig_atomic_t quit_received;

static void handle_sigint(int signal_number)
{
    const char bell = '\a';

    (void)signal_number;
    ++signal_count;
    (void)write(STDOUT_FILENO, &bell, 1);
}

static void handle_sigquit(int signal_number)
{
    (void)signal_number;
    quit_received = 1;
}

int main(void)
{
    struct sigaction action;
    sigset_t blocked_signals, old_mask;

    sigemptyset(&blocked_signals);
    sigaddset(&blocked_signals, SIGINT);
    sigaddset(&blocked_signals, SIGQUIT);
    if (sigprocmask(SIG_BLOCK, &blocked_signals, &old_mask) == -1) {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }

    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;
    action.sa_handler = handle_sigint;
    if (sigaction(SIGINT, &action, NULL) == -1) {
        perror("sigaction SIGINT");
        return EXIT_FAILURE;
    }

    action.sa_handler = handle_sigquit;
    if (sigaction(SIGQUIT, &action, NULL) == -1) {
        perror("sigaction SIGQUIT");
        return EXIT_FAILURE;
    }

    printf("Press Ctrl-C to beep. Press Ctrl-\\ to quit.\n");
    fflush(stdout);

    while (!quit_received)
        sigsuspend(&old_mask);

    if (sigprocmask(SIG_SETMASK, &old_mask, NULL) == -1) {
        perror("sigprocmask");
        return EXIT_FAILURE;
    }

    printf("The signal sounded %d times.\n", (int)signal_count);
    return EXIT_SUCCESS;
}
