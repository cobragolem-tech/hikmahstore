CC := gcc
CFLAGS := -O2 -Wall -Wextra -Wno-deprecated-declarations $(shell pkg-config --cflags gtk+-3.0 libwnck-3.0 x11 xcomposite)
LDFLAGS := $(shell pkg-config --libs gtk+-3.0 libwnck-3.0 x11 xcomposite) -lm

SRCS := hikmah-taskbar.c hikmah-startmenu.c hikmah-controlcenter.c

all: hikmah-taskbar

hikmah-taskbar: $(SRCS) hikmah-taskbar.h
	$(CC) $(CFLAGS) $(SRCS) -o hikmah-taskbar $(LDFLAGS)
	strip --strip-unneeded hikmah-taskbar 2>/dev/null || true

clean:
	rm -f hikmah-taskbar
