all: server client

server: server.c
	gcc -std=c99 -Wall -Wextra server.c -o server -lsocket -lnsl

client: client.c
	gcc -std=c99 -Wall -Wextra client.c -o client -lsocket -lnsl

clean:
	rm -f server client

.PHONY: all clean
