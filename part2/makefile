CC = gcc
CFLAGS = -Wall -pg -O2
LDFLAGS = -lm

all: dyn_array linked_list

dyn_array: dyn_array.c
	$(CC) $(CFLAGS) dyn_array.c -o dyn_array $(LDFLAGS)

linked_list: linked_list.c
	$(CC) $(CFLAGS) linked_list.c -o linked_list $(LDFLAGS)

profile_dyn: dyn_array
	./dyn_array
	gprof dyn_array gmon.out > dyn_array_profile.txt
	rm -f gmon.out

profile_list: linked_list
	./linked_list
	gprof linked_list gmon.out > linked_list_profile.txt
	rm -f gmon.out

clean:
	rm -f dyn_array linked_list gmon.out dyn_array_profile.txt linked_list_profile.txt
