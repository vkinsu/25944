#include "unix_socket.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

volatile sig_atomic_t socket_stopped = 0;

static void stop_handler(int number)
{
    (void)number;
    socket_stopped = 1;
}

int setup_socket_signals(void)
{
    struct sigaction action;

    memset(&action, 0, sizeof(action));
    sigemptyset(&action.sa_mask);
    action.sa_handler = stop_handler;
    if (sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1 ||
        sigaction(SIGHUP, &action, NULL) == -1) {
        perror("sigaction");
        return -1;
    }
    /* Закрытый сокет должен дать ошибку write, а не убить процесс. */
    action.sa_handler = SIG_IGN;
    if (sigaction(SIGPIPE, &action, NULL) == -1) {
        perror("sigaction SIGPIPE");
        return -1;
    }
    return 0;
}

static int make_address(const char *path, struct sockaddr_un *address)
{
    size_t length = strlen(path);

    if (length == 0 || length >= sizeof(address->sun_path)) {
        fprintf(stderr, "Socket path is empty or too long\n");
        return -1;
    }
    memset(address, 0, sizeof(*address));
    address->sun_family = AF_UNIX;
    memcpy(address->sun_path, path, length + 1);
    return 0;
}

int set_nonblocking(int descriptor)
{
    int flags = fcntl(descriptor, F_GETFL, 0);

    if (flags == -1 || fcntl(descriptor, F_SETFL, flags | O_NONBLOCK) == -1) {
        perror("fcntl O_NONBLOCK");
        return -1;
    }
    return 0;
}

int start_listener(struct unix_listener *listener, const char *path)
{
    struct sockaddr_un address;
    struct stat info;
    int descriptor;

    listener->descriptor = -1;
    if (make_address(path, &address) == -1) {
        return -1;
    }
    descriptor = socket(AF_UNIX, SOCK_STREAM, 0);
    if (descriptor == -1) {
        perror("socket");
        return -1;
    }
    /* Существующий путь не удаляем: там может работать другой сервер. */
    if (bind(descriptor, (struct sockaddr *)&address, sizeof(address)) == -1) {
        perror("bind (choose an unused socket path)");
        close(descriptor);
        return -1;
    }
    if (lstat(path, &info) == -1) {
        perror("lstat socket");
        close(descriptor);
        return -1;
    }
    listener->descriptor = descriptor;
    listener->path = path;
    listener->device = info.st_dev;
    listener->inode = info.st_ino;
    /* Текст принимаем от процессов своего пользователя. */
    if (chmod(path, S_IRUSR | S_IWUSR) == -1 || listen(descriptor, 16) == -1) {
        perror("chmod/listen");
        stop_listener(listener);
        return -1;
    }
    return 0;
}

int stop_listener(struct unix_listener *listener)
{
    struct stat info;
    int status = 0;

    if (listener->descriptor == -1) {
        return 0;
    }
    if (close(listener->descriptor) == -1) {
        perror("close listener");
        status = -1;
    }
    listener->descriptor = -1;
    /* Удаляем только тот файл сокета, который создали сами. */
    if (lstat(listener->path, &info) == 0 && S_ISSOCK(info.st_mode) &&
        info.st_dev == listener->device && info.st_ino == listener->inode) {
        if (unlink(listener->path) == -1) {
            perror("unlink socket");
            status = -1;
        }
    }
    return status;
}

int connect_to_server(const char *path)
{
    struct sockaddr_un address;
    int descriptor;

    if (make_address(path, &address) == -1) {
        return -1;
    }
    descriptor = socket(AF_UNIX, SOCK_STREAM, 0);
    if (descriptor == -1) {
        perror("socket");
        return -1;
    }
    if (connect(descriptor, (struct sockaddr *)&address, sizeof(address)) == -1) {
        perror("connect");
        close(descriptor);
        return -1;
    }
    return descriptor;
}

int write_all(int descriptor, const char *text, size_t length)
{
    ssize_t written;

    /* Одна запись может передать только часть буфера. */
    while (length > 0 && !socket_stopped) {
        written = write(descriptor, text, length);
        if (written == -1 && errno == EINTR) {
            continue;
        }
        if (written <= 0) {
            if (written == 0) {
                errno = EIO;
            }
            perror("write");
            return -1;
        }
        text += written;
        length -= (size_t)written;
    }
    return length == 0 ? 0 : -1;
}

int print_uppercase(struct uppercase_state *state, const char *text, size_t length)
{
    char output[TEXT_BUFFER_SIZE + 2];
    size_t used = 0;
    size_t i;
    unsigned char byte;
    unsigned char first;

    /* Преобразуем латиницу и русский алфавит в UTF-8, включая ё.
       Явное преобразование работает и в локали C на Solaris. */
    for (i = 0; i < length; i++) {
        byte = (unsigned char)text[i];
        if (state->pending != 0) {
            first = state->pending;
            state->pending = 0;
            if (byte >= 0x80 && byte <= 0xBF) {
                if (first == 0xD0 && byte >= 0xB0) { /* а–п → А–П */
                    byte -= 0x20;
                } else if (first == 0xD1 && byte <= 0x8F) { /* р–я → Р–Я */
                    first = 0xD0;
                    byte += 0x20;
                } else if (first == 0xD1 && byte == 0x91) { /* ё → Ё */
                    first = 0xD0;
                    byte = 0x81;
                }
                output[used++] = (char)first;
                output[used++] = (char)byte;
            } else {
                /* Неполную последовательность сохраняем без потери байтов. */
                output[used++] = (char)first;
                if (byte == 0xD0 || byte == 0xD1) {
                    state->pending = byte;
                } else {
                    output[used++] = byte < 0x80 ? (char)toupper(byte) : (char)byte;
                }
            }
        } else if (byte == 0xD0 || byte == 0xD1) {
            state->pending = byte;
        } else {
            output[used++] = byte < 0x80 ? (char)toupper(byte) : (char)byte;
        }
        if (used >= TEXT_BUFFER_SIZE) {
            if (write_all(STDOUT_FILENO, output, used) == -1) {
                return -1;
            }
            used = 0;
        }
    }
    return write_all(STDOUT_FILENO, output, used);
}

int finish_uppercase(struct uppercase_state *state)
{
    unsigned char pending = state->pending;

    state->pending = 0;
    if (pending != 0) {
        return write_all(STDOUT_FILENO, (const char *)&pending, 1);
    }
    return 0;
}
