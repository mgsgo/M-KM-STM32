# 06 - Application firmware: SLAVE role

The common start-up, UART driver and USB engine are described in 05 sections 1-3. The SLAVE
uses only UART ch1 (USART1: PA9 TX, PA10 RX).

```
MASTER --(UART: KBD/MOUSE/CONSUMER/ALL_UP/LINK_BEAT/SLAVE_TO_BOOT)--> SLAVE --(USB HID)--> its PC
MASTER <--(SLAVE_REPORT every 100 ms / probe every 500 ms, BACK_TO_PC_A)-- SLAVE
```

## 1. Start-up

1. UART ch1 at 1 Mbit/s, with the **TX pin gated off** (05 section 2).
2. Compute the serial and start the HID composite device (section 7).
3. Main loop, every iteration:
   - poll USB;
   - drain the UART RX ring through the parser and handle frames (section 3);
   - **drain the queues to USB** (section 2.4);
   - if the millisecond counter advanced, run the 1 ms tasks (section 4).

## 2. Report queues

The queues make sure that no press or release is lost while an interrupt endpoint is busy.

| Queue | Depth | Entry |
|---|---|---|
| keyboard | 16 | 8-byte boot keyboard report |
| mouse | 16 | buttons (8 bit), dx, dy, wheel, pan (32-bit signed accumulators) |
| consumer | 8 | 16-bit usage |

The SLAVE also keeps the last *queued* keyboard report, mouse button byte and consumer usage.
These are used by ALL_UP.

### 2.1 Adding to the keyboard / consumer queue
- If the queue is full, overwrite the newest entry; otherwise append.
- Update the "last queued" copy.

### 2.2 Adding to the mouse queue (merging)
- If the queue is not empty and (the newest entry has the same buttons, **or** the queue is full):
  set the newest entry's buttons to the new value and add dx, dy, wheel and pan to it.
- Otherwise append a new entry.
- Update the "last queued buttons".
- As a result, motion with unchanged buttons collapses into one entry, and a button change
  starts a new entry so the click order is kept.

### 2.3 ALL_UP
- If the last queued keyboard report is not all zero, add an all-zero report.
- If the last queued mouse buttons are not zero, add a mouse entry (0, 0, 0, 0, 0).
- If the last queued consumer usage is not zero, add usage 0.

### 2.4 Draining to USB (every main-loop iteration)
- **Keyboard**: if non-empty and the EP1 send succeeds, pop.
- **Mouse**: take the oldest entry e.
  - Report protocol: send buttons, dx' = clamp(e.dx, +-32767), dy' = clamp(e.dy, +-32767),
    w' = clamp(e.wheel, +-127), p' = clamp(e.pan, +-127). If the send succeeds, subtract the
    sent values from e. Pop e when all four accumulators are 0. A button-only entry is sent once
    with zero motion and then popped.
  - Boot protocol: see section 2.5.
- **Consumer**: if non-empty and the EP3 send succeeds, pop.

### 2.5 Boot-protocol mouse: old behaviour vs intended behaviour

The host selects the protocol per interface with SET_PROTOCOL. The mouse report is 3 bytes in
boot protocol: buttons & 0x07, dx int8, dy int8.

- **Old behaviour (bug):**
  - the drain step clamps to +-32767 and subtracts those amounts from the accumulators;
  - the report itself clamps dx and dy to +-127;
  - so any motion beyond +-127 in one report is **lost**;
  - wheel and pan are subtracted and discarded.
- **Intended behaviour (specify this):**
  - in boot protocol, dx' = clamp(e.dx, +-127) and dy' = clamp(e.dy, +-127);
  - send (buttons & 0x07, dx', dy');
  - on success subtract only dx' and dy', so the remainder is carried into the following
    reports;
  - wheel and pan cannot be represented in boot protocol, so set them to 0 (discard) on success;
  - pop when dx and dy are 0. Examples are in 11 section 7.
- In both versions the clamp is symmetric (+-127). The value -128 is never sent.

## 3. Frames from the MASTER

- **Any frame with type >= 0x80 is ignored completely.** It does not count as link activity.
- For every other valid frame:
  - record the receive time;
  - set master-link = 1 ("master-link" = this SLAVE considers its MASTER link up; "selected" = the last LINK_BEAT said this SLAVE is the target);
  - then handle it by type:

| Type | Condition | Action |
|---|---|---|
| KBD_REPORT | LEN >= 8 | add the first 8 payload bytes to the keyboard queue; record "traffic now" |
| MOUSE_REPORT | LEN >= 7 | add (b0, int16 b1..b2, int16 b3..b4, int8 b5, int8 b6) to the mouse queue; record "traffic now" |
| CONSUMER_REPORT | LEN >= 2 | add the uint16 to the consumer queue (no traffic indication) |
| ALL_UP | - | section 2.3 |
| SLAVE_TO_BOOT | - | schedule bootloader entry (section 6) |
| LINK_BEAT | LEN >= 1 | selected = payload[0] & 1 |
| other < 0x80 | - | nothing more (link activity only) |

