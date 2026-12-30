#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 mgsgo
"""
XVC (Xilinx Virtual Cable 1.0) server for the JTAG interface of the USB-KM MASTER.

  Vivado --TCP 2542, XVC--> xvc_bridge.py --USB bulk--> STM32F103 --> JTAG target

  python xvc_bridge.py --list                 MASTER boards with this function
  python xvc_bridge.py --selftest             INFO, IDCODE scan, long DR shift
  python xvc_bridge.py [--serial SN]          run the server (Ctrl-C stops)
  python xvc_bridge.py --enable-only          JTAG pins on, then exit
  python xvc_bridge.py --disable              JTAG pins off (J10 free for the LCD), then exit
  python xvc_bridge.py --enter-bl --serial SN restart into the USB bootloader
  Vivado Tcl: open_hw_target -xvc_url localhost:2542

  --port N      TCP port (default 2542)      --bind ADDR   default 127.0.0.1
  --tck HZ      highest TCK (default 9 MHz; lower it for long or loose wires)
  --max-vector  bytes per vector told to the client by getinfo (default 8192)
  --vid/--pid   USB ID, hex (default 1209:0002)      -v    log every command

The server switches the JTAG pins on when it opens the adapter and off when it ends.
Windows: Python 3 only (WinUSB through xvc_winusb.py, bound by the firmware's descriptors).
Linux / macOS: pip install pyusb libusb-package.
The USB protocol is described in docs/xvc.md.
"""
import argparse
import os
import select
import socket
import struct
import sys
import time

VID, PID = 0x1209, 0x0002
EP_OUT, EP_IN = 0x03, 0x84
XVC_PORT = 2542
SLOW_QUIET_S = 0.5                       # pause between shifts that ends the chain scan (see XvcServer)
SLOW_MAX_S = 20.0                        # the slow phase never lasts longer than this
MAX_SHIFT_BYTES = 4 << 20              # refuse absurd shift: lengths

PROTO_VERSION = 1
REQ_MAGIC, REPLY_MAGIC, HDR_LEN = 0x58, 0x59, 8
CMD_INFO, CMD_SETTCK, CMD_SHIFT, CMD_ENABLE, CMD_BOOTLOADER = 1, 2, 3, 4, 5
BOOT_KEY = 0x544F4F42
STATUS = {1: "bad frame", 2: "unknown command", 3: "bad length", 4: "JTAG pins disabled", 5: "bad parameter"}


class LinkError(Exception):
    """USB or protocol failure: the link must be reopened."""


# ---------------------------------------------------------------------------
# protocol encoding (no I/O here)
# ---------------------------------------------------------------------------
def encode_request(cmd, seq, payload=b""):
    return struct.pack("<BBHHH", REQ_MAGIC, cmd, seq, len(payload), 0) + payload


def encode_shift(tms, tdi, nbits):
    """SHIFT payload. tms / tdi: exactly (nbits + 7) // 8 bytes, LSB first."""
    assert len(tms) == len(tdi) == (nbits + 7) >> 3
    return struct.pack("<I", nbits) + tms + tdi


def decode_reply(frame, cmd, seq):
    """Payload of the reply to (cmd, seq); None if it answers something else (stale)."""
    if len(frame) < HDR_LEN:
        raise LinkError(f"short reply: {frame.hex()}")
    magic, rcmd, rseq, n, status, _ = struct.unpack_from("<BBHHBB", frame)
    if magic != REPLY_MAGIC:
        return None
    if status == 1:                     # the device could not tell which request it was
        raise LinkError("device: bad frame")
    if (rcmd, rseq) != (cmd, seq):
        return None
    if status:
        raise LinkError(f"device: {STATUS.get(status, status)} (command {cmd})")
    if len(frame) != HDR_LEN + n:
        raise LinkError(f"reply of {len(frame)} bytes, expected {HDR_LEN + n}")
    return frame[HDR_LEN:]


