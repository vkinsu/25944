#include "../common/unix_socket.h"

/* Клиент передаёт стандартный ввод серверу до EOF (Ctrl+D). */
int main(int argc, char **argv)
{
    return socket_client_main(argc, argv);
}
