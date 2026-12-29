# 04 - Wire protocol

One framing is used on three links:
- **PC A <-> MASTER**: USB bulk. Host to MASTER on EP 0x01 OUT, MASTER to host on EP 0x82 IN,
  64-byte packets.
- **MASTER <-> SLAVE n**: UART at 1 000 000 bit/s, 8 data bits, no parity, 1 stop bit, no flow
  control. MASTER uses USART1/2/3 for SLAVE 1/2/3, and every SLAVE uses its USART1.

The byte stream is self-synchronising. A USB packet may carry several frames, and a frame may
span packets. Receivers must parse byte by byte and must not depend on packet boundaries
(but see 10 for what the existing tools assume about MASTER IN packets).

## 1. Frame format

```
+-------+------+-----+-------------------+------+
| START | TYPE | LEN | PAYLOAD (LEN bytes) | CRC  |
| 0xA5  | 1 B  | 1 B | 0..16 bytes         | 1 B  |
+-------+------+-----+-------------------+------+
```

- START is always 0xA5.
- LEN is 0..16. Frames are 4..20 bytes long.
- CRC is CRC-8 with polynomial 0x07 (x^8 + x^2 + x + 1), initial value 0x00, MSB first, no
  reflection and no final XOR. It covers TYPE, LEN and PAYLOAD; START is not included.
  Check value: CRC of ASCII "123456789" is 0xF4. The 256-entry table is in 11.
- A sender never emits LEN > 16. When asked to send more, it truncates to 16.
- Multi-byte fields are little-endian.

## 2. Receiver (parser) rules

A receiver keeps a small state machine with these states: IDLE, TYPE, LEN, DATA and CRC.

| State | Byte b | Action |
|---|---|---|
| IDLE | b == 0xA5 | go to TYPE |
| IDLE | other | stay |
| TYPE | any (including 0xA5) | TYPE := b, crc := crc8(0, b), go to LEN |
| LEN | b > 16 and b == 0xA5 | go to TYPE (the 0xA5 counts as a new START) |
| LEN | b > 16, other | go to IDLE |
| LEN | b <= 16 | LEN := b, crc := crc8(crc, b), go to DATA if b > 0 else CRC |
| DATA | any | store, crc := crc8(crc, b); when LEN bytes are stored, go to CRC |
| CRC | any | go to IDLE; if b == crc, deliver the frame (TYPE, LEN, PAYLOAD) |

Consequences, which implementations must match so the test vectors pass (11 section 4):
- A frame with a bad CRC is dropped silently. Its CRC byte is consumed and is **not**
  re-examined as a possible START.
- The byte after a START is always taken as TYPE, even if it is 0xA5.
- There is no inter-byte timeout.
- Payload bytes beyond what a type needs are ignored. A payload shorter than a type's minimum
  makes the receiver ignore the frame's content. Whether the frame still counts as link
  activity depends on the receiver:
  - a SLAVE counts every valid frame with type < 0x80 (06 section 3);
  - the MASTER's UART receivers count only a SLAVE_REPORT with LEN >= 4 (05 section 8);
  - the MASTER counts every valid frame from the host as host activity (05 section 7).

## 3. Message types

Neutral names are used throughout this spec. Direction: H = PC A host program, M = MASTER,
S = SLAVE.

| Value | Name | Direction | LEN | Payload |
|---|---|---|---|---|
| 0x01 | KBD_REPORT | H -> M -> target S | 8 | HID boot keyboard report: modifiers, reserved (0), key[6] |
| 0x02 | MOUSE_REPORT | H -> M -> target S | 7 | buttons (bit0 L, bit1 R, bit2 M, bit3 X1/back, bit4 X2/forward), dx int16, dy int16, wheel int8, pan int8 |
| 0x03 | ALL_UP | H -> M -> every S; M -> S | 0 | release every key, button and consumer usage |
| 0x04 | LINK_BEAT | M -> every S | 1 | bit0: 1 = this SLAVE is the current target |
| 0x05 | CONSUMER_REPORT | H -> M -> target S | 2 | consumer usage uint16 (0 = released) |
| 0x10 | STATUS_POLL | H -> M | 0 | asks for a status record; also the host keep-alive |
| 0x11 | MASTER_TO_BOOT | H -> M | 0 | MASTER enters its bootloader |
| 0x12 | SLAVE_TO_BOOT_FWD | H -> M | 0 or 1 | SLAVE number 1..3; empty payload means SLAVE 1 |
| 0x13 | TARGET_SET | H -> M | 1 | requested target: 0 = PC A, 1..3 = SLAVE n |
| 0x20 | SLAVE_TO_BOOT | M -> S | 0 | SLAVE enters its bootloader |
| 0x81 | SLAVE_REPORT | S -> M | 4 | slave flags, PC keyboard LEDs, version word (LE) |
| 0x82 | MASTER_REPORT | M -> H | 16 | status record (section 6) |
| 0x83 | BACK_TO_PC_A | S -> M | 0 | the SLAVE PC asks for the target to become PC A |

Rules on type ranges:
- Types < 0x80 travel from the MASTER side to a SLAVE, or from the host to the MASTER.
- Types >= 0x80 travel from a SLAVE to the MASTER, or from the MASTER to the host.
- A SLAVE ignores every frame with type >= 0x80 completely; such frames do not even count as
  link activity. As a result, two SLAVEs wired to each other by mistake never consider their
  link up.