def split_shift(tms, tdi, nbits, max_vec):
    """Cut an XVC shift into pieces of at most max_vec bytes per vector. The TAP state
    and all pin levels stay in the target and the device, so any cut is allowed."""
    for o in range(0, (nbits + 7) >> 3, max_vec):
        n = min(nbits - 8 * o, 8 * max_vec)
        e = o + ((n + 7) >> 3)
        yield tms[o:e], tdi[o:e], n


# ---------------------------------------------------------------------------
# USB
# ---------------------------------------------------------------------------
def _usb():
    try:
        import usb.core
        import usb.util
        import libusb_package
    except ImportError as e:
        sys.exit(f"{e}: pip install pyusb libusb-package")
    return usb, libusb_package.get_libusb1_backend()


def find_devices(vid=VID, pid=PID, serial=None):
    """[(device, serial, product)]; strings are None if the device cannot be opened."""
    usb, be = _usb()
    res = []
    for d in usb.core.find(find_all=True, idVendor=vid, idProduct=pid, backend=be):
        try:
            sn, prod = usb.util.get_string(d, d.iSerialNumber), usb.util.get_string(d, d.iProduct)
        except (usb.core.USBError, ValueError, NotImplementedError):
            sn = prod = None
        if serial is None or (sn or "").upper() == serial.upper():
            res.append((d, sn, prod))
    return res


def release(dev):
    """Free a device returned by open_device."""
    if hasattr(dev, "winusb_close"):
        dev.winusb_close()
    else:
        import usb.util
        usb.util.dispose_resources(dev)


def _open_winusb(vid, pid, serial):
    """Windows: only the XVC interface is opened, so the KM PC program can run too."""
    import xvc_winusb
    found = [(p, s) for p, s in xvc_winusb.find(vid, pid) if serial is None or s.upper() == serial.upper()]
    if not found:
        raise LinkError(f"no device {vid:04X}:{pid:04X}" + (f" with serial {serial}" if serial else "") +
                        " (try --list)")
    if len(found) > 1:
        raise LinkError("several devices found, use --serial: " + ", ".join(s for _, s in found))
    path, sn = found[0]
    try:
        return xvc_winusb.WinUsbDevice(path), sn
    except OSError as e:
        raise LinkError(f"cannot open {sn}: {e} (in use by another program?)")


def open_device(vid=VID, pid=PID, serial=None):
    """(device, serial). The XVC interface is found by its endpoints, so this also
    works when it is one function of a composite device."""
    if os.name == "nt":
        return _open_winusb(vid, pid, serial)
    usb, _ = _usb()
    devs = find_devices(vid, pid, serial)
    if not devs:
        raise LinkError(f"no device {vid:04X}:{pid:04X}" + (f" with serial {serial}" if serial else "") +
                        " (try --list)")
    if len(devs) > 1:
        raise LinkError("several devices found, use --serial: " + ", ".join(str(s) for _, s, _ in devs))
    dev, sn, _ = devs[0]
    try:
        try:
            cfg = dev.get_active_configuration()
        except usb.core.USBError:
            dev.set_configuration()
            cfg = dev.get_active_configuration()
        itf = [i.bInterfaceNumber for i in cfg
               if i.bInterfaceClass == 0xFF and {e.bEndpointAddress for e in i} == {EP_OUT, EP_IN}]
        if not itf:
            raise LinkError(f"{sn}: no XVC interface in this device")
        usb.util.claim_interface(dev, itf[0])
    except (usb.core.USBError, NotImplementedError) as e:
        raise LinkError(f"cannot open {sn}: {e} (in use by another program, or WinUSB not bound)")
    return dev, sn


