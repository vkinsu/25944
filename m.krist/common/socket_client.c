#include "unix_socket.h"

#include <errno.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Как в lab4, используем интерфейс libreadline.
   Объявления позволяют собирать и с установленной runtime-библиотекой. */
extern char *readline(const char *prompt);
extern void add_history(const char *line);
extern int rl_done;
extern int (*rl_event_hook)(void);

static int finish_input_on_signal(void)
{
    /* Выполняется в обычном коде readline, а не в обработчике сигнала. */
    if (socket_stopped) {
        rl_done = 1;
    }
    return 0;
}

static int send_terminal_text(int descriptor)
{
    char *line;
    int status = 0;

    /* setlocale может не принять окружение Solaris: тогда остаётся локаль C. */
    (void)setlocale(LC_CTYPE, "");
    rl_event_hook = finish_input_on_signal;
    while (!socket_stopped) {
        line = readline(NULL); /* Стрелки редактируют строку и историю. */
        if (line == NULL) {
            break; /* Ctrl+D на пустой строке. */
        }
        if (socket_stopped) {
            free(line);
            break;
        }
        if (line[0] != '\0') {
            add_history(line);
        }
        if (write_all(descriptor, line, strlen(line)) == -1 ||
            write_all(descriptor, "\n", 1) == -1) {
            free(line);
            status = 1;
            break;
        }
        free(line);
    }
    rl_event_hook = NULL;
    return status;
}

int socket_client_main(int argc, char **argv)
{
    char text[TEXT_BUFFER_SIZE];
    ssize_t received;
    int descriptor;
    int status = 0;

    if (argc != 2) {
        fprintf(stderr, "Usage: %s SOCKET_PATH\n", argv[0]);
        return 1;
    }
    if (setup_socket_signals() == -1) {
        return 1;
    }
    descriptor = connect_to_server(argv[1]);
    if (descriptor == -1) {
        return 1;
    }
    if (isatty(STDIN_FILENO) && isatty(STDOUT_FILENO)) {
        status = send_terminal_text(descriptor);
    } else {
        /* Файл и конвейер передаём побайтно, без редактора строк. */
        while (!socket_stopped) {
            received = read(STDIN_FILENO, text, sizeof(text));
            if (received == 0) {
                break;
            }
            if (received == -1) {
                if (errno == EINTR) {
                    continue;
                }
                perror("read stdin");
                status = 1;
                break;
            }
            if (write_all(descriptor, text, (size_t)received) == -1) {
                status = 1;
                break;
            }
        }
    }
    /* Закрытие сообщает серверу конец потока, включая пустой ввод. */
    if (close(descriptor) == -1) {
        perror("close client");
        status = 1;
    }
    return status;
}
