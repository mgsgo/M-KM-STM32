# 05 - Application firmware: common part and MASTER role

One application image runs on every board, linked at 0x08002000 (02). This file covers the
part shared by both roles (sections 1-3) and the MASTER role (sections 4-11). The SLAVE role
is in 06.

## 1. Common start-up (both roles)

1. Reset handler: SCB_VTOR = 0x08002000, copy .data, zero .bss, call main.
2. Clocks: identical to the bootloader (03 section 1). Result: core clock 72 MHz (HSE) or
   48 MHz (HSI fallback). APB2 = core clock, APB1 = core clock / 2.
3. SysTick: reload = core clock / 1000 - 1, CSR = 7 (core clock, interrupt, enable). The
   interrupt increments a 32-bit millisecond counter `now` (starts at 0).
4. Enable the GPIOA, GPIOB and GPIOC clocks. PC13 = push-pull 2 MHz output, high (LED off).
5. **Role strap**:
   - set PB8 to input with pull-up (ODR bit 8 = 1, CRH nibble 0x8) and wait 2 ms;
   - then sample PB8 5 times, 1 ms apart;
   - if it read low in >= 3 samples the role is **MASTER**, otherwise **SLAVE**.
   The role is read only here; changing it requires a reset.
6. D+ pulse: PA12 low as push-pull 2 MHz output for 10 ms, then floating input (02 section 6).
7. Run the role main loop. It never returns.

Both roles also do the following:
- **Close the double-tap window** on the first 1 ms tick where now >= 500 (02 section 6).
- **Fault handlers** (NMI, HardFault, MemManage, BusFault, UsageFault): write
  SCB_AIRCR = 0x05FA0004 at once. Unused interrupts spin.
- **Enter the bootloader** (02 section 6, item 4) when commanded; how the command arrives
  depends on the role.
- **Serial**: computed at start with the rule in 01 section 3 (application variant) and used as
  USB string 3.

## 2. UART driver (shared)

| Channel | Peripheral | TX | RX | Bus clock |
|---|---|---|---|---|
| ch1 | USART1 | PA9 | PA10 | APB2 = core clock |
| ch2 | USART2 | PA2 | PA3 | APB1 = core clock / 2 |
| ch3 | USART3 | PB10 | PB11 | APB1 |

Initialisation:
- Enable the GPIO port and USART clocks.
- TX pin: alternate-function push-pull 50 MHz (CNF:MODE 0xB).
- RX pin: input with pull-up (nibble 0x8, ODR bit 1), so an unplugged line idles high.
- USART_BRR = (pclk + baud/2) / baud. That is 72 / 36 / 48 / 24 for 1 Mbit/s at 72 / 36 / 48 / 24 MHz.
- USART_CR1 = UE | TE | RE | RXNEIE. Enable the NVIC IRQ (USART1 = 37, USART2 = 38, USART3 = 39).

Buffers, per channel:
- TX ring of 512 bytes, RX ring of 256 bytes. Both are powers of two, with free-running indices.

Interrupt handler:
- If RXNE or ORE is set, read DR (this also clears ORE). Store the byte if the RX ring has room;
  otherwise drop the byte.
- If TXEIE is enabled and TXE is set: if the TX ring is non-empty, write the next byte to DR;
  otherwise clear TXEIE.

Write (all or nothing):
- If free space < n, return "not queued". Nothing is written.
- Otherwise copy the bytes, publish the new head (with a memory barrier), then set TXEIE with
  interrupts briefly disabled.

**TX pin gating (back-power protection).** A channel's TX pin can be switched to floating input
(nibble 0x4). The USART keeps shifting bytes out, but they do not reach the wire. It is switched
back to AF push-pull when enabled. This stops an idle-high TX from powering an unpowered peer
board through the protection diode of its RX pin. That fault left boards half-powered, so they
did not reset properly when USB power came later.

"TX idle" means: TX ring empty *and* USART_SR.TC set.

## 3. Packet memory and USB engine (shared pattern)

Both applications use the polled engine of 03 section 2 with an extended buffer table. Endpoint
n's buffer-table entries are at PMA word offsets n*4+0..3: ADDR_TX, COUNT_TX, ADDR_RX, COUNT_RX.

Endpoint (re)initialisation sets:
- the type and address;
- DTOG_RX and DTOG_TX to 0 (DATA0);
- the requested STAT_RX/STAT_TX values.

All of these are written in one USB_EPnR write, using toggle semantics.

Endpoints other than those in use: if CTR is seen on them, clear the CTR bits and ignore.
CTR processing loop: up to 16 rounds per poll, using ISTR.EP_ID to select the endpoint.

## 4. MASTER: overview

```
host --(USB bulk, frames)--> MASTER --(UART ch1/ch2/ch3)--> SLAVE1/2/3
host <--(MASTER_REPORT)----- MASTER <--(SLAVE_REPORT, BACK_TO_PC_A)-- SLAVEs
```