## 4. SLAVE 1 ms tasks (in this order)

1. Close the double-tap window once, when now >= 500.
2. **Link watchdog**: if master-link and now - last receive >= 500 ms:
   - master-link = 0, selected = 0;
   - do ALL_UP (section 2.3). This sends all-released reports to the PC once.
3. **Back-to-PC-A repeat** (section 5).
4. **Status / probe**: if now - last status time >= (master-link ? 100 : 500) ms:
   - record the time;
   - enable the TX pin;
   - queue SLAVE_REPORT [slave flags, PC LED byte, version lo, version hi].
   The first report goes out at now >= 500.
5. **Release the line after a probe**: if master-link is 0, the TX pin is enabled and the UART is TX
   idle (05 section 2), gate the TX pin off. While the link is down, the pin is driven only for
   about 80 microseconds every 500 ms. That probe is what brings the link up, because the MASTER
   enables its TX only after hearing a SLAVE_REPORT.
6. **Bootloader entry**: when the scheduled time is reached, do the software entry
   (02 section 6, item 4). No ALL_UP is sent first.
7. **LED** (PC13, active low):
   - link down: 1 Hz blink (lit while (now / 500) is odd);
   - link up: lit for 20 ms after each keyboard/mouse frame ("flash on traffic"), dark otherwise.

Slave flags = S_ENUMERATED (USB configuration != 0) | S_SUSPENDED (suspend flag, 7.5) |
S_MASTER_SEEN (master-link).

## 5. "Back to PC A" request

Triggered by the vendor feature command (7.4):
- Set a deadline = now + 300 ms. A new command restarts the deadline.
- On each 1 ms tick while a request is pending:
  - if master-link is 0, or selected is 0, or now >= deadline: cancel the request;
  - otherwise, if now is a multiple of 50 (now % 50 == 0): queue a BACK_TO_PC_A frame.
- Effect: the frame repeats every 50 ms, aligned to absolute 50 ms boundaries, until the
  MASTER's next LINK_BEAT clears selected, or for at most 300 ms.
- The MASTER honours it only while this SLAVE is the target (05 section 8).

## 6. Bootloader entry scheduling

- SLAVE_TO_BOOT (UART) or the feature command 0xB1 (7.4) sets the entry time to now + 20 ms,
  unless one is already scheduled.
- The 20 ms lets the control transfer of a feature command finish before the reset.

## 7. USB HID composite device

### 7.1 Interfaces and endpoints

| Interface | Class/Sub/Proto | Endpoint | Max packet | bInterval | Report |
|---|---|---|---|---|---|
| 0 keyboard | 03/01/01 (boot keyboard) | 0x81 interrupt IN | 8 | 1 ms | 8 bytes, no report ID |
| 1 mouse | 03/01/02 (boot mouse) | 0x82 interrupt IN | 8 | 1 ms | 7 bytes (report protocol) / 3 bytes (boot) |
| 2 misc | 03/00/00 | 0x83 interrupt IN | 8 | 1 ms | input report ID 1 (consumer, 3 bytes); feature report ID 2 (vendor, 8 bytes) |

- There are no OUT endpoints. The keyboard LED output report arrives by SET_REPORT on EP0.
- HID class descriptor: bcdHID 0x0111, country 0, one report descriptor. The report descriptor
  bytes are in 07.
- Interface 2 holds **two top-level application collections**: Consumer Control (report ID 1)
  and vendor page 0xFF00 usage 1 (report ID 2). Windows therefore creates two HID collections
  for interface 2 (device path suffixes `&col01` and `&col02`) (10).

### 7.2 PMA layout

| Item | Offset | Count field |
|---|---|---|
| EP0 TX | 0x40 | - |
| EP0 RX | 0x80 | COUNT_RX 0x8400 |
| EP1 TX | 0xC0 | - |
| EP2 TX | 0xD0 | - |
| EP3 TX | 0xE0 | - |

The RX entries of EP1..3 are 0.

### 7.3 Standard requests

- Same as the MASTER (05 section 10.3), with these differences:
  - **SET_CONFIGURATION** (non-zero): EP1..3 become interrupt endpoints with RX DISABLED and
    TX NAK (DATA0), and their busy flags are cleared. Zero disables them.
  - **CLEAR_FEATURE(ENDPOINT_HALT)** for endpoints 1..3 (when configured): re-initialise that
    endpoint (DATA0, TX NAK) and clear its busy flag.
  - **GET_DESCRIPTOR with recipient = interface** (bmRequestType 0x81):
    - type 0x22 returns the report descriptor of interface wIndex (0, 1, 2); other indices get a
      STALL;
    - type 0x21 returns the 9-byte HID descriptor of interfaces 0..2;
    - any other type gets a STALL.
  - GET_DESCRIPTOR with recipient = device: types 1, 2, 3 only. BOS (15) and others get a STALL.
