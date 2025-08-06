 
SRC = reactor.c
OBJ = reactor.o
LIB = libreactor.a

CC = gcc
AR = ar rcs
CFLAGS = -Wall -Wextra -pedantic -std=c99


all: $(LIB)

$(LIB): $(OBJ)
	$(AR) $(LIB) $(OBJ)

%.o: %.c reactor.h
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJ) $(LIB)
