# SPDX-License-Identifier: MIT
# Copyright (c) 2026 mgsgo
#
# Host test of the shared headers in ../../include.
#   make        build, freestanding compile check, run
#   make clean

CC      = gcc
INC     := ../../include
CFLAGS  := -std=c99 -Wall -Wextra -Wpedantic -Werror -O2 -I$(INC)
HEADERS := $(wildcard $(INC)/*.h)

.PHONY: all run freestanding clean

all: run

proto_test: proto_test.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ proto_test.c

freestanding: freestanding_check.c $(HEADERS)
	$(CC) $(CFLAGS) -ffreestanding -c -o freestanding_check.o freestanding_check.c

run: proto_test freestanding
	./proto_test

clean:
	rm -f proto_test proto_test.exe freestanding_check.o
