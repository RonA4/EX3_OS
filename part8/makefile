CC = gcc
AR = ar rcs
CFLAGS = -Wall -Wextra -pedantic -std=c99

SRC = proactor.c
OBJ = proactor.o
LIB = libproactor.a

all: $(LIB)

$(LIB): $(OBJ)
	$(AR) $(LIB) $(OBJ)

$(OBJ): $(SRC) proactor.h
	$(CC) $(CFLAGS) -c $(SRC) -o $(OBJ)

clean:
	rm -f $(OBJ) $(LIB)

.PHONY: all clean