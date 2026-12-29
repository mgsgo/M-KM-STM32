# SPDX-License-Identifier: MIT
# Copyright (c) 2026 mgsgo
#
# USB-KM DFU bootloader (STM32F103, 7 KB at 0x08000000).
#
#   make                      build build/bootloader.{elf,bin,hex,map}
#   make TOOLCHAIN=<dir>/arm-none-eabi-
#                             use a toolchain that is not on PATH: TOOLCHAIN
#                             is the full tool prefix (same meaning as in
#                             firmware/Makefile); default: arm-none-eabi-
#   make check                build, then compare the descriptors in the image
#                             with docs/spec/07 (needs Python 3; pass
#                             PYTHON=python where python3 is not on PATH)
#
# No libc/libgcc is linked. -fno-tree-loop-distribute-patterns keeps GCC from
# turning copy/clear loops into memcpy/memset calls; if a future change makes
# the compiler emit such a call anyway, the link fails and says so.
#   make clean
#
# Recipes use POSIX sh commands (mkdir -p, rm -rf). On Windows run this with a
# make that ships a sh (e.g. the one in STM32CubeCLT, or MSYS2).

TOOLCHAIN ?= arm-none-eabi-
PYTHON    ?= python3

CC      := $(TOOLCHAIN)gcc
OBJCOPY := $(TOOLCHAIN)objcopy
SIZE    := $(TOOLCHAIN)size

BUILD   := build
TARGET  := $(BUILD)/bootloader

SRCS := src/startup.c src/main.c src/boot.c src/hw.c src/flash.c \
        src/serial.c src/desc.c src/usbd.c src/dfu.c
OBJS := $(patsubst src/%.c,$(BUILD)/%.o,$(SRCS))
DEPS := $(OBJS:.o=.d)

CPUFLAGS := -mcpu=cortex-m3 -mthumb
CFLAGS   := $(CPUFLAGS) -std=c11 -Os -g \
            -Wall -Wextra \
            -ffreestanding -fno-common \
            -ffunction-sections -fdata-sections \
            -fno-tree-loop-distribute-patterns \
            -I../include -MMD -MP $(EXTRA_CFLAGS)
LDFLAGS  := $(CPUFLAGS) -nostdlib -nostartfiles -T link.ld \
            -Wl,--gc-sections -Wl,-Map=$(TARGET).map -Wl,--cref

.PHONY: all clean check size

all: $(TARGET).bin $(TARGET).hex size

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/%.o: src/%.c Makefile | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET).elf: $(OBJS) link.ld
	$(CC) $(LDFLAGS) $(OBJS) -o $@

$(TARGET).bin: $(TARGET).elf
	$(OBJCOPY) -O binary $< $@

$(TARGET).hex: $(TARGET).elf
	$(OBJCOPY) -O ihex $< $@

size: $(TARGET).elf
	$(SIZE) $<

check: $(TARGET).bin
	$(PYTHON) -I scripts/check_descriptors.py --elf $(TARGET).elf --bin $(TARGET).bin \
		--spec ../docs/spec/07-hid-and-descriptors.md

clean:
	rm -rf $(BUILD)

-include $(DEPS)
