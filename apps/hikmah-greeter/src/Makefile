CC      := gcc
CFLAGS  := -O2 -Wall -Wextra -Wno-deprecated-declarations $(shell pkg-config --cflags gtk+-3.0 liblightdm-gobject-1)
LDFLAGS := $(shell pkg-config --libs gtk+-3.0 liblightdm-gobject-1) -lm -lpam -lpthread
SRCS    := hg_gfx.c hg_osk.c hg_greeter.c

all: hikmah-greeter

hikmah-greeter: $(SRCS) hikmah-greeter.h
	$(CC) $(CFLAGS) $(SRCS) -o hikmah-greeter $(LDFLAGS)
	strip --strip-unneeded hikmah-greeter 2>/dev/null || true

clean:
	rm -f hikmah-greeter
