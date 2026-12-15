CC      := gcc
CFLAGS  := -O2 -Wall -Wextra -Wno-deprecated-declarations $(shell pkg-config --cflags gtk+-3.0 x11 xtst)
LDFLAGS := $(shell pkg-config --libs gtk+-3.0 x11 xtst) -lm
SRCS    := hc_core.c hc_ui.c

all: hikmah-clipboard

hikmah-clipboard: $(SRCS) hikmah-clipboard.h
	$(CC) $(CFLAGS) $(SRCS) -o hikmah-clipboard $(LDFLAGS)
	strip --strip-unneeded hikmah-clipboard 2>/dev/null || true

clean:
	rm -f hikmah-clipboard
