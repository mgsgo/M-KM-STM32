# SPDX-License-Identifier: MIT
# Copyright (c) 2026 mgsgo
"""Windows USB access for xvc_bridge.py: open only the XVC interface, through WinUSB.

libusb opens every WinUSB interface of a composite device at once, so on the KM MASTER
(interface 0 = KM PC program, interface 1 = XVC) the bridge and the KM program locked
each other out. Here the device is found by the XVC interface GUID of the firmware.
"""
import ctypes
from ctypes import wintypes as w

XVC_GUID = (0xBD5F2C11, 0x885E, 0x4401, (0x9C, 0xC7, 0x0E, 0xC2, 0x61, 0x70, 0x9F, 0x84))


class GUID(ctypes.Structure):
    _fields_ = [("d1", w.DWORD), ("d2", w.WORD), ("d3", w.WORD), ("d4", ctypes.c_ubyte * 8)]


class IFACE(ctypes.Structure):
    _fields_ = [("cbSize", w.DWORD), ("guid", GUID), ("flags", w.DWORD), ("reserved", ctypes.c_size_t)]


class DEVINFO(ctypes.Structure):
    _fields_ = [("cbSize", w.DWORD), ("guid", GUID), ("devinst", w.DWORD), ("reserved", ctypes.c_size_t)]


def _fn(dll, name, restype, *argtypes):
    f = getattr(dll, name)
    f.restype, f.argtypes = restype, argtypes
    return f


_setup = ctypes.WinDLL("setupapi", use_last_error=True)
_cfg = ctypes.WinDLL("cfgmgr32", use_last_error=True)
_k32 = ctypes.WinDLL("kernel32", use_last_error=True)
_usb = ctypes.WinDLL("winusb", use_last_error=True)
_V = ctypes.c_void_p

GetClassDevs = _fn(_setup, "SetupDiGetClassDevsW", _V, ctypes.POINTER(GUID), w.LPCWSTR, _V, w.DWORD)
EnumIfaces = _fn(_setup, "SetupDiEnumDeviceInterfaces", w.BOOL, _V, _V, ctypes.POINTER(GUID), w.DWORD,
                 ctypes.POINTER(IFACE))
IfaceDetail = _fn(_setup, "SetupDiGetDeviceInterfaceDetailW", w.BOOL, _V, ctypes.POINTER(IFACE), _V, w.DWORD,
                  ctypes.POINTER(w.DWORD), ctypes.POINTER(DEVINFO))
DestroyList = _fn(_setup, "SetupDiDestroyDeviceInfoList", w.BOOL, _V)
GetParent = _fn(_cfg, "CM_Get_Parent", w.DWORD, ctypes.POINTER(w.DWORD), w.DWORD, w.ULONG)
GetDeviceId = _fn(_cfg, "CM_Get_Device_IDW", w.DWORD, w.DWORD, w.LPWSTR, w.ULONG, w.ULONG)
CreateFile = _fn(_k32, "CreateFileW", _V, w.LPCWSTR, w.DWORD, w.DWORD, _V, w.DWORD, w.DWORD, _V)
CloseHandle = _fn(_k32, "CloseHandle", w.BOOL, _V)
Initialize = _fn(_usb, "WinUsb_Initialize", w.BOOL, _V, ctypes.POINTER(_V))
Free = _fn(_usb, "WinUsb_Free", w.BOOL, _V)
ReadPipe = _fn(_usb, "WinUsb_ReadPipe", w.BOOL, _V, ctypes.c_ubyte, _V, w.ULONG, ctypes.POINTER(w.ULONG), _V)
WritePipe = _fn(_usb, "WinUsb_WritePipe", w.BOOL, _V, ctypes.c_ubyte, _V, w.ULONG, ctypes.POINTER(w.ULONG), _V)
ResetPipe = _fn(_usb, "WinUsb_ResetPipe", w.BOOL, _V, ctypes.c_ubyte)
SetPolicy = _fn(_usb, "WinUsb_SetPipePolicy", w.BOOL, _V, ctypes.c_ubyte, w.ULONG, w.ULONG, _V)


