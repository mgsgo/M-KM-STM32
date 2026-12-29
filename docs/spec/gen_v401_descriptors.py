#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 mgsgo
"""
Golden-byte generator for the MASTER USB descriptors of firmware 4.01 (docs/spec/12).

Firmware 4.01 makes the MASTER a composite device: interface 0 is the keyboard/mouse host link
of 4.00, interface 1 is the XVC JTAG function. The bytes are built here from the USB 2.0 and
Microsoft OS 2.0 field layouts and the values in spec 12, with the helpers of gen_vectors.py,
and never from the firmware source.

Run:  python -I gen_v401_descriptors.py            (prints the Markdown tables of spec 12)
      python -I gen_v401_descriptors.py --check    (assertions only, exit code 0 = OK)
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))   # -I does not add the script folder
import gen_vectors as g  # noqa: E402

BCD_DEVICE_401 = 0x0110          # raised so that Windows reads the new MS OS 2.0 set again
GUID_XVC = "{BD5F2C11-885E-4401-9CC7-0EC261709F84}"
XVC_EP_OUT, XVC_EP_IN = 0x03, 0x84


def device():
    return bytes([18, 0x01, g.lo(0x0201), g.hi(0x0201), 0x00, 0x00, 0x00, 64,
                  g.lo(g.VID), g.hi(g.VID), g.lo(g.PID_MASTER), g.hi(g.PID_MASTER),
                  g.lo(BCD_DEVICE_401), g.hi(BCD_DEVICE_401), 1, 2, 3, 1])


def config():
    body = (g.interface(0, 2, 0xFF, 0x00, 0x00, 0) +
            g.endpoint(0x01, 0x02, 64, 0) + g.endpoint(0x82, 0x02, 64, 0) +
            g.interface(1, 2, 0xFF, 0x00, 0x00, 0) +
            g.endpoint(XVC_EP_OUT, 0x02, 64, 0) + g.endpoint(XVC_EP_IN, 0x02, 64, 0))
    return g.config_header(9 + len(body), 2) + body


def features(guid):
    """Compatible ID WINUSB + registry property DeviceInterfaceGUIDs: the 152 bytes after the set header."""
    return g.msos20_set(guid)[10:]


def function_subset(interface_number, feats):
    return struct.pack("<HHBBH", 8, 0x0002, interface_number, 0, 8 + len(feats)) + feats


def msos20_set():
    functions = function_subset(0, features(g.GUID_MASTER)) + function_subset(1, features(GUID_XVC))
    cfg = struct.pack("<HHBBH", 8, 0x0001, 0, 0, 8 + len(functions)) + functions
    return struct.pack("<HHIH", 10, 0x0000, g.WIN81, 10 + len(cfg)) + cfg


def bos():
    cap = (bytes([28, 0x10, 0x05, 0x00]) + g.MSOS20_PLATFORM_UUID +
           struct.pack("<IHBB", g.WIN81, len(msos20_set()), g.MSOS_VENDOR_CODE, 0))
    return bytes([5, 0x0F]) + struct.pack("<HB", 5 + len(cap), 1) + cap


def checks():
    assert len(device()) == 18
    assert len(config()) == 55
    assert len(msos20_set()) == 338
    assert len(bos()) == 33
    assert len(features(GUID_XVC)) == 152


def main():
    checks()
    if "--check" in sys.argv:
        print("all checks passed")
        return
    g.block("MASTER 4.01 device (bcdUSB 0x0201, bcdDevice 0x0110)", device())
    g.block("MASTER 4.01 configuration", config())
    g.block("MASTER 4.01 BOS", bos())
    g.block("MASTER 4.01 MS OS 2.0 set", msos20_set())


if __name__ == "__main__":
    main()
