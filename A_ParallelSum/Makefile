CC = gcc
CFLAGS = -Wall -Wextra -O2

all: parallel_sum

parallel_sum: parallel_sum.c
	$(CC) $(CFLAGS) -o parallel_sum parallel_sum.c

clean:
	rm -f parallel_sum
