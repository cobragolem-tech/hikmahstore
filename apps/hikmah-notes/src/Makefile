CC      := gcc
CFLAGS  := -O2 -Wall -Wextra -Wno-deprecated-declarations $(shell pkg-config --cflags gtk+-3.0)
LDFLAGS := $(shell pkg-config --libs gtk+-3.0)

all: hikmah-notes

hikmah-notes: hikmah-notes.c notes_core.c notes_core.h
	$(CC) $(CFLAGS) hikmah-notes.c notes_core.c -o hikmah-notes $(LDFLAGS)
	strip --strip-unneeded hikmah-notes 2>/dev/null || true

clean:
	rm -f hikmah-notes
