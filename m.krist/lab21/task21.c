#define _XOPEN_SOURCE 500 // включаем объявления функций POSIX

#include <errno.h> // errno, EINTR
#include <signal.h> // sigaction, sigprocmask, sigsuspend
#include <stdint.h> // SIG_ATOMIC_MAX
#include <stdio.h> // printf, fprintf, perror
#include <string.h> // strcmp
#include <termios.h> // настройки эха терминала
#include <unistd.h> // isatty, write

static volatile sig_atomic_t bells = 0; // число успешно записанных звонков
static volatile sig_atomic_t finished = 0; // сигнал SIGQUIT завершает ожидание
static volatile sig_atomic_t failed = 0; // ошибка записи или переполнение счётчика
static volatile sig_atomic_t termination_signal = 0; // внешнее завершение

static void handle_signal(int number) // обработчик использует только безопасные операции
{
    int saved_errno = errno; // сохраняем ошибку прерванного системного вызова
    ssize_t result;

    if (number == SIGQUIT)
    {
        finished = 1;
    }
    else if (number == SIGTERM || number == SIGHUP)
    {
        termination_signal = number;
        finished = 1; // основной код восстановит настройки терминала
    }
    else if (number == SIGINT && !finished && !failed)
    {
        if (bells == SIG_ATOMIC_MAX)
        {
            failed = 1; // не допускаем переполнения знакового счётчика
        }
        else
        {
            do
            {
                result = write(STDOUT_FILENO, "\a", 1); // терминал получает символ звонка
            }
            while (result == -1 && errno == EINTR);
            if (result == 1)
            {
                bells++; // учитываем только действительно выведенный звонок
            }
            else
            {
                failed = 1;
            }
        }
    }
    errno = saved_errno; // обработчик не меняет errno основной программы
}

int main(int argc, char *argv[])
{
    struct sigaction action; // одинаковый обработчик для двух сигналов
    sigset_t blocked; // сигналы блокируются вне sigsuspend
    sigset_t previous; // маска, действовавшая до запуска ожидания
    sigset_t waiting; // маска на время атомарного ожидания
    struct termios original; // исходные настройки терминала
    struct termios settings;
    int status = 0;
    int result;

    if (argc == 2 && (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0))
    {
        printf("Usage: %s\nCtrl+C rings the terminal bell; Ctrl+\\ prints the count and exits.\n", argv[0]);
        return 0;
    }
    if (argc != 1)
    {
        fprintf(stderr, "Usage: %s [-h|--help]\n", argv[0]);
        return 1;
    }
    if (!isatty(STDIN_FILENO))
    {
        fprintf(stderr, "Standard input must be a terminal.\n");
        return 1; // пустой перенаправленный ввод не приводит к бесконечному ожиданию
    }

    sigemptyset(&blocked);
    sigaddset(&blocked, SIGINT);
    sigaddset(&blocked, SIGQUIT);
    sigaddset(&blocked, SIGTERM);
    sigaddset(&blocked, SIGHUP);
    if (sigprocmask(SIG_BLOCK, &blocked, &previous) == -1)
    {
        perror("sigprocmask");
        return 1;
    }
    action.sa_flags = 0; // не включаем дополнительные режимы обработки
    action.sa_handler = handle_signal;
    action.sa_mask = blocked; // обработчики не прерывают друг друга
    if (sigaction(SIGINT, &action, NULL) == -1 || sigaction(SIGQUIT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1 || sigaction(SIGHUP, &action, NULL) == -1)
    {
        perror("sigaction");
        return 1;
    }
    action.sa_handler = SIG_IGN; // ошибка вывода должна позволить восстановить терминал
    if (sigaction(SIGPIPE, &action, NULL) == -1)
    {
        perror("sigaction SIGPIPE");
        return 1;
    }
    waiting = previous;
    sigdelset(&waiting, SIGINT);
    sigdelset(&waiting, SIGQUIT);
    sigdelset(&waiting, SIGTERM);
    sigdelset(&waiting, SIGHUP);
    if (tcgetattr(STDIN_FILENO, &original) == -1)
    {
        perror("tcgetattr");
        return 1;
    }
    settings = original;
    settings.c_lflag &= ~ECHO; // скрываем ^C и ^\, сохраняя обработку сигналов ISIG
    if (tcsetattr(STDIN_FILENO, TCSANOW, &settings) == -1)
    {
        perror("tcsetattr");
        status = 1;
        goto restore_terminal;
    }
    printf("Ctrl+C: bell; Ctrl+\\: count and exit.\n");
    if (fflush(stdout) == EOF)
    {
        perror("fflush");
        status = 1;
        goto restore_terminal;
    }
    while (!finished && !failed)
    {
        sigsuspend(&waiting); // проверка флага и разблокирование не оставляют гонки
    }
    if (termination_signal)
    {
        status = 128 + termination_signal;
        goto restore_terminal;
    }
    if (failed)
    {
        fprintf(stderr, "Cannot emit or count another terminal bell.\n");
        status = 1;
        goto restore_terminal;
    }
    if (printf("\nBells: %ld\n", (long)bells) < 0 || fflush(stdout) == EOF)
    {
        perror("stdout");
        status = 1;
    }

restore_terminal:
    do
    {
        result = tcsetattr(STDIN_FILENO, TCSANOW, &original);
    }
    while (result == -1 && errno == EINTR);
    if (result == -1)
    {
        perror("restore terminal");
        status = 1;
    }
    return status;
}
