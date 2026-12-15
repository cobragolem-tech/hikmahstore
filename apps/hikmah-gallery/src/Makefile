CC      := gcc
CFLAGS  := -O2 -Wall -Wextra -Wno-deprecated-declarations $(shell pkg-config --cflags gtk+-3.0)
LDFLAGS := $(shell pkg-config --libs gtk+-3.0) -lm -lpthread
SRCS    := hg_core.c hg_video.c hg_editor.c hg_ui.c

all: hikmah-gallery

hikmah-gallery: $(SRCS) hikmah-gallery.h
	$(CC) $(CFLAGS) $(SRCS) -o hikmah-gallery $(LDFLAGS)
	strip --strip-unneeded hikmah-gallery 2>/dev/null || true

clean:
	rm -f hikmah-gallery
