CC = gcc
CFLAGS = -Wall -Wextra -pedantic -std=c11
LDFLAGS =
LDLIBS =

all: lab25

lab25: task25.c
	@readline_libs="-lreadline"; \
	if [ "$$(uname -s)" = Linux ] && [ "$$($(CC) -print-file-name=libreadline.so)" = libreadline.so ]; then readline_libs="-l:libreadline.so.8"; fi; \
	$(CC) $(CFLAGS) $(LDFLAGS) task25.c -o lab25 $(LDLIBS) $$readline_libs

clean:
	rm -f lab25

.PHONY: all clean
