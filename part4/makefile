CC = gcc
CFLAGS = -Wall

all: clientCH serverCH

clientCH: clientCH.c
	$(CC) $(CFLAGS) clientCH.c -o clientCH

serverCH: serverCH.c
	$(CC) $(CFLAGS) serverCH.c -o serverCH

clean:
	rm -f clientCH serverCH
