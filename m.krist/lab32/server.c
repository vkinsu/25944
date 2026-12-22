#include "../common/unix_socket.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <unistd.h>

static void io_handler(int number)
{
    /* Сигнал только будит sigsuspend. Чтение выполняется в основном цикле. */
    (void)number;
}

static int enable_async(int descriptor)
{
    int flags;

    /* F_SETOWN указывает, какому процессу ядро должно посылать SIGIO. */
    if (fcntl(descriptor, F_SETOWN, getpid()) == -1) {
        perror("fcntl F_SETOWN");
        return -1;
    }
    flags = fcntl(descriptor, F_GETFL, 0);
    if (flags == -1 || fcntl(descriptor, F_SETFL, flags | O_NONBLOCK | FASYNC) == -1) {
        perror("fcntl O_NONBLOCK/FASYNC");
        return -1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    struct unix_listener listener;
    struct sigaction action;
    sigset_t blocked;
    sigset_t previous;
    sigset_t waiting;
    sigset_t working;
    int clients[MAX_CLIENTS];
    struct uppercase_state uppercase[MAX_CLIENTS] = {{0}};
    char text[TEXT_BUFFER_SIZE];
    ssize_t received;
    int client;
    int slot;
    int i;
    int progress;
    int status = 0;

    if (argc != 2) {
        fprintf(stderr, "Usage: %s SOCKET_PATH\n", argv[0]);
        return 1;
    }
    if (setup_socket_signals() == -1) {
        return 1;
    }
    /* Блокируем уведомления на время проверки сокетов, чтобы не потерять
       сигнал между последним read и засыпанием. */
    sigemptyset(&blocked);
    sigaddset(&blocked, SIGIO);
    sigaddset(&blocked, SIGINT);
    sigaddset(&blocked, SIGTERM);
    sigaddset(&blocked, SIGHUP);
    if (sigprocmask(SIG_BLOCK, &blocked, &previous) == -1) {
        perror("sigprocmask");
        return 1;
    }
    memset(&action, 0, sizeof(action));
    action.sa_handler = io_handler;
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGIO, &action, NULL) == -1) {
        perror("sigaction SIGIO");
        return 1;
    }
    if (start_listener(&listener, argv[1]) == -1) {
        return 1;
    }
    if (enable_async(listener.descriptor) == -1) {
        stop_listener(&listener);
        return 1;
    }
    for (i = 0; i < MAX_CLIENTS; i++) {
        clients[i] = -1;
    }
    waiting = previous;
    sigdelset(&waiting, SIGIO);
    sigdelset(&waiting, SIGINT);
    sigdelset(&waiting, SIGTERM);
    sigdelset(&waiting, SIGHUP);
    working = waiting;
    sigaddset(&working, SIGIO);
    fprintf(stderr, "Ready: %s (SIGIO, Ctrl+C to stop)\n", argv[1]);
    while (!socket_stopped && status == 0) {
        /* Во время работы Ctrl+C разрешён, а SIGIO остаётся отложенным. */
        if (sigprocmask(SIG_SETMASK, &working, NULL) == -1) {
            perror("sigprocmask");
            status = 1;
            break;
        }
        if (socket_stopped) {
            break;
        }
        progress = 0;
        /* Одно accept за проход: постоянный поток подключений не мешает
           чтению уже присоединившихся клиентов. */
        client = accept(listener.descriptor, NULL, NULL);
        if (client >= 0) {
            progress = 1;
            for (slot = 0; slot < MAX_CLIENTS; slot++) {
                if (clients[slot] == -1) {
                    break;
                }
            }
            if (slot == MAX_CLIENTS) {
                fprintf(stderr, "Server full (%d clients)\n", MAX_CLIENTS);
                close(client);
            } else if (enable_async(client) == -1) {
                close(client);
            } else {
                uppercase[slot].pending = 0;
                clients[slot] = client;
            }
        } else if (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) {
            perror("accept");
            status = 1;
            break;
        }
        /* SIGIO может объединять несколько событий: проверяем всех.
           С каждого сокета берём одну порцию за проход для справедливости. */
        for (i = 0; i < MAX_CLIENTS; i++) {
            if (clients[i] == -1) {
                continue;
            }
            received = read(clients[i], text, sizeof(text));
            if (received > 0) {
                progress = 1;
                if (print_uppercase(&uppercase[i], text, (size_t)received) == -1) {
                    status = 1;
                    break;
                }
            } else if (received == 0) {
                progress = 1;
                if (finish_uppercase(&uppercase[i]) == -1) {
                    status = 1;
                }
                close(clients[i]);
                clients[i] = -1;
            } else if (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK) {
                progress = 1;
                perror("read client");
                close(clients[i]);
                clients[i] = -1;
            }
        }
        if (status != 0) {
            break;
        }
        /* Блокируем также остановку перед проверкой флага и засыпанием. */
        if (sigprocmask(SIG_BLOCK, &blocked, NULL) == -1) {
            perror("sigprocmask");
            status = 1;
            break;
        }
        if (!progress && !socket_stopped) {
            sigsuspend(&waiting); /* Атомарно разблокируем сигналы и спим. */
        }
    }
    for (i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i] >= 0) {
            close(clients[i]);
        }
    }
    if (stop_listener(&listener) == -1) {
        status = 1;
    }
    return status;
}
