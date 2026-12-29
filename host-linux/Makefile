# SPDX-License-Identifier: MIT
# Copyright (c) 2026 mgsgo

CC     ?= gcc
CFLAGS ?= -O2
CFLAGS += -std=gnu11 -Wall -Wextra
PREFIX ?= /usr/local

UDEV_SRC  = udev/99-usb-km.rules
UDEV_DEST = /etc/udev/rules.d/99-usb-km.rules

SRCS = src/usbkmhost.c src/util.c src/slave.c src/hotkey.c
HDRS = src/util.h src/slave.h src/hotkey.h
BIN  = bin/usbkmhost

all: $(BIN)

$(BIN): $(SRCS) $(HDRS)
	@mkdir -p bin
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(SRCS)

install: $(BIN)
	install -D -m 0755 $(BIN) $(DESTDIR)$(PREFIX)/bin/usbkmhost
	install -D -m 0644 $(UDEV_SRC) $(DESTDIR)$(UDEV_DEST)
	udevadm control --reload-rules
	udevadm trigger --subsystem-match=hidraw --attr-match=idVendor=1209 || \
	    udevadm trigger --subsystem-match=hidraw

clean:
	rm -rf bin

.PHONY: all install clean
