CC = gcc
CFLAGS = -std=gnu99 -Wall -Wextra
LDLIBS = $$(if [ "$$(uname -s)" = SunOS ]; then echo -lsocket -lnsl; fi)

all: server client

server: server.c common.h Makefile
	$(CC) $(CFLAGS) server.c -o server $(LDLIBS) -lrt

client: client.c common.h Makefile
	$(CC) $(CFLAGS) client.c -o client $(LDLIBS)

clean:
	rm -f server client
