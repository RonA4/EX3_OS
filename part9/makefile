CC = gcc
CFLAGS = -Wall -pthread

all: server client

server: server_proactor.c
	$(CC) $(CFLAGS) server_proactor.c -L../part8 -lproactor -lm -o server

client: client_proactor.c
	$(CC) $(CFLAGS) client_proactor.c -o client

clean:
	rm -f server client

.PHONY: all clean