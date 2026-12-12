CC := gcc
CFLAGS := -O2 -Wall -Wextra $(shell pkg-config --cflags gtk+-3.0 libwnck-3.0 x11)
LDFLAGS := $(shell pkg-config --libs gtk+-3.0 libwnck-3.0 x11)

all: hikmah-taskbar

hikmah-taskbar: hikmah-taskbar.c
	$(CC) $(CFLAGS) hikmah-taskbar.c -o hikmah-taskbar $(LDFLAGS)
	strip --strip-unneeded hikmah-taskbar 2>/dev/null || true

clean:
	rm -f hikmah-taskbar
