CC=gcc
CFLAGS=-Ilib
LDFLAGS=
LDLIBS=-lsqlite3

all: main

example: example.o tui_lib.o
	$(CC) -o example example.o tui_lib.o $(LDLIBS)

example.o: example.c
	$(CC) $(CFLAGS) -c example.c

example_layout: example_layout.o tui_lib.o
	$(CC) -o example_layout example_layout.o tui_lib.o $(LDLIBS)

example_layout.o: example_layout.c
	$(CC) $(CFLAGS) -c example_layout.c

test: test.o db.o
	$(CC) -o test test.o db.o $(LDLIBS)
	./test

test.o: test.c
	$(CC) $(CFLAGS) -c test.c

main: main.o db.o tui_lib.o
	$(CC) -o main main.o db.o tui_lib.o $(LDLIBS)

main.o: main.c
	$(CC) $(CFLAGS) -c main.c

db.o: lib/db.c
	$(CC) $(CFLAGS) -c lib/db.c

tui_lib.o: lib/tui_lib.c
	$(CC) $(CFLAGS) -c lib/tui_lib.c

clean:
	rm -f main main.o db.o tui_lib.o
	rm -f test test.o test_students.db test_init.db
	rm -f example example.o