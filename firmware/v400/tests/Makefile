# SPDX-License-Identifier: MIT
# Copyright (c) 2026 mgsgo
#
# Host unit test of the hardware independent firmware modules.
#   make            build and run (needs a host C compiler, e.g. gcc)
#   make OUT=/tmp/x put the executable elsewhere
#   make clean

CC     ?= gcc
OUT    ?= .
CFLAGS := -std=c99 -Wall -Wextra -Wpedantic -Werror -O2 -I../../../include -I../src

SRCS := host_test.c ../src/master_logic.c ../src/hid_queue.c ../src/serial_no.c

.PHONY: all run clean

all: run

$(OUT)/host_test: $(SRCS) $(wildcard ../src/*.h) $(wildcard ../../../include/*.h)
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ $(SRCS)

run: $(OUT)/host_test
	$(OUT)/host_test

clean:
	rm -f $(OUT)/host_test $(OUT)/host_test.exe
