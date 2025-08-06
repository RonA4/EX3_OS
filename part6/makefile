
CC = gcc
CFLAGS = -I../part5
LIBS = ../part5/libreactor.a -lm
all: server_reactor client_reactor

server_reactor: server_reactor.o
	$(CC) $^ $(LIBS) -o $@

server_reactor.o: server_reactor.c
	$(CC) $(CFLAGS) -c $< -o $@


client_reactor: client_reactor.o
	$(CC) $^ $(LIBS) -o $@

client_reactor.o: client_reactor.c
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f *.o server_reactor client_reactor
