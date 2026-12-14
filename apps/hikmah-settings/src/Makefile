CC := gcc
CFLAGS := -O2 -Wall -Wextra -Wno-deprecated-declarations $(shell pkg-config --cflags gtk+-3.0 x11)
LDFLAGS := $(shell pkg-config --libs gtk+-3.0 x11)
SRCS := hikmah-settings.c page_connections.c page_display_style.c page_apps.c page_system.c

all: hikmah-settings hikmah-screensaver

hikmah-settings: $(SRCS) hikmah-settings.h
	$(CC) $(CFLAGS) $(SRCS) -o hikmah-settings $(LDFLAGS)
	strip --strip-unneeded hikmah-settings 2>/dev/null || true

hikmah-screensaver: hikmah-screensaver.c
	$(CC) $(CFLAGS) hikmah-screensaver.c -o hikmah-screensaver $(LDFLAGS)
	strip --strip-unneeded hikmah-screensaver 2>/dev/null || true

clean:
	rm -f hikmah-settings hikmah-screensaver