- Vendor requests: STALL. There is no MS OS descriptor.
- Bus reset additionally:
  - sets the protocol of all three interfaces to 1 (report);
  - sets the idle rates to 0;
  - clears the suspended flag;
  - clears the busy flags.

### 7.4 HID class requests

These are requests with bmRequestType bits 6..5 = 01 (any recipient). wIndex low byte is the
interface; > 2 gets a STALL.

| bRequest | Interface | Behaviour |
|---|---|---|
| GET_REPORT (0x01) | 0 | the last *sent* keyboard report (8 bytes, all zero before the first send), for any report type/ID |
| GET_REPORT | 1 | zeros: 7 bytes in report protocol, 3 bytes in boot protocol |
| GET_REPORT | 2, type Feature (3), ID 2 | 8 bytes: `02, version lo, version hi, slave flags, PC LED byte, selected-now, 00, 00`. selected-now = 1 only if master-link and selected. |
| GET_REPORT | 2, type Input (1), ID 1 | 3 bytes: `01, usage lo, usage hi` (last sent consumer usage) |
| GET_REPORT | 2, other | STALL |
| GET_IDLE (0x02) | 0..2 | 1 byte: the stored idle rate |
| GET_PROTOCOL (0x03) | 0..2 | 1 byte: the stored protocol (1 = report, 0 = boot) |
| SET_IDLE (0x0A) | 0..2 | store the wValue high byte; no periodic repeat is implemented; zero-length status |
| SET_PROTOCOL (0x0B) | 0..2 | store wValue & 1; zero-length status |
| SET_REPORT (0x09) | 0..2 | wLength 0 or > 64 gets a STALL. Otherwise receive the data stage (complete at wLength or a short packet), then evaluate it (below) and send a zero-length status. |
| other | | STALL |

How a SET_REPORT data stage is evaluated:
- Interface 0, report type Output (2): PC LED byte = data[0]. There is no report ID, so it is
  sent raw. The LED bit meanings are in 04 section 6.
- Interface 2, type Feature (3), at least 4 bytes, data = `02 B1 42 4C` (`2, 0xB1, 'B', 'L'`):
  schedule bootloader entry (section 6).
- Interface 2, type Feature (3), at least 4 bytes, data = `02 C1 50 41` (`2, 0xC1, 'P', 'A'`):
  start the back-to-PC-A request (section 5).
- Anything else is accepted and ignored. Hosts send the full 8-byte feature report with
  trailing zeros.

### 7.5 Suspend flag
- On each poll, ISTR.SUSP sets the flag. ISTR.WKUP or ISTR.SOF clears it.
- The flags are then acknowledged.
- No low-power mode and no remote wake-up are used.

### 7.6 Sending

A send succeeds only if the device is configured and that endpoint is not busy. It:
- writes PMA;
- sets COUNT;
- marks the endpoint busy;
- sets TX VALID.

CTR_TX clears busy. The report formats are:

| Endpoint | Format |
|---|---|
| keyboard EP1 | 8 bytes as queued; on success remember it for GET_REPORT |
| mouse EP2, report protocol | 7 bytes: buttons & 0x1F, dx int16 LE, dy int16 LE, wheel int8, pan int8 |
| mouse EP2, boot protocol | 3 bytes (section 2.5) |
| consumer EP3 | 3 bytes: `01, usage lo, usage hi`; on success remember the usage |

## Open points

1. The boot-protocol mouse bug (section 2.5). The intended behaviour is specified here.
2. When the mouse queue is full, a new entry with a *different* button state is merged into the
   newest entry. The button value is overwritten, so a short click can be lost under sustained
   overload (16 pending button changes). The keyboard/consumer queues overwrite their newest
   entry when full, with the same effect.
3. SET_IDLE is stored but the device never repeats reports. That is acceptable for idle 0
   (Windows default).
4. GET_REPORT on the mouse interface returns zeros, not the current button state.
5. The back-to-PC-A frame timing is aligned to absolute multiples of 50 ms, so the first frame
   leaves 0..49 ms after the command.
6. The device reports bus-powered 100 mA and does not reduce its current during suspend.
7. The bootloader-entry time and the back-to-PC-A deadline are stored as absolute times with
   0 meaning "none". They have the same wrap-around issue as 05 open point 4. Use separate
   pending flags in a new implementation.
8. The S_SUSPENDED flag drops on the next SOF. A suspended bus is reported only while no SOF
   arrives, which matches a real suspend.
