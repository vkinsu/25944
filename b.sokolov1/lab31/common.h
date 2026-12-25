#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <errno.h>

#define SOCKET_PATH "./lab31.sock"

static int write_all(int fd, const char *text, size_t length)
{
    while (length > 0) {
        ssize_t written = write(fd, text, length);
        if (written == -1 && errno == EINTR)
            continue;
        if (written <= 0)
            return -1;
        text += written;
        length -= written;
    }
    return 0;
}
