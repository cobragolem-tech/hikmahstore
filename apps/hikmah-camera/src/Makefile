CC      := gcc
CFLAGS  := -O2 -Wall -Wextra -Wno-deprecated-declarations $(shell pkg-config --cflags gtk+-3.0)
LDFLAGS := $(shell pkg-config --libs gtk+-3.0) -lm -lpthread
SRCS    := hc_v4l2.c hc_cam_ui.c

all: hikmah-camera

hikmah-camera: $(SRCS) hikmah-camera.h
	$(CC) $(CFLAGS) $(SRCS) -o hikmah-camera $(LDFLAGS)
	strip --strip-unneeded hikmah-camera 2>/dev/null || true

clean:
	rm -f hikmah-camera
