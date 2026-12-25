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
        if (written == 0) {
            errno = EIO;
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

static void redraw_line(const char *line, size_t length)
{
    write_all("\r\033[2K", 5);
    write_all(line, length);
}

struct wrapped_line {
    char text[LINE_WIDTH];
    size_t length;
    struct wrapped_line *previous;
};

static void clear_history(struct wrapped_line **history)
{
    while (*history != NULL) {
        struct wrapped_line *row = *history;
        *history = row->previous;
        free(row);
    }
}

static void redraw_after_delete(char *line, size_t *length,
    struct wrapped_line **history)
{
    redraw_line(line, *length);
    if (*length != 0 || *history == NULL)
        return;

    struct wrapped_line *row = *history;
    *history = row->previous;
    *length = row->length;
    memcpy(line, row->text, *length);
    free(row);
    write_all("\033[A", 3);
    redraw_line(line, *length);
}

static int append_character(char *line, size_t *length, unsigned char character,
    struct wrapped_line **history)
{
    if (*length == LINE_WIDTH) {
        size_t word_start = *length;
        if (character != ' ') {
            while (word_start > 0 && line[word_start - 1] != ' ')
                --word_start;
        }
        struct wrapped_line *row = malloc(sizeof *row);
        if (row == NULL)
            return -1;
        row->length = word_start == 0 ? *length : word_start;
        memcpy(row->text, line, row->length);
        row->previous = *history;
        *history = row;

        if (word_start > 0 && word_start < *length) {
            redraw_line(line, word_start);
            *length -= word_start;
            memmove(line, line + word_start, *length);
        } else {
            *length = 0;
        }
        write_all("\r\n", 2);
        write_all(line, *length);
    }
    line[(*length)++] = (char)character;
    write_character((char)character);
    return 0;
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
    char line[LINE_WIDTH];
    unsigned char character;
    size_t length = 0;
    struct wrapped_line *history = NULL;
    ssize_t result;
    int escape_state = 0;

    if (tcgetattr(STDIN_FILENO, &saved_terminal) == -1) {
        perror("tcgetattr");
        return EXIT_FAILURE;
    }

    terminal = saved_terminal;
    terminal.c_lflag &= (tcflag_t)~(ICANON | ECHO | ECHONL | IEXTEN | ISIG);
    terminal.c_iflag &= (tcflag_t)~(IXON | ICRNL | IGNCR | INLCR);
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
            clear_history(&history);
            return EXIT_FAILURE;
        }
        if (result == 0)
            break;

        if (escape_state == 1) {
            escape_state = 0;
            if (character == '[' || character == 'O') {
                escape_state = 2;
                continue;
            }
        } else if (escape_state == 2) {
            if (character >= 0x20 && character <= 0x3f)
                continue;
            escape_state = 0;
            if (character >= 0x40 && character <= 0x7e)
                continue;
        }

        if (character == 27) {
            write_character(CTRL_G);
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
                redraw_after_delete(line, &length, &history);
            } else {
                write_character(CTRL_G);
            }
        } else if (character == saved_terminal.c_cc[VKILL]) {
            length = 0;
            redraw_after_delete(line, &length, &history);
        } else if (character == CTRL_W) {
            if (length > 0) {
                length = erase_last_word(line, length);
                redraw_after_delete(line, &length, &history);
            } else {
                write_character(CTRL_G);
            }
        } else if (character == '\r' || character == '\n') {
            write_all("\r\n", 2);
            length = 0;
            clear_history(&history);
        } else if (isprint(character)) {
            if (append_character(line, &length, character, &history) == -1) {
                perror("malloc");
                clear_history(&history);
                return EXIT_FAILURE;
            }
        } else {
            write_character(CTRL_G);
        }
    }

    write_all("\r\n", 2);
    clear_history(&history);
    return EXIT_SUCCESS;
}
