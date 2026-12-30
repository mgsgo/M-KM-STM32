#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 mgsgo
"""
Golden-byte generator for the MASTER USB descriptors of firmware 4.02 (docs/spec/13).

Firmware 4.02 gives the two interfaces of the MASTER their own names (iInterface strings 4 and 5)
so that Windows lists them as different devices, and raises bcdDevice to 0x0120 so that Windows
creates fresh device entries with the new names. The BOS descriptor and the MS OS 2.0 set are those of
4.01 (spec 12). The bytes are built here from the USB 2.0 field layouts, with the helpers of
gen_vectors.py, and never from the firmware source.

Run:  python -I gen_v402_descriptors.py            (prints the Markdown tables of spec 13)
      python -I gen_v402_descriptors.py --check    (assertions only, exit code 0 = OK)
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))   # -I does not add the script folder
import gen_vectors as g  # noqa: E402

BCD_DEVICE_402 = 0x0120
STR_IF_KM, STR_IF_XVC = 4, 5
NAME_KM = "USB-KM Master (KM link)"
NAME_XVC = "USB-KM Master (XVC JTAG)"
XVC_EP_OUT, XVC_EP_IN = 0x03, 0x84


def device():
    return bytes([18, 0x01, g.lo(0x0201), g.hi(0x0201), 0x00, 0x00, 0x00, 64,
                  g.lo(g.VID), g.hi(g.VID), g.lo(g.PID_MASTER), g.hi(g.PID_MASTER),
                  g.lo(BCD_DEVICE_402), g.hi(BCD_DEVICE_402), 1, 2, 3, 1])


def config():
    body = (g.interface(0, 2, 0xFF, 0x00, 0x00, STR_IF_KM) +
            g.endpoint(0x01, 0x02, 64, 0) + g.endpoint(0x82, 0x02, 64, 0) +
            g.interface(1, 2, 0xFF, 0x00, 0x00, STR_IF_XVC) +
            g.endpoint(XVC_EP_OUT, 0x02, 64, 0) + g.endpoint(XVC_EP_IN, 0x02, 64, 0))
    return g.config_header(9 + len(body), 2) + body


def checks():
    assert len(device()) == 18
    assert len(config()) == 55
    assert g.string_descriptor(NAME_KM)[0] == 48
    assert g.string_descriptor(NAME_XVC)[0] == 50


def string_row(index, text):
    d = g.string_descriptor(text)
    return "| %d `%s` (%d bytes) | `%s` |" % (index, text, len(d), " ".join("%02X" % b for b in d))


def main():
    checks()
    if "--check" in sys.argv:
        print("all checks passed")
        return
    g.block("MASTER 4.02 device (bcdUSB 0x0201, bcdDevice 0x0120)", device())
    g.block("MASTER 4.02 configuration", config())
    print("| String | Descriptor |")
    print("|---|---|")
    print(string_row(STR_IF_KM, NAME_KM))
    print(string_row(STR_IF_XVC, NAME_XVC))


if __name__ == "__main__":
    main()
