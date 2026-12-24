#include <sys/socket.h>
#include <sys/un.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

static struct termios saved_terminal;
static int terminal_changed = 0;

static void restore_terminal(void)
{
    if (terminal_changed)
        tcsetattr(STDIN_FILENO, TCSANOW, &saved_terminal);
}

static void restore_and_exit(int signal_number)
{
    restore_terminal();
    signal(signal_number, SIG_DFL);
    raise(signal_number);
}

static int write_all(int fd, const char *data, size_t length)
{
    ssize_t count;
    while (length != 0) {
        count = write(fd, data, length);
        if (count == -1) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        data += count;
        length -= (size_t)count;
    }
    return 0;
}

static int copy_terminal_input(int fd)
{
    struct termios terminal;
    char input[4096];
    char line[4096];
    size_t line_length = 0;
    unsigned char character;
    int escape_state = 0;
    ssize_t count;

    if (!isatty(STDIN_FILENO)) {
        while ((count = read(STDIN_FILENO, input, sizeof input)) != 0) {
            if (count == -1) {
                if (errno == EINTR)
                    continue;
                return -1;
            }
            if (write_all(fd, input, (size_t)count) == -1)
                return -1;
        }
        return 0;
    }

    if (tcgetattr(STDIN_FILENO, &saved_terminal) == -1)
        return -1;
    terminal = saved_terminal;
    terminal.c_lflag &= (tcflag_t)~(ICANON | ECHO);
    terminal.c_cc[VMIN] = 1;
    terminal.c_cc[VTIME] = 0;
    if (tcsetattr(STDIN_FILENO, TCSANOW, &terminal) == -1)
        return -1;
    terminal_changed = 1;
    atexit(restore_terminal);
    signal(SIGINT, restore_and_exit);
    signal(SIGTERM, restore_and_exit);

    while ((count = read(STDIN_FILENO, &character, 1)) != 0) {
        if (count == -1) {
            if (errno == EINTR)
                continue;
            restore_terminal();
            return -1;
        }
        if (escape_state != 0) {
            if (escape_state == 1 && (character == '[' || character == 'O'))
                escape_state = 2;
            else if (escape_state == 1 ||
                     (character >= 0x40 && character <= 0x7e))
                escape_state = 0;
            continue;
        }
        if (character == 0x1b) {
            escape_state = 1;
            continue;
        }
        if (character == 0x04) {
            if (line_length == 0)
                break;
            continue;
        }
        if (character == '\r')
            character = '\n';
        if (character == '\n') {
            if (write_all(STDOUT_FILENO, "\n", 1) == -1 ||
                write_all(fd, line, line_length) == -1 ||
                write_all(fd, "\n", 1) == -1) {
                restore_terminal();
                return -1;
            }
            line_length = 0;
        } else if (character == saved_terminal.c_cc[VERASE] ||
                   character == 0x7f) {
            if (line_length != 0) {
                --line_length;
                if (write_all(STDOUT_FILENO, "\b \b", 3) == -1) {
                    restore_terminal();
                    return -1;
                }
            }
        } else if (character >= 0x20) {
            if (line_length < sizeof line) {
                line[line_length++] = (char)character;
                if (write_all(STDOUT_FILENO, (char *)&character, 1) == -1) {
                    restore_terminal();
                    return -1;
                }
            } else {
                write_all(STDOUT_FILENO, "\a", 1);
            }
        }
    }
    restore_terminal();
    terminal_changed = 0;
    return 0;
}

int main(int argc, char **argv)
{
    struct sockaddr_un address;
    char path[sizeof address.sun_path];
    int fd, i;

    if (snprintf(path, sizeof path, "/tmp/task32_%ld.sock",
                 (long)getuid()) >= (int)sizeof path)
        return EXIT_FAILURE;
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == -1) {
        perror("socket");
        return EXIT_FAILURE;
    }
    memset(&address, 0, sizeof address);
    address.sun_family = AF_UNIX;
    strcpy(address.sun_path, path);
    if (connect(fd, (struct sockaddr *)&address, sizeof address) == -1) {
        perror("connect");
        close(fd);
        return EXIT_FAILURE;
    }

    if (argc > 1) {
        for (i = 1; i < argc; ++i) {
            if ((i > 1 && write_all(fd, " ", 1) == -1) ||
                write_all(fd, argv[i], strlen(argv[i])) == -1) {
                perror("write");
                close(fd);
                return EXIT_FAILURE;
            }
        }
        write_all(fd, "\n", 1);
    } else {
        if (copy_terminal_input(fd) == -1) {
            perror("terminal input");
            close(fd);
            return EXIT_FAILURE;
        }
    }
    close(fd);
    return EXIT_SUCCESS;
}
