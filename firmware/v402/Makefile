# SPDX-License-Identifier: MIT
# Copyright (c) 2026 mgsgo
#
# USB-KM application firmware (one image, MASTER/SLAVE role by PB8 strap).
#
#   make                          build build/firmware.{elf,bin,hex,map}
#   make TOOLCHAIN=<dir>/arm-none-eabi-   use a toolchain that is not on PATH
#                                 (full tool prefix, same as bootloader/Makefile)
#   make check                    descriptor check against docs/spec/07 (Python
#                                 3; pass PYTHON=python where python3 is not on
#                                 PATH)
#   make dfu SERIAL=<sn> DFU_TOOL=<tool>   download over DFU (see below)
#   make clean
#
# Recipes use POSIX shell commands (mkdir -p, rm -rf). On Windows run a GNU
# make that comes with sh/mkdir/rm on PATH (for example the make bundled with
# STM32CubeIDE).

TOOLCHAIN ?= arm-none-eabi-
PYTHON    ?= python3

CC      := $(TOOLCHAIN)gcc
OBJCOPY := $(TOOLCHAIN)objcopy
SIZE    := $(TOOLCHAIN)size

BUILD   := build
TARGET  := $(BUILD)/firmware

SRCS := \
	src/startup.c \
	src/mem.c \
	src/clock.c \
	src/board.c \
	src/uart.c \
	src/link.c \
	src/serial_no.c \
	src/usb_core.c \
	src/usb_desc.c \
	src/hid_queue.c \
	src/master_logic.c \
	src/master.c \
	src/slave.c \
	src/xvc.c \
	src/xvc_usb.c \
	src/jtag_io.c \
	src/jtag_hw.c \
	src/display.c \
	src/main.c

OBJS := $(patsubst src/%.c,$(BUILD)/%.o,$(SRCS))
DEPS := $(OBJS:.o=.d)

ARCH := -mcpu=cortex-m3 -mthumb -mfloat-abi=soft

CFLAGS := $(ARCH) -std=c99 -Os -g3 \
	-Wall -Wextra -Wshadow -Wstrict-prototypes -Wmissing-prototypes \
	-ffreestanding -fno-builtin -fno-common \
	-fno-tree-loop-distribute-patterns \
	-ffunction-sections -fdata-sections \
	-Iinclude -Isrc -MMD -MP

LDFLAGS := $(ARCH) -nostdlib -nostartfiles -T link.ld \
	-Wl,--gc-sections -Wl,-Map=$(TARGET).map -Wl,--cref

.PHONY: all clean check size

all: $(TARGET).bin $(TARGET).hex size

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(CFLAGS) -c -o $@ $<

$(TARGET).elf: $(OBJS) link.ld
	$(CC) $(LDFLAGS) -o $@ $(OBJS)

$(TARGET).bin: $(TARGET).elf
	$(OBJCOPY) -O binary $< $@

$(TARGET).hex: $(TARGET).elf
	$(OBJCOPY) -O ihex $< $@

size: $(TARGET).elf
	$(SIZE) $<

check: $(TARGET).bin
	$(PYTHON) -I scripts/check_descriptors.py --elf $(TARGET).elf --bin $(TARGET).bin --spec ../../docs/spec/07-hid-and-descriptors.md --spec ../../docs/spec/12-v401-master-descriptors.md --spec ../../docs/spec/13-v402-master-interface-names.md

clean:
	rm -rf $(BUILD)

# ---- DFU download through the bootloader (docs/spec/10 sections 2, 7) ----
# The DFU flashing tool and the board serials are supplied by the caller:
#   make dfu DFU_TOOL=<path/to/dfu tool .py> SERIAL=<24-hex serial>
#   make dfu-master DFU_TOOL=... MASTER_SERIAL=<sn>
#   make dfu-slave  DFU_TOOL=... SLAVE_SERIAL=<sn>
DFU_TOOL      ?=
SERIAL        ?=
MASTER_SERIAL ?=
SLAVE_SERIAL  ?=

.PHONY: dfu dfu-master dfu-slave dfu-tool-set

dfu-tool-set:
	@test -n "$(DFU_TOOL)" || { echo "set DFU_TOOL=<path to the DFU flashing tool>"; exit 1; }

dfu: $(TARGET).bin dfu-tool-set
	@test -n "$(SERIAL)" || { echo "set SERIAL=<board serial>"; exit 1; }
	$(PYTHON) $(DFU_TOOL) write $(TARGET).bin --serial $(SERIAL)

dfu-master: $(TARGET).bin dfu-tool-set
	@test -n "$(MASTER_SERIAL)" || { echo "set MASTER_SERIAL=<MASTER board serial>"; exit 1; }
	$(PYTHON) $(DFU_TOOL) write $(TARGET).bin --serial $(MASTER_SERIAL)

dfu-slave: $(TARGET).bin dfu-tool-set
	@test -n "$(SLAVE_SERIAL)" || { echo "set SLAVE_SERIAL=<SLAVE board serial>"; exit 1; }
	$(PYTHON) $(DFU_TOOL) write $(TARGET).bin --serial $(SLAVE_SERIAL)

-include $(DEPS)
