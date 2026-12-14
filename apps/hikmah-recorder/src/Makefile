CC      := gcc
CFLAGS  := -O2 -Wall -Wextra -Wno-deprecated-declarations $(shell pkg-config --cflags gtk+-3.0)
LDFLAGS := $(shell pkg-config --libs gtk+-3.0) -lm -lpthread

all: hikmah-recorder

hikmah-recorder: hikmah-recorder.c
	$(CC) $(CFLAGS) hikmah-recorder.c -o hikmah-recorder $(LDFLAGS)
	strip --strip-unneeded hikmah-recorder 2>/dev/null || true

clean:
	rm -f hikmah-recorder