class XvcLink:
    """The adapter over a pyusb device (or anything with write/read/clear_halt)."""

    def __init__(self, dev, max_hz=9e6):
        self.dev = dev
        self.min_ns = int(1e9 / max_hz)
        self.seq = 0
        self.period_ns = 1000
        self.disable_on_close = True
        try:
            dev.clear_halt(EP_OUT)      # resets data toggles and the device's frame parser
            dev.clear_halt(EP_IN)
        except OSError as e:            # usb.core.USBError is an OSError
            raise LinkError(f"clear halt: {e}")
        i = self.info()
        if i["proto"] != PROTO_VERSION:
            raise LinkError(f"protocol version {i['proto']}, this program knows {PROTO_VERSION}")
        self.max_vec = i["max_vec"]
        self.period_ns = i["tck_ns"]

    def close(self):
        if self.disable_on_close:
            try:
                self.enable(0)
            except LinkError:
                pass
        try:
            release(self.dev)
        except Exception:               # already gone, or a test double
            pass

    def request(self, cmd, payload=b"", nreply=0, busy_s=0.0):
        """One request and its reply payload. busy_s: time the device may need for it."""
        self.seq = (self.seq + 1) & 0xFFFF
        frame = encode_request(cmd, self.seq, payload)
        timeout_s = 1.0 + 2 * busy_s
        try:
            n = self.dev.write(EP_OUT, frame, timeout=int(timeout_s * 1000))
            if n != len(frame):
                raise LinkError(f"USB write: {n} of {len(frame)} bytes")
            size = (HDR_LEN + nreply + 63) // 64 * 64
            end = time.monotonic() + timeout_s
            while True:
                r = decode_reply(bytes(self.dev.read(EP_IN, size, timeout=int(timeout_s * 1000))), cmd, self.seq)
                if r is not None:
                    break
                if time.monotonic() > end:
                    raise LinkError("no matching reply")
        except OSError as e:
            raise LinkError(f"USB: {e}")
        if len(r) != nreply:
            raise LinkError(f"reply payload of {len(r)} bytes, expected {nreply}")
        return r

    def info(self):
        r = self.request(CMD_INFO, nreply=16)
        return dict(zip(("proto", "fw", "max_vec", "core_mhz", "tck_ns", "enabled"), struct.unpack("<4HIB3x", r)))

    def enable(self, on):
        self.request(CMD_ENABLE, bytes((1 if on else 0,)), 1)

    def set_period(self, ns):
        """Returns the real TCK period in ns (never shorter than asked or than --tck)."""
        ns = min(max(ns, self.min_ns), 0xFFFFFFFF)
        self.period_ns, = struct.unpack("<I", self.request(CMD_SETTCK, struct.pack("<I", ns), 4))
        return self.period_ns

    def shift(self, tms, tdi, nbits):
        """XVC shift of any length: returns the TDO vector."""
        # bit-banged clocks can be slower than the set period: allow 2 us per bit
        per_bit = max(self.period_ns * 1e-9, 2e-6)
        return b"".join(self.request(CMD_SHIFT, encode_shift(m, d, n), len(m), n * per_bit)
                        for m, d, n in split_shift(tms, tdi, nbits, self.max_vec))

    def enter_bootloader(self):
        self.request(CMD_BOOTLOADER, struct.pack("<I", BOOT_KEY))
        self.disable_on_close = False


# ---------------------------------------------------------------------------
# XVC 1.0 server
# ---------------------------------------------------------------------------
def quick_ack(sock):
    """Windows: acknowledge every TCP segment at once (SIO_TCP_SET_ACK_FREQUENCY = 1).

    Vivado hw_server sends one XVC request as several small segments. With the default delayed ACK
    (up to 200 ms) its Nagle algorithm holds the next segment until our ACK arrives, so some requests
    stall 50..300 ms. hw_server then judges the cable as stalled and gives up: "No devices detected"
    (intermittent, depends on how the client splits its writes)."""
    if sys.platform != "win32":
        return False
    try:
        import ctypes
        ws2 = ctypes.WinDLL("ws2_32")
        val, ret = ctypes.c_ulong(1), ctypes.c_ulong(0)
        r = ws2.WSAIoctl(ctypes.c_void_p(sock.fileno()), 0x98000017, ctypes.byref(val), 4,
                         None, 0, ctypes.byref(ret), None, None)
        return r == 0
    except Exception:
        return False


class ClientGone(Exception):
    pass


