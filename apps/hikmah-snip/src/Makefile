CC      := gcc
CFLAGS  := -O2 -Wall -Wextra -Wno-deprecated-declarations $(shell pkg-config --cflags gtk+-3.0 x11)
LDFLAGS := $(shell pkg-config --libs gtk+-3.0 x11) -lm
SRCS    := hs_x11.c hs_ui.c

all: hikmah-snip

hikmah-snip: $(SRCS) hikmah-snip.h
	$(CC) $(CFLAGS) $(SRCS) -o hikmah-snip $(LDFLAGS)
	strip --strip-unneeded hikmah-snip 2>/dev/null || true

clean:
	rm -f hikmah-snip
