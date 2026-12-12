CC := gcc
CFLAGS := -O2 -Wall -Wextra -Wno-deprecated-declarations $(shell pkg-config --cflags gtk+-3.0)
LDFLAGS := $(shell pkg-config --libs gtk+-3.0)

all: hikmah-control

hikmah-control: hikmah-control.c
	$(CC) $(CFLAGS) hikmah-control.c -o hikmah-control $(LDFLAGS)
	strip --strip-unneeded hikmah-control 2>/dev/null || true

clean:
	rm -f hikmah-control
