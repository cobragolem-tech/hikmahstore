CC      := gcc
CFLAGS  := -O2 -Wall -Wextra -Wno-deprecated-declarations $(shell pkg-config --cflags gtk+-3.0)
LDFLAGS := $(shell pkg-config --libs gtk+-3.0) -lm

all: hikmah-desktop-pins

hikmah-desktop-pins: hikmah-desktop-pins.c
	$(CC) $(CFLAGS) hikmah-desktop-pins.c -o hikmah-desktop-pins $(LDFLAGS)
	strip --strip-unneeded hikmah-desktop-pins 2>/dev/null || true

clean:
	rm -f hikmah-desktop-pins