class XvcServer:
    """One client at a time (the TAP state belongs to it). opener() -> XvcLink, pins enabled."""

    def __init__(self, opener, port=XVC_PORT, bind="127.0.0.1", max_vector=8192, log=lambda m: print(m, flush=True), verbose=False,
                 min_latency_ms=20.0, slow_phase_s=5.0):
        self.min_latency = min_latency_ms / 1e3
        self.slow_phase = slow_phase_s
        self.t_connect = self.t_last_shift = 0.0
        self.in_slow = True
        self.opener, self.max_vector, self.log, self.verbose = opener, max_vector, log, verbose
        self.link = None
        self.running = True
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        if hasattr(socket, "SO_EXCLUSIVEADDRUSE"):  # Windows: REUSEADDR would allow two servers
            self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
        else:
            self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.sock.bind((bind, port))
        self.sock.listen(4)
        self.port = self.sock.getsockname()[1]

    def _readable(self, s):
        """Wait in short steps so Ctrl-C works on Windows."""
        while self.running:
            if select.select([s], [], [], 0.5)[0]:
                return True
        return False

    def _fill(self, conn, buf, n):
        while len(buf) < n:
            if not self._readable(conn):
                raise ClientGone
            d = conn.recv(262144)
            if not d:
                raise ClientGone
            buf += d

    def _take(self, conn, buf, n):
        self._fill(conn, buf, n)
        d = bytes(buf[:n])
        del buf[:n]
        return d

    def _command(self, conn, buf):
        while b":" not in buf[:8]:
            if len(buf) >= 8:
                raise ClientGone(f"unknown command {bytes(buf[:8])!r}")
            self._fill(conn, buf, len(buf) + 1)
        name = self._take(conn, buf, buf.index(b":") + 1)
        if name == b"getinfo:":
            conn.sendall(b"xvcServer_v1.0:%d\n" % self.max_vector)
            msg = f"max vector {self.max_vector}"
        elif name == b"settck:":
            want, = struct.unpack("<I", self._take(conn, buf, 4))
            real = self.link.set_period(want)
            conn.sendall(struct.pack("<I", real))
            msg = f"{want} ns -> {real} ns ({1e3 / real:.3f} MHz)"
            if not self.verbose:
                self.log("settck: " + msg)
        elif name == b"shift:":
            nbits, = struct.unpack("<I", self._take(conn, buf, 4))
            n = (nbits + 7) >> 3
            if n > MAX_SHIFT_BYTES:
                raise ClientGone(f"shift of {nbits} bits refused")
            tms = self._take(conn, buf, n)
            tdi = self._take(conn, buf, n)
            t_start = time.perf_counter()
            tdo = self.link.shift(tms, tdi, nbits)
            t_usb = (time.perf_counter() - t_start) * 1e3
            # Slow only while hw_server scans the chain: at least slow_phase seconds, then until the
            # scan burst is over (a pause of SLOW_QUIET_S between two shifts), never longer than
            # SLOW_MAX_S. A fixed 5 s cut it in the middle of the scan now and then, and the first
            # connection failed with "No devices detected".
            age = t_start - self.t_connect
            if self.in_slow and age >= self.slow_phase and (
                    t_start - self.t_last_shift > SLOW_QUIET_S or age >= SLOW_MAX_S):
                self.in_slow = False
            self.t_last_shift = t_start
            in_slow = self.in_slow
            wait =(self.min_latency if in_slow else 0.0) - (time.perf_counter() - t_start)
            if wait > 0:                      # hw_server needs a few ms before it can take a reply (see tools/xvc/README.md)
                time.sleep(wait)
            conn.sendall(tdo)
            msg = f"{nbits} bits  usb={t_usb:.2f}ms t={t_start:.3f}"
            if os.environ.get("XVC_DUMP"):    # debug: tms/tdi/tdo hex (first 48 bytes)
                msg += f"  tms={tms.hex()} tdi={tdi.hex()} tdo={tdo.hex()}"
        else:
            raise ClientGone(f"unknown command {name!r}")
        if self.verbose:
            self.log(name.decode() + " " + msg + (f" t={time.perf_counter():.3f}" if not msg.endswith("]") and "usb=" not in msg else ""))

    def serve(self):
        self.log(f"XVC server on {self.sock.getsockname()[0]}:{self.port}")
        try:
            while self.running:
                if not self._readable(self.sock):
                    break
                conn, addr = self.sock.accept()
                with conn:
                    conn.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                    quick_ack(conn)
                    self.t_connect = self.t_last_shift = time.perf_counter()
                    self.in_slow = True
                    self.log(f"client {addr[0]}:{addr[1]} connected t={time.perf_counter():.3f}")
                    buf = bytearray()
                    try:
                        if self.link is None:
                            self.link = self.opener()
                        while True:
                            self._command(conn, buf)
                    except LinkError as e:          # e.g. unplugged: reopened for the next client
                        self.log(f"adapter error: {e}")
                        if self.link:
                            self.link.close()
                            self.link = None
                    except (ClientGone, ConnectionError) as e:
                        self.log("client disconnected" + (f": {e}" if str(e) else ""))
        finally:
            self.sock.close()
            if self.link:
                self.link.close()
                self.link = None


