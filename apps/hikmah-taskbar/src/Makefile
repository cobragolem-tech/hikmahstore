CC := gcc
CFLAGS := -O2 -Wall -Wextra -Wno-deprecated-declarations $(shell pkg-config --cflags gtk+-3.0 libwnck-3.0 x11 xcomposite)
LDFLAGS := $(shell pkg-config --libs gtk+-3.0 libwnck-3.0 x11 xcomposite) -lm
SRCS := hikmah-taskbar.c hikmah-startmenu.c hikmah-controlcenter.c

all: hikmah-taskbar hikmah-startmenu hikmah-controlcenter

hikmah-taskbar: $(SRCS) hikmah-taskbar.h
	$(CC) $(CFLAGS) $(SRCS) -o hikmah-taskbar $(LDFLAGS)
	strip --strip-unneeded hikmah-taskbar 2>/dev/null || true

hikmah-startmenu: $(SRCS) hikmah-taskbar.h
	$(CC) $(CFLAGS) -DHIKMAH_STANDALONE_SM $(SRCS) -o hikmah-startmenu $(LDFLAGS)
	strip --strip-unneeded hikmah-startmenu 2>/dev/null || true

hikmah-controlcenter: $(SRCS) hikmah-taskbar.h
	$(CC) $(CFLAGS) -DHIKMAH_STANDALONE_CC $(SRCS) -o hikmah-controlcenter $(LDFLAGS)
	strip --strip-unneeded hikmah-controlcenter 2>/dev/null || true

clean:
	rm -f hikmah-taskbar hikmah-startmenu hikmah-controlcenter
