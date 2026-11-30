CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic
SERVER_LIBS = -pthread

.PHONY: all clean test

all: server client

server: server.c
	$(CC) $(CFLAGS) $(SERVER_LIBS) server.c -o server

client: client.c
	$(CC) $(CFLAGS) client.c -o client

test: all
	python3 test_solution.py

clean:
	rm -f server client
