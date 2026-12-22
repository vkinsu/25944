CC = gcc
CFLAGS = -Wall -Wextra -pedantic -std=c11
CPPFLAGS = -D_XOPEN_SOURCE=700 -D_DEFAULT_SOURCE -D_DARWIN_C_SOURCE -D__EXTENSIONS__
LDFLAGS =
LDLIBS =

all: server client

server: server.c ../common/unix_socket.c ../common/unix_socket.h
	@socket_libs=""; if [ "$$(uname -s)" = SunOS ]; then socket_libs="-lsocket -lnsl"; fi; \
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) server.c ../common/unix_socket.c -o server $(LDLIBS) $$socket_libs

client: client.c ../common/socket_client.c ../common/unix_socket.c ../common/unix_socket.h
	@socket_libs=""; if [ "$$(uname -s)" = SunOS ]; then socket_libs="-lsocket -lnsl"; fi; \
	readline_libs="-lreadline"; \
	if [ "$$(uname -s)" = Linux ] && [ "$$($(CC) -print-file-name=libreadline.so)" = libreadline.so ]; then readline_libs="-l:libreadline.so.8"; fi; \
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) client.c ../common/socket_client.c ../common/unix_socket.c -o client $(LDLIBS) $$socket_libs $$readline_libs

clean:
	rm -f server client

.PHONY: all clean
