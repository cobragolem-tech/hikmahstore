CC      := gcc
CFLAGS  := -O2 -Wall -Wextra -Wno-deprecated-declarations $(shell pkg-config --cflags gtk+-3.0)
LDFLAGS := $(shell pkg-config --libs gtk+-3.0) -lm -lpthread
SRCS    := hs_icons.c hs_backend.c hs_flathub.c hs_detail.c hs_store_ui.c

all: hikmah-store

hikmah-store: $(SRCS) hikmah-store.h
	$(CC) $(CFLAGS) $(SRCS) -o hikmah-store $(LDFLAGS)
	strip --strip-unneeded hikmah-store 2>/dev/null || true

clean:
	rm -f hikmah-store
