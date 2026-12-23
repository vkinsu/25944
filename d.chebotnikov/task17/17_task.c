#include <sys/types.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#define LINE_WIDTH 40
#define BUFFER_SIZE 4096
#define CTRL_D 4
#define CTRL_G 7
#define CTRL_W 23

static struct termios saved_terminal;
static int terminal_changed;

static void restore_terminal(void)
{
    if (terminal_changed)
        tcsetattr(STDIN_FILENO, TCSANOW, &saved_terminal);
}

static void handle_signal(int signal_number)
{
    restore_terminal();
    _exit(128 + signal_number);
}

static int write_all(const char *data, size_t length)
{
    ssize_t written;

    while (length != 0) {
        written = write(STDOUT_FILENO, data, length);
        if (written == -1) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        data += written;
        length -= (size_t)written;
    }
    return 0;
}

static int write_character(char character)
{
    return write_all(&character, 1);
}

static size_t display_line(const char *line, size_t length)
{
    size_t i = 0, word_length, j, column = 0, rows = 1;

    while (i < length) {
        if (line[i] == ' ') {
            if (column == LINE_WIDTH) {
                write_all("\r\n", 2);
                column = 0;
                ++rows;
            }
            write_character(' ');
            ++column;
            ++i;
            continue;
        }

        word_length = 0;
        while (i + word_length < length && line[i + word_length] != ' ')
            ++word_length;

        if (column != 0 && column + word_length > LINE_WIDTH) {
            write_all("\r\n", 2);
            column = 0;
            ++rows;
        }

        for (j = 0; j < word_length; ++j) {
            if (column == LINE_WIDTH) {
                write_all("\r\n", 2);
                column = 0;
                ++rows;
            }
            write_character(line[i + j]);
            ++column;
        }
        i += word_length;
    }
    return rows;
}

static size_t redraw_line(const char *line, size_t length, size_t old_rows)
{
    char sequence[32];
    int sequence_length;

    write_character('\r');
    if (old_rows > 1) {
        sequence_length = snprintf(sequence, sizeof sequence, "\033[%luA",
            (unsigned long)(old_rows - 1));
        if (sequence_length > 0)
            write_all(sequence, (size_t)sequence_length);
    }
    write_all("\033[J", 3);
    return display_line(line, length);
}

static size_t erase_last_word(char *line, size_t length)
{
    while (length > 0 && line[length - 1] == ' ')
        --length;
    while (length > 0 && line[length - 1] != ' ')
        --length;
    return length;
}

int main(void)
{
    struct termios terminal;
    struct sigaction action;
    char line[BUFFER_SIZE];
    unsigned char character;
    size_t length = 0, rows = 1;
    ssize_t result;
    int escape_state = 0;

    if (tcgetattr(STDIN_FILENO, &saved_terminal) == -1) {
        perror("tcgetattr");
        return EXIT_FAILURE;
    }

    terminal = saved_terminal;
    terminal.c_lflag &= (tcflag_t)~(ICANON | ECHO | IEXTEN | ISIG);
    terminal.c_iflag &= (tcflag_t)~(IXON | ICRNL);
    terminal.c_cc[VMIN] = 1;
    terminal.c_cc[VTIME] = 0;

    if (tcsetattr(STDIN_FILENO, TCSANOW, &terminal) == -1) {
        perror("tcsetattr");
        return EXIT_FAILURE;
    }
    terminal_changed = 1;
    atexit(restore_terminal);

    memset(&action, 0, sizeof action);
    action.sa_handler = handle_signal;
    sigemptyset(&action.sa_mask);
    sigaction(SIGINT, &action, NULL);
    sigaction(SIGHUP, &action, NULL);
    sigaction(SIGTERM, &action, NULL);
    sigaction(SIGQUIT, &action, NULL);

    for (;;) {
        result = read(STDIN_FILENO, &character, 1);
        if (result == -1) {
            if (errno == EINTR)
                continue;
            perror("read");
            return EXIT_FAILURE;
        }
        if (result == 0)
            break;

        if (escape_state == 1) {
            if (character == '[')
                escape_state = 2;
            else if (character == 'O')
                escape_state = 3;
            else {
                escape_state = 0;
                write_character(CTRL_G);
            }
            if (escape_state != 0)
                continue;
        } else if (escape_state == 2 || escape_state == 3) {
            escape_state = 0;
            if (character < 'A' || character > 'D')
                write_character(CTRL_G);
            continue;
        }

        if (character == 27) {
            escape_state = 1;
            continue;
        }

        if (character == CTRL_D) {
            if (length == 0)
                break;
            write_character(CTRL_G);
        } else if (character == saved_terminal.c_cc[VERASE]) {
            if (length > 0) {
                --length;
                rows = redraw_line(line, length, rows);
            } else {
                write_character(CTRL_G);
            }
        } else if (character == saved_terminal.c_cc[VKILL]) {
            length = 0;
            rows = redraw_line(line, length, rows);
        } else if (character == CTRL_W) {
            if (length > 0) {
                length = erase_last_word(line, length);
                rows = redraw_line(line, length, rows);
            } else {
                write_character(CTRL_G);
            }
        } else if (character == '\r' || character == '\n') {
            write_all("\r\n", 2);
            length = 0;
            rows = 1;
        } else if (isprint(character)) {
            if (length + 1 < sizeof line) {
                line[length++] = (char)character;
                rows = redraw_line(line, length, rows);
            } else {
                write_character(CTRL_G);
            }
        } else {
            write_character(CTRL_G);
        }
    }

    write_all("\r\n", 2);
    return EXIT_SUCCESS;
}
