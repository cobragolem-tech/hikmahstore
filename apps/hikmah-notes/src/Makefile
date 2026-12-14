CC      := gcc
CFLAGS  := -O2 -Wall -Wextra -Wno-deprecated-declarations $(shell pkg-config --cflags gtk+-3.0)
LDFLAGS := $(shell pkg-config --libs gtk+-3.0)

all: hikmah-notes

hikmah-notes: hikmah-notes.c
	$(CC) $(CFLAGS) hikmah-notes.c -o hikmah-notes $(LDFLAGS)
	strip --strip-unneeded hikmah-notes 2>/dev/null || true

clean:
	rm -f hikmah-notes
