CC      := gcc
CFLAGS  := -O2 -Wall -Wextra -Wno-deprecated-declarations $(shell pkg-config --cflags gtk+-3.0)
LDFLAGS := $(shell pkg-config --libs gtk+-3.0) -lm -lpthread
SRCS    := hr_audio.c hr_ui.c

all: hikmah-recorder

hikmah-recorder: $(SRCS) hikmah-recorder.h
	$(CC) $(CFLAGS) $(SRCS) -o hikmah-recorder $(LDFLAGS)
	strip --strip-unneeded hikmah-recorder 2>/dev/null || true

clean:
	rm -f hikmah-recorder
