#ifndef MSOCKET_H
#define MSOCKET_H

#include <sys/types.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

#define SOCKET_PATH "socket.sock"

static const struct sockaddr_un addr = {
    .sun_family = AF_UNIX,
    .sun_path = SOCKET_PATH
};

static int write_all(int fd, const unsigned char *buf, size_t len)
{
    while (len > 0) {
        ssize_t n = write(fd, buf, len);

        if (n < 0 && errno == EINTR)
            continue;

        if (n <= 0) {
            if (n == 0)
                errno = EIO;
            return -1;
        }

        buf += n;
        len -= (size_t)n;
    }

    return 0;
}

#endif
