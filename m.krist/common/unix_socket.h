#ifndef UNIX_SOCKET_H
#define UNIX_SOCKET_H

#include <signal.h>
#include <stddef.h>
#include <sys/types.h>

enum { MAX_CLIENTS = 128, TEXT_BUFFER_SIZE = 4096 };

extern volatile sig_atomic_t socket_stopped;

/* Сохраняем адрес и inode созданного сокета для удаления при выходе. */
struct unix_listener {
    int descriptor;
    const char *path;
    dev_t device;
    ino_t inode;
};

/* Русская буква UTF-8 занимает два байта. Первый байт может прийти
   отдельно, поэтому храним его для каждого клиентского соединения. */
struct uppercase_state {
    unsigned char pending;
};

int setup_socket_signals(void);
int set_nonblocking(int descriptor);
int start_listener(struct unix_listener *listener, const char *path);
int stop_listener(struct unix_listener *listener);
int connect_to_server(const char *path);
int write_all(int descriptor, const char *text, size_t length);
int print_uppercase(struct uppercase_state *state, const char *text, size_t length);
int finish_uppercase(struct uppercase_state *state);
int socket_client_main(int argc, char **argv);

#endif
