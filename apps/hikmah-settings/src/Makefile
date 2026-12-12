CC := gcc
CFLAGS := -O2 -Wall -Wextra -Wno-deprecated-declarations $(shell pkg-config --cflags gtk+-3.0 x11)
LDFLAGS := $(shell pkg-config --libs gtk+-3.0 x11)
SRCS := hikmah-settings.c page_appearance.c page_apps.c page_system.c

all: hikmah-settings

hikmah-settings: $(SRCS) hikmah-settings.h
	$(CC) $(CFLAGS) $(SRCS) -o hikmah-settings $(LDFLAGS)
	strip --strip-unneeded hikmah-settings 2>/dev/null || true

clean:
	rm -f hikmah-settings
