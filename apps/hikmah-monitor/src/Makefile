CC      := gcc
CFLAGS  := -O2 -Wall -Wextra -Wno-deprecated-declarations $(shell pkg-config --cflags gtk+-3.0 x11)
LDFLAGS := $(shell pkg-config --libs gtk+-3.0 x11) -lm
SRCS    := hm_sys.c hm_perf.c hm_ui.c

all: hikmah-monitor

hikmah-monitor: $(SRCS) hikmah-monitor.h
	$(CC) $(CFLAGS) $(SRCS) -o hikmah-monitor $(LDFLAGS)
	strip --strip-unneeded hikmah-monitor 2>/dev/null || true

clean:
	rm -f hikmah-monitor
