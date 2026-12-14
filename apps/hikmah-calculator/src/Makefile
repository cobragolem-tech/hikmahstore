CC      := gcc
CFLAGS  := -O2 -Wall -Wextra -Wno-deprecated-declarations $(shell pkg-config --cflags gtk+-3.0)
LDFLAGS := $(shell pkg-config --libs gtk+-3.0) -lm

all: hikmah-calculator

hikmah-calculator: hikmah-calculator.c calc_engine.c calc_engine.h
	$(CC) $(CFLAGS) hikmah-calculator.c calc_engine.c -o hikmah-calculator $(LDFLAGS)
	strip --strip-unneeded hikmah-calculator 2>/dev/null || true

clean:
	rm -f hikmah-calculator