- Unknown types < 0x80 are ignored by a SLAVE but still count as link activity.
- The MASTER ignores unknown types from the host, but any valid frame from the host counts as
  host activity.

### 3.1 Report payload details

- KBD_REPORT: byte 0 holds the modifier bits:

| Bit | Modifier |
|---|---|
| 0 | LCtrl |
| 1 | LShift |
| 2 | LAlt |
| 3 | LGUI |
| 4 | RCtrl |
| 5 | RShift |
| 6 | RAlt |
| 7 | RGUI |

  Byte 1 is reserved (0). Bytes 2..7 are HID keyboard usages 0x00..0xFF; unused slots are 0.
  The host never puts more than 6 keys in a report.
- MOUSE_REPORT: dx/dy range -32767..32767, wheel/pan range -127..127. Senders clamp to these
  ranges and carry any remainder into the next frame (08 section 6).
  - Positive dx: right. Positive dy: down.
  - Positive wheel: away from the user (scroll up). Positive pan: right.
- CONSUMER_REPORT: a HID Consumer page usage in 0..0x3FF. 0 means "no usage pressed". Only one
  usage can be active at a time.

## 4. Flag bits

### 4.1 Master flags (status record byte 0)

| Bit | Name | Meaning |
|---|---|---|
| 0x01 | M_BY_BUTTON | the last successful target change came from a MASTER button |
| 0x02 | - | unused, always 0 |
| 0x04 | M_HOST_ALIVE | a valid frame from the host arrived within the last 500 ms |
| 0x08 | M_REJECTED | the last target request (button or TARGET_SET) asked for a SLAVE that was not ready; cleared by the next successful target change |
| 0x10 | M_BY_SLAVE_PC | the last successful target change came from a SLAVE PC (BACK_TO_PC_A) |
| 0x20..0x80 | - | unused, 0 |

At most one of M_BY_BUTTON and M_BY_SLAVE_PC is set. Both are rewritten on every *successful*
target change, including a change to the same target. A rejected request changes neither.

### 4.2 Slave flags (SLAVE_REPORT byte 0, and the low bits of the per-SLAVE state)

| Bit | Name | Meaning |
|---|---|---|
| 0x01 | S_ENUMERATED | the SLAVE's PC has configured its USB device (configuration value != 0) |
| 0x02 | S_SUSPENDED | the SLAVE's USB bus is suspended (PC asleep); cleared again by wake-up or the next SOF |
| 0x04 | S_MASTER_SEEN | the SLAVE currently considers its link to the MASTER up |

### 4.3 Per-SLAVE state byte in the status record

state = (slave flags | **0x80**) when the MASTER currently hears that SLAVE (name: S_HEARD).
Otherwise state = 0x00.

A SLAVE is **ready** when the state has both 0x80 and 0x01 set (mask 0x81).

## 5. Version word

The version word is a 16-bit little-endian field: high byte = major, low byte = minor.
Display it as `major.minor`, with the minor written as two decimal digits of the low byte.
Examples: 0x0301 -> "3.01", 0x0101 -> "1.01".

## 6. Status record (MASTER_REPORT payload, 16 bytes)

| Offset | Size | Field |
|---|---|---|
| 0 | 1 | master flags (4.1) |
| 1 | 1 | current target: 0 = PC A, 1..3 |
| 2 | 2 | MASTER version word |
| 4 | 1 | SLAVE1 state (4.3) |
| 5 | 1 | SLAVE1 PC keyboard LEDs (last value received, kept while the link is down) |
| 6 | 2 | SLAVE1 version word (last value received, kept while the link is down; 0 if never heard) |
| 8..11 | 4 | SLAVE2: state, LEDs, version word |
| 12..15 | 4 | SLAVE3: state, LEDs, version word |

The LED byte holds the HID keyboard LED output report of that PC:

| Bit | LED |
|---|---|
| 0 | NumLock |
| 1 | CapsLock |
| 2 | ScrollLock |
| 3 | Compose |
| 4 | Kana |

Samples are in 11 section 3.

## 7. SLAVE_REPORT (4 bytes)

| Offset | Field |
|---|---|
| 0 | slave flags (4.2) |
| 1 | PC keyboard LED byte (last SET_REPORT output from the SLAVE's PC, 0 before the first one) |
| 2..3 | SLAVE version word |

## 8. Timing constants shared by both ends

| Constant | Value |
|---|---|
| UART bit rate | 1 000 000 bit/s (exact at 72 MHz and 48 MHz system clock) |
| LINK_BEAT period (M -> each S) | 100 ms |
| SLAVE_REPORT period while linked | 100 ms |
| SLAVE_REPORT probe period while not linked | 500 ms |
| link timeout (both directions) | 500 ms |
| host keep-alive (STATUS_POLL) period | 100 ms |
| host-silence timeout in the MASTER | 500 ms |
| MASTER_REPORT period | 100 ms, plus immediately on every change and on STATUS_POLL |
| host "no MASTER_REPORT" timeout | 2000 ms |

## Open points

1. The CRC-8 cannot tell a truncated frame from a valid one by itself. LEN <= 16 and the type
   payload-length checks are the only additional protection.
2. Bit 0x02 of the master flags is unused. Keep it 0 for compatibility.
3. MOUSE_REPORT carries dx/dy as int16, but the value -32768 is never produced, because
   senders clamp to +-32767.
