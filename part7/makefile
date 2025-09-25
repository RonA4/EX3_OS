CC = gcc
CFLAGS = -Wall -pthread

all: client server

client: client_threaded.c
	$(CC) $(CFLAGS) client_threaded.c -o client

server: server_threaded.c
	$(CC) $(CFLAGS) server_threaded.c -o server

clean:
	rm -f client server

.PHONY: all clean
