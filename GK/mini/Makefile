CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic

.PHONY: all clean

all: mini_server mini_client

mini_server: mini_server.c
	$(CC) $(CFLAGS) -pthread mini_server.c -o mini_server

mini_client: mini_client.c
	$(CC) $(CFLAGS) mini_client.c -o mini_client

clean:
	rm -f mini_server mini_client
