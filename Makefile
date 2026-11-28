CC = gcc
CFLAGS = -Wall -Wextra -O2
LDLIBS = -pthread

PROGRAMAS = servidor cliente

all: $(PROGRAMAS)

servidor: servidor.c servidor.h comun.h
	$(CC) $(CFLAGS) -o $@ servidor.c $(LDLIBS)

cliente: cliente.c cliente.h comun.h
	$(CC) $(CFLAGS) -o $@ cliente.c $(LDLIBS)

clean:
	rm -f $(PROGRAMAS)

.PHONY: all clean
