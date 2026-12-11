CC := gcc
CFLAGS := -O2 -Wall -Wextra $(shell pkg-config --cflags gtk+-3.0 vte-2.91)
LDFLAGS := $(shell pkg-config --libs gtk+-3.0 vte-2.91)

all: markaz

markaz: markaz.c
	$(CC) $(CFLAGS) markaz.c -o markaz $(LDFLAGS)
	strip --strip-unneeded markaz 2>/dev/null || true

clean:
	rm -f markaz
