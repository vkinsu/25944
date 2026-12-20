CC = gcc
CFLAGS = -Wall -Wextra -std=gnu99
LIBS = -lsocket -lnsl

all: server client

server: server.c ; $(CC) $(CFLAGS) server.c -o server $(LIBS)

client: client.c ; $(CC) $(CFLAGS) client.c -o client $(LIBS)

clean: ; rm -f server client