# ---------------------------------------------------------------------------
# command line actions
# ---------------------------------------------------------------------------
def _bits(s):
    """'0110' (first clock first) -> bytes, LSB first."""
    return int(s[::-1], 2).to_bytes((len(s) + 7) // 8, "little")


def scan_idcodes(link, max_dev=8):
    """TAP reset, one DR scan through link.shift, back to Run-Test/Idle."""
    link.shift(_bits("111110100"), bytes(2), 9)    # TLR, RTI, Select, Capture, Shift-DR
    n = 32 * (max_dev + 1)
    tdo = link.shift(_bits("0" * (n - 1) + "1"), b"\xff" * (n // 8), n)
    link.shift(_bits("10"), bytes(1), 2)                # Update-DR, RTI
    v, ids, left = int.from_bytes(tdo, "little"), [], n
    if v == 0:
        return None
    while left >= 32:
        if not v & 1:                                   # no IDCODE register: 1-bit BYPASS
            ids.append(None)
            v >>= 1
            left -= 1
            continue
        code = v & 0xFFFFFFFF
        if code == 0xFFFFFFFF:                          # our own TDI ones: end of chain
            return ids
        ids.append(code)
        v >>= 32
        left -= 32
    return None


def dr_shift_test(link, ndev, nbits):
    """Shift random data through the IDCODE registers (32 bits per device): it must come
    out unchanged 32 * ndev clocks later. Returns (ok, Mbit/s)."""
    link.shift(_bits("111110100"), bytes(2), 9)         # TLR .. Shift-DR
    data = os.urandom(nbits // 8)
    t0 = time.perf_counter()
    tdo = link.shift(bytes(nbits // 8), data, nbits)
    dt = time.perf_counter() - t0
    link.shift(_bits("110"), bytes(1), 3)               # Exit1, Update, RTI
    k = 4 * ndev
    return tdo[k:] == data[:-k], nbits / dt / 1e6


def selftest(link):
    i = link.info()
    print(f"firmware v{i['fw'] >> 8}.{i['fw'] & 0xFF:02d}, protocol {i['proto']}, core {i['core_mhz']} MHz, "
          f"max vector {i['max_vec']} bytes, TCK {1e3 / i['tck_ns']:.3f} MHz, JTAG pins {'on' if i['enabled'] else 'off'}")
    ids = scan_idcodes(link)
    if not ids:
        print("no JTAG device: TDO stuck " + ("low" if ids is None else "high") +
              ". Check TDO (PA6), TCK/TMS/TDI/GND, target power")
        return 1
    for n, c in enumerate(ids):
        print(f"device {n}: " + ("no IDCODE (BYPASS)" if c is None else
              f"IDCODE 0x{c:08X}  mfr 0x{(c >> 1) & 0x7FF:03X}  part 0x{(c >> 12) & 0xFFFF:04X}  ver {c >> 28}"))
    for _ in range(200):
        if scan_idcodes(link) != ids:
            print("IDCODE not stable: lower --tck or check the wiring")
            return 1
    print("200 more scans identical")
    if None in ids:
        print("long shift test skipped (device without IDCODE)")
    else:
        for n in (800, 16384, 16384 * 16):
            ok, rate = dr_shift_test(link, len(ids), n)
            print(f"random data through DR, {n:6d} bits: {'OK' if ok else 'MISMATCH'}  {rate:.2f} Mbit/s")
            if not ok:
                return 1
    print("selftest PASSED")
    return 0


def main():
    ap = argparse.ArgumentParser(formatter_class=argparse.RawDescriptionHelpFormatter, description=__doc__)
    act = ap.add_mutually_exclusive_group()
    for o in ("--list", "--selftest", "--enable-only", "--disable", "--enter-bl"):
        act.add_argument(o, action="store_true")
    ap.add_argument("--vid", type=lambda s: int(s, 16), default=VID)
    ap.add_argument("--pid", type=lambda s: int(s, 16), default=PID)
    ap.add_argument("--serial")
    ap.add_argument("--port", type=int, default=XVC_PORT)
    ap.add_argument("--bind", default="127.0.0.1")
    ap.add_argument("--tck", type=float, default=9e6)       # firmware limit; use --tck 1.125e6 for long or jumper wires if needed
    ap.add_argument("--max-vector", type=int, default=8192)
    ap.add_argument("--min-latency-ms", type=float, default=20.0,
                    help="least time from request to reply of a shift (default 20; 0 = as fast as possible)")
    ap.add_argument("--slow-phase-s", type=float, default=5.0,
                    help="apply --min-latency-ms at least this long after a client connects, and until "
                         "the chain scan pauses 0.5 s, 20 s at most (0 = always)")
    ap.add_argument("-v", "--verbose", action="store_true")
    a = ap.parse_args()
    if not 1 <= a.tck <= 1e9 or a.max_vector < 4:
        ap.error("--tck / --max-vector out of range")
    if a.enter_bl and not a.serial:
        ap.error("--enter-bl needs --serial (see --list)")

    if a.list and os.name == "nt":
        import xvc_winusb
        found = xvc_winusb.find(a.vid, a.pid)
        for _, sn in found:
            print(f"{a.vid:04X}:{a.pid:04X}  SN={sn}")
        if not found:
            print(f"no device {a.vid:04X}:{a.pid:04X}")
        return 0

    if a.list:
        devs = find_devices(a.vid, a.pid)
        for d, sn, prod in devs:
            print(f"{d.idVendor:04X}:{d.idProduct:04X}  bus {d.bus} addr {d.address}  SN={sn}  {prod}")
        if not devs:
            print(f"no device {a.vid:04X}:{a.pid:04X}")
        return 0

    def opener(enable=True):
        dev, sn = open_device(a.vid, a.pid, a.serial)
        try:
            link = XvcLink(dev, a.tck)
            if enable:
                link.enable(1)
                link.set_period(0)
                print(f"adapter {sn}: JTAG pins on, TCK {1e3 / link.period_ns:.3f} MHz")
        except LinkError:
            release(dev)
            raise
        return link

    try:
        if a.selftest or a.enable_only or a.disable or a.enter_bl:
            link = opener(enable=a.selftest or a.enable_only)
            try:
                if a.selftest:
                    return selftest(link)
                if a.enable_only:
                    link.disable_on_close = False
                elif a.enter_bl:
                    link.enter_bootloader()
                    print("bootloader requested")
                else:
                    link.enable(0)
                    print("JTAG pins off")
                return 0
            finally:
                link.close()
        srv = XvcServer(opener, a.port, a.bind, a.max_vector, verbose=a.verbose, min_latency_ms=a.min_latency_ms,
                        slow_phase_s=(a.slow_phase_s if a.slow_phase_s > 0 else 1e9))
        srv.link = opener()                             # fail now rather than at the first client
        srv.serve()
    except LinkError as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print("stopped")
    return 0


if __name__ == "__main__":
    sys.exit(main())