State:
- target t (0 = PC A, 1..3);
- the four master-flag bits of 04 section 4.1 (M_BY_BUTTON, M_HOST_ALIVE, M_REJECTED, M_BY_SLAVE_PC);
- per SLAVE: heard, last flags, last LEDs, last version word, time of the last SLAVE_REPORT;
- the time of the last host frame;
- a "send status now" request flag.

## 5. MASTER start-up

1. Buttons PB9, PB5, PB14 and PB15: input with pull-up.
2. UART ch1..ch3 at 1 Mbit/s. **All three TX pins are gated off** until that SLAVE is heard.
3. Compute the serial; start the vendor USB device (section 10).
4. Main loop:
   - poll USB (this may call the host-frame handler);
   - drain all UART RX rings through one parser per channel;
   - then, only when the millisecond counter has advanced, run the 1 ms tasks (section 9).
   Each parser instance is separate: one for the host stream and one per UART channel.

## 6. Target selection rule (single function, used by every source)

`TC(t, origin)` ("target change"), where origin is host-cmd, panel or remote-pc:
1. If t > 3: do nothing (result: no change).
2. If t != 0 and SLAVE t is not ready (heard and its S_ENUMERATED flag set):
   - set M_REJECTED and remember the rejection time;
   - request a status send;
   - result: no change. The target, M_BY_BUTTON and M_BY_SLAVE_PC are unchanged.
3. Clear M_REJECTED.
4. If t differs from the current target:
   - if the current target is a SLAVE, queue ALL_UP to that SLAVE's UART;
   - set the target to t.
5. M_BY_BUTTON = (origin == panel); M_BY_SLAVE_PC = (origin == remote-pc).
6. Request a status send (result: changed).

## 7. Frames from the host (USB EP 0x01)

Every valid frame first sets M_HOST_ALIVE = 1 and records the time. Then, by type:

| Type | Action |
|---|---|
| KBD_REPORT, MOUSE_REPORT, CONSUMER_REPORT | if the target is a SLAVE and that SLAVE is heard: re-frame the same type and payload (as received, any length) to that SLAVE's UART, and record "traffic now" for the LED. Otherwise drop. |
| ALL_UP | queue ALL_UP to all three UARTs |
| STATUS_POLL | request a status send |
| TARGET_SET | if LEN >= 1: TC(payload[0], host-cmd) |
| MASTER_TO_BOOT | schedule bootloader entry 20 ms later (section 9) |
| SLAVE_TO_BOOT_FWD | n = payload[0] if LEN >= 1, else 1. If 1 <= n <= 3: if target == n, TC(0, host-cmd) first; then queue SLAVE_TO_BOOT to UART n. The frame is sent even if SLAVE n is not heard; with the TX pin gated it does not reach the wire. |
| anything else | ignored |

UART writes that do not fit are dropped silently (all-or-nothing). Flow control (section 10.4)
makes that unlikely.

## 8. Frames from SLAVE n (UART RX)

| Type | Condition | Action |
|---|---|---|
| SLAVE_REPORT | LEN >= 4 | If flags or LEDs differ from the stored values, request a status send. Store flags, LEDs and version; record the time. If SLAVE n was not heard: mark it heard, **enable its TX pin**, and request a status send. |
| BACK_TO_PC_A | target == n | queue ALL_UP to all three UARTs, then TC(0, remote-pc) |
| anything else | - | ignored (does not count as link activity) |

Only a SLAVE_REPORT with LEN >= 4 refreshes the "heard" timer. A shorter SLAVE_REPORT, a BACK_TO_PC_A and every other frame do not.

## 9. MASTER 1 ms tasks (in this order)

1. Close the double-tap window once, when now >= 500.
2. **Buttons** (section 11).
3. **Host watchdog**: if M_HOST_ALIVE is set and now - last host frame >= 500 ms:
   - M_HOST_ALIVE = 0;
   - queue ALL_UP to all three UARTs;
   - TC(0, host-cmd).
4. **SLAVE watchdogs**, for each n: if heard and now - last SLAVE_REPORT >= 500 ms:
   - heard = 0, stored flags = 0;
   - **gate its TX pin off**;
   - request a status send;
   - if target == n: TC(0, host-cmd).
   The stored LEDs and version stay as they were.
5. **LINK_BEAT**: every 100 ms (now - last >= 100), queue LINK_BEAT to each SLAVE, payload 1 if
   that SLAVE is the target, else 0. It is queued even while the TX pin is gated off.
6. **Status**:
   - if the master-flags byte or the target differs from the values at the last check, request
     a send;
   - every 100 ms, request a send;
   - if a send is requested, build the MASTER_REPORT frame (20 bytes) and offer it to EP 0x82.
     Clear the request only if the endpoint accepted it (not busy, configured). Otherwise retry
     on the next tick.
   Each status frame goes out as its own USB IN transaction, alone in the packet.
7. **Bootloader entry**: when the scheduled time is reached:
   - queue ALL_UP to all three UARTs;
   - busy-wait 10 ms so the bytes can leave;
   - do the software bootloader entry (02 section 6, item 4).
8. **LED** (PC13, active low; "lit" = output low). First matching rule wins:

