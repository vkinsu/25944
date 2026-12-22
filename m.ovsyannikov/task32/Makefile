CC = gcc
CFLAGS = -Wall -Wextra -std=gnu99
LIBS = -lsocket -lnsl

all: server client

server: server.c msocket.h
	$(CC) $(CFLAGS) server.c -o server $(LIBS)

client: client.c msocket.h
	$(CC) $(CFLAGS) client.c -o client $(LIBS)

demo: all
	sh demo.sh

compare: all
	sh ../compare.sh

clean:
	rm -f server client
