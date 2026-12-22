
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <termios.h>
#include <ctype.h>
#include <string.h>

#define MAX_LINE_LENGTH 40
#define BACKSPACE write(1, "\b \b", 3)
#define BELL write(1, "\a", 1)

void wrap_line(char *line, int *pos) {
    int end = *pos;
    int start = end;

    while (start > 0 && line[start - 1] != ' ') {
        start--;
    }

    for (int i = start; i < end; i++) {
        BACKSPACE;
    }

    write(1, "\n", 1);
    write(1, line + start, end - start);

    memmove(line, line + start, end - start);
    *pos = end - start;
}

int main() {
    struct termios tty_orig, tty;
    char line[MAX_LINE_LENGTH + 1];
    unsigned char ch;
    unsigned char eofChar, eraseChar, killChar;
    unsigned char wordEraseChar = 23;
    int pos = 0;

    if (!isatty(0)) {
        printf("ERROR: stdin does not represent a terminal\n");
        return 1;
    }

    if (tcgetattr(0, &tty) == -1) {
        printf("ERROR: failed to get terminal settings\n");
        return 2;
    }

    tty_orig = tty;

    eofChar = tty_orig.c_cc[VEOF];
    eraseChar = tty_orig.c_cc[VERASE];
    killChar = tty_orig.c_cc[VKILL];

    tty.c_lflag &= ~(ICANON | ECHO | ISIG);
    tty.c_cc[VMIN] = 1;
    tty.c_cc[VTIME] = 0;

    if (tcsetattr(0, TCSANOW, &tty) == -1) {
        printf("ERROR: failed to set terminal settings\n");
        return 3;
    }

    while (read(0, &ch, 1) > 0) {

        if (ch == eofChar && pos == 0) {
            break;
        }

        else if (ch == eraseChar && pos > 0) {
            BACKSPACE;
            pos--;
        }

        else if (ch == killChar && pos > 0) {
            while (pos > 0) {
                BACKSPACE;
                pos--;
            }
        }

        else if (ch == wordEraseChar && pos > 0) {
            while (pos > 0 && line[pos - 1] == ' ') {
                BACKSPACE;
                pos--;
            }

            while (pos > 0 && line[pos - 1] != ' ') {
                BACKSPACE;
                pos--;
            }
        }

        else if (ch == '\n') {
            write(1, &ch, 1);
            pos = 0;
        }

        else if (!isprint(ch)) {
            BELL;
        }

        else {
            if (pos == MAX_LINE_LENGTH) {
                if (ch == ' ') {
                    write(1, "\n", 1);
                    pos = 0;
                    continue;
                }

                wrap_line(line, &pos);
            }

            write(1, &ch, 1);
            line[pos++] = ch;
        }
    }

    tcsetattr(0, TCSANOW, &tty_orig);

    return 0;
}