def _device_id(devinst):
    buf = ctypes.create_unicode_buffer(400)
    return buf.value if GetDeviceId(devinst, buf, len(buf), 0) == 0 else ""


def find(vid, pid):
    """[(interface path, serial)] of the present XVC interfaces with this VID/PID."""
    guid = GUID(XVC_GUID[0], XVC_GUID[1], XVC_GUID[2], (ctypes.c_ubyte * 8)(*XVC_GUID[3]))
    hs = GetClassDevs(ctypes.byref(guid), None, None, 0x12)     # PRESENT | DEVICEINTERFACE
    if hs in (None, ctypes.c_void_p(-1).value):
        return []
    want = f"VID_{vid:04X}&PID_{pid:04X}"
    res, index = [], 0
    try:
        while True:
            itf = IFACE(cbSize=ctypes.sizeof(IFACE))
            if not EnumIfaces(hs, None, ctypes.byref(guid), index, ctypes.byref(itf)):
                break
            index += 1
            need = w.DWORD()
            info = DEVINFO(cbSize=ctypes.sizeof(DEVINFO))
            IfaceDetail(hs, ctypes.byref(itf), None, 0, ctypes.byref(need), None)
            buf = ctypes.create_string_buffer(need.value)
            ctypes.cast(buf, ctypes.POINTER(w.DWORD))[0] = 8 if ctypes.sizeof(_V) == 8 else 6
            if not IfaceDetail(hs, ctypes.byref(itf), buf, need, None, ctypes.byref(info)):
                continue
            path = ctypes.wstring_at(ctypes.addressof(buf) + 4)
            ident = _device_id(info.devinst)
            if want not in ident.upper():
                continue
            if "&MI_" in ident.upper():                         # a function of a composite device:
                parent = w.DWORD()                              # the serial is on the parent
                if GetParent(ctypes.byref(parent), info.devinst, 0) == 0:
                    ident = _device_id(parent.value)
            res.append((path, ident.rsplit("\\", 1)[-1]))
    finally:
        DestroyList(hs)
    return res


class WinUsbDevice:
    """The part of the pyusb device interface that XvcLink uses."""

    def __init__(self, path):
        h = CreateFile(path, 0xC0000000, 3, None, 3, 0x40000080, None)   # RW, share, existing, overlapped
        if h in (None, ctypes.c_void_p(-1).value):
            raise ctypes.WinError(ctypes.get_last_error())
        self.file, self.usb, self.timeouts = h, _V(), {}
        if not Initialize(h, ctypes.byref(self.usb)):
            err = ctypes.get_last_error()
            CloseHandle(h)
            raise ctypes.WinError(err)

    def _timeout(self, ep, ms):
        if self.timeouts.get(ep) != ms:
            v = w.ULONG(ms)
            if not SetPolicy(self.usb, ep, 3, ctypes.sizeof(v), ctypes.byref(v)):   # PIPE_TRANSFER_TIMEOUT
                raise ctypes.WinError(ctypes.get_last_error())
            self.timeouts[ep] = ms

    def write(self, ep, data, timeout=1000):
        self._timeout(ep, timeout)
        buf, n = ctypes.create_string_buffer(bytes(data), len(data)), w.ULONG()
        if not WritePipe(self.usb, ep, buf, len(data), ctypes.byref(n), None):
            raise ctypes.WinError(ctypes.get_last_error())
        return n.value

    def read(self, ep, size, timeout=1000):
        self._timeout(ep, timeout)
        buf, n = ctypes.create_string_buffer(size), w.ULONG()
        if not ReadPipe(self.usb, ep, buf, size, ctypes.byref(n), None):
            raise ctypes.WinError(ctypes.get_last_error())
        return buf.raw[:n.value]

    def clear_halt(self, ep):
        if not ResetPipe(self.usb, ep):
            raise ctypes.WinError(ctypes.get_last_error())

    def winusb_close(self):
        if self.file is not None:
            Free(self.usb)
            CloseHandle(self.file)
            self.file = None