| Condition | LED |
|---|---|
| M_REJECTED is set and now - rejection time < 400 ms | toggles every 50 ms (lit while (now / 50) is odd) |
| target is a SLAVE | lit, except dark for 20 ms after each forwarded report ("blinks off on traffic") |
| no SLAVE heard | 1 Hz blink (lit while (now / 500) is odd) |
| otherwise (target PC A, some SLAVE heard) | dark |

## 10. MASTER USB device (vendor class, WinUSB)

### 10.1 Descriptors and strings
See 01 and 07:
- bcdUSB 0x0201, PID 0x0002;
- one interface, class 0xFF/0x00/0x00;
- EP 0x01 bulk OUT 64 bytes and EP 0x82 bulk IN 64 bytes, bInterval 0;
- BOS + MS OS 2.0 with the MASTER GUID.

### 10.2 PMA layout

| Item | Offset | Count field |
|---|---|---|
| EP0 TX | 0x40 | - |
| EP0 RX | 0x80 | COUNT_RX 0x8400 |
| EP1 RX | 0xC0 | COUNT_RX 0x8400 (64 bytes) |
| EP2 TX | 0x100 | - |

Unused ADDR/COUNT entries are 0.

### 10.3 Requests

- Standard requests as in the bootloader (03 section 2.4), plus:
  - **SET_CONFIGURATION**: store the value.
    - Non-zero: initialise EP1 as bulk with RX VALID / TX DISABLED, and EP2 as bulk with
      RX DISABLED / TX NAK. Both start at DATA0.
    - Zero: disable both.
    - In both cases: clear the paused and busy flags, then send a zero-length status.
  - **CLEAR_FEATURE(ENDPOINT_HALT)** (recipient endpoint, wValue 0, device configured): for
    endpoint 1, re-initialise EP1 as above (DATA0, VALID) and clear "paused"; for endpoint 2,
    re-initialise EP2 (DATA0, NAK) and clear "busy". Always a zero-length status.
    This is what makes the host's WinUSB pipe reset work (10).
  - SET_FEATURE is acked and ignored. GET_STATUS always returns `00 00`. GET_DESCRIPTOR
    supports types 1, 2, 3 and 15.
- Class requests: STALL.
- Vendor requests: only the MS OS 2.0 request (01 section 5); all others STALL.

### 10.4 Data endpoints

- **EP1 OUT (host -> MASTER)**: on CTR_RX:
  - read COUNT (limited to 64);
  - copy the bytes out of PMA and clear CTR_RX;
  - feed every byte to the host parser, which handles frames at once (section 7).
  - Then **flow control**: re-arm RX VALID only if *every* UART TX ring has >= 128 free bytes.
    Otherwise leave EP1 NAKing and set "paused". On every poll, if paused, configured and space
    is available again, clear paused and re-arm VALID.
  - Reason: one 64-byte packet re-encodes into at most 64 bytes per UART, and ALL_UP is fanned
    out to all three.
- **EP2 IN (MASTER -> host)**: send accepts at most 64 bytes, and only if configured and not busy.
  It writes the PMA, sets COUNT, marks busy and sets TX VALID. CTR_TX clears busy.

## 11. Buttons

| Pin | Selects |
|---|---|
| PB9 | PC A (target 0) |
| PB5 | SLAVE1 |
| PB14 | SLAVE2 |
| PB15 | SLAVE3 |

- Pressed = low. All four pins are read from GPIOB_IDR once per 1 ms tick.
- Debounce per button, with these values: raw level, stable level, time of the last raw change.
  - If the raw level differs from the stored raw: store it and restart the timer.
  - Else, if raw differs from stable and >= 20 ms have passed since the change: stable = raw.
    If the new stable level is "pressed", act once. Release does nothing.
- Action:
  - PB9: queue ALL_UP to all three UARTs, then TC(0, panel). This always works.
  - SLAVE buttons: TC(n, panel). If SLAVE n is not ready this is rejected, which flashes the
    LED fast for 400 ms and sets M_REJECTED.
- Firmware updates are never blocked by the target state.

## Open points

1. When a heard SLAVE times out while it is the target, TC(0, host-cmd) queues ALL_UP to it. Its TX
   pin is already gated off, so this goes nowhere. The SLAVE releases everything itself after
   its own 500 ms timeout (06).
2. KBD/MOUSE/CONSUMER frames are forwarded without a length check. The SLAVE enforces the
   minimum lengths.
3. The M_REJECTED flag stays set after the 400 ms LED flash until the next successful
   selection. The host shows a notice on its rising edge only (08).
4. The 20 ms bootloader delay is scheduled as an absolute time, with 0 meaning "none". If the
   counter happens to be such that now + 20 wraps to 0, the request is lost (after about 49.7 days
   of uptime). A new implementation should use a separate pending flag.
5. Suspend/resume of the MASTER's own USB link is not handled. If PC A sleeps, the host
   watchdog returns the target to PC A after 500 ms.
6. MASTER does not check that a SLAVE_REPORT has S_MASTER_SEEN set before marking the SLAVE
   heard.
