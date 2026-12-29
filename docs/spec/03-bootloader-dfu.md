# 03 - Bootloader (USB DFU 1.1)

The bootloader decides whether to stay (02 section 3). When it stays, it runs the USB DFU
device described here. The code must fit in 7 KB (0x08000000-0x08001BFF). The old
implementation is about 3.9 KB of register-level C, with no interrupts used.

## 1. Start-up in DFU mode (order matters)

1. Clocks (same routine as the application, 05 section 1):
   - FLASH_ACR = 0x12 (prefetch on, 2 wait states);
   - turn HSE on and wait up to 100 000 polling iterations for HSERDY;
   - HSE ready: RCC_CFGR = 0x001D8400 (PLL = HSE x 9 = 72 MHz, USB = PLL / 1.5, APB1 = /2, ADC = /6);
   - no HSE: turn HSE off, RCC_CFGR = 0x00688400 (PLL = HSI/2 x 12 = 48 MHz, USB = PLL / 1, APB1 = /2);
   - turn PLL on, wait for PLLRDY, switch SW to PLL, wait until SWS = PLL.
2. Enable the GPIOA and GPIOC clocks. Make PC13 a push-pull output at 2 MHz, driven high
   (LED off).
3. SysTick: reload = core clock / 1000 - 1, current = 0, CSR = 5 (core clock, enabled, **no
   interrupt**). The main loop polls COUNTFLAG as a 1 ms tick.
4. Force detach: drive PA12 low as a push-pull 2 MHz output for 20 ms (counted on COUNTFLAG),
   then return it to floating input. This forces a re-enumeration after a reset the host did
   not see.
5. Serial selection or generation (02 section 2.1).
6. USB init:
   - enable the USB clock (RCC_APB1ENR bit 23);
   - USB_CNTR = FRES (PDWN cleared), wait about 1000 loop iterations;
   - USB_CNTR = 0 (no interrupt sources enabled, the device is polled);
   - USB_ISTR = 0.
7. Main loop forever:
   - On each 1 ms tick, update the LED (section 7) and handle a pending reset (section 8).
   - Then poll the USB device (section 2).

## 2. USB device engine (polled)

### 2.1 Polling

Each poll does the following:
- If ISTR.RESET is set, clear only that flag (write ISTR with all other bits 1) and perform the
  bus-reset setup (2.2).
- Clear PMAOVR, ERR, WKUP, SUSP, SOF and ESOF if any are set. Suspend is ignored and no low-power
  mode is used.
- While ISTR.CTR is set (at most 8 rounds per poll): read USB_EP0R.
  - If CTR_TX is set: clear it, then run the IN-complete handler.
  - If CTR_RX is set: run the OUT/SETUP handler.

### 2.2 Bus reset setup

- BTABLE = 0.
- Packet memory (PMA, byte offsets in USB space): buffer table at 0; EP0 TX buffer at 0x40;
  EP0 RX buffer at 0x80. COUNT0_TX = 0, COUNT0_RX = 0x8400 (64-byte buffer).
- USB_EP0R: type CONTROL, address 0, RX = VALID, TX = NAK. Then USB_DADDR = 0x80 (EF set,
  address 0).
- Configuration value = 0, no pending address, no transfer in progress.
- DFU: if the state is not dfuERROR, set state dfuIDLE and status OK. **A bus reset does not
  clear dfuERROR.**

### 2.3 Control transfer handling (shared pattern, also used by both applications)

- On SETUP:
  - read the 8 setup bytes from the EP0 RX buffer and clear CTR_RX;
  - drop any IN or OUT data stage in progress;
  - dispatch on bmRequestType bits 6..5: standard (0), class (1), vendor (2), reserved (stall).
- IN data stage:
  - the reply length is min(available, wLength);
  - send it in 64-byte packets;
  - send a trailing zero-length packet only if 0 < length < wLength and length is a multiple
    of 64;
  - after the last packet, arm RX VALID for the status OUT.
- OUT status after an IN data stage: clear CTR_RX and re-arm RX VALID.
- No-data request: send a zero-length IN (COUNT0_TX = 0, TX VALID) and arm RX VALID.
- STALL: set both EP0 TX and RX to STALL. The next SETUP clears it (hardware accepts SETUP
  regardless).
- SET_ADDRESS: remember the address. Write USB_DADDR = 0x80 | address only when the status-stage
  IN completes (next CTR_TX on EP0).
- Writing USB_EPnR follows RM0008: write 1 to keep the CTR bits; the toggle-type fields (STAT,
  DTOG) change only where a 1 is written.

### 2.4 Standard requests (bootloader)

| Request | Behaviour |
|---|---|
| GET_STATUS (any recipient) | 2 bytes `00 00` |
| CLEAR_FEATURE, SET_FEATURE | accepted, zero-length status, no effect |
| SET_ADDRESS | as in 2.3 |
| GET_DESCRIPTOR | type 1 device (18 bytes), 2 configuration (27 bytes), 3 string (01), 15 BOS (33 bytes); any other type, including device qualifier 6, gets a STALL |
| GET_CONFIGURATION | 1 byte, the stored value |
| SET_CONFIGURATION | store wValue low byte (any value accepted), zero-length status |
| GET_INTERFACE | 1 byte `00` |
| SET_INTERFACE | alternate 0: accepted; otherwise STALL |
| anything else | STALL |

Vendor requests: only the MS OS 2.0 request (01 section 5) is answered. All others get a STALL.

## 3. DFU descriptors

- Interface 0, alternate 0, 0 endpoints, class 0xFE, subclass 0x01, protocol 0x02 (DFU mode),
  iInterface 4 (`Application Flash`).
- DFU functional descriptor (9 bytes, type 0x21):

| Field | Value |
|---|---|
| bmAttributes | 0x0F = bitCanDnload, bitCanUpload, bitManifestationTolerant, bitWillDetach |
| wDetachTimeOut | 255 ms (not used by the device) |
| wTransferSize | 1024 |
| bcdDFUVersion | 0x0110 |

There is a single alternate setting (the application flash), so there is no DfuSe address
command. Golden bytes are in 07.

## 4. DFU class requests

All class-type requests (bmRequestType bits 6..5 = 01, any recipient) go to DFU handling.
- If wIndex low byte != 0, STALL with no state change.
- `ERR(code)` below means: state = dfuERROR, status = code, and STALL EP0.

State codes: dfuIDLE 2, dfuDNLOAD-SYNC 3, dfuDNBUSY 4 (never reported), dfuDNLOAD-IDLE 5,
dfuMANIFEST-SYNC 6, dfuMANIFEST 7 (never reported), dfuMANIFEST-WAIT-RESET 8 (never reported),
dfuUPLOAD-IDLE 9, dfuERROR 10. appIDLE/appDETACH (0/1) are never used.

Status codes used: OK 0x00, errERASE 0x04, errPROG 0x06, errVERIFY 0x07, errADDRESS 0x08,
errNOTDONE 0x09, errSTALLEDPKT 0x0F. errWRITE 0x03 is defined but never produced.

| bRequest | Name | Accepted when | Action |
|---|---|---|---|
| 0 | DFU_DETACH | any state | zero-length status, then request a reset (section 8). wValue (timeout) is ignored. |
| 1 | DFU_DNLOAD | bmRequestType must be 0x21, else STALL with no state change | see 4.1 |
| 2 | DFU_UPLOAD | bmRequestType must be 0xA1, else STALL with no state change | see 4.2 |
| 3 | DFU_GETSTATUS | any state | see 4.3; 6-byte reply |
| 4 | DFU_CLRSTATUS | any state | if state is dfuERROR: state = dfuIDLE, status = OK. Always a zero-length status. |
| 5 | DFU_GETSTATE | any state | 1-byte reply: the current state |
| 6 | DFU_ABORT | any state | state = dfuIDLE, status = OK, drop the saved first 8 bytes (4.1), zero-length status |
| other | - | - | STALL, no state change |

### 4.1 DNLOAD

The device keeps:
- a download offset `off`;
- an erase frontier `EF` (every page below it has been erased in this download);
- an 8-byte "first bytes" buffer with a pending flag.

**wLength = 0** (end of image):
- state dfuDNLOAD-IDLE: state = dfuMANIFEST-SYNC, zero-length status;
- any other state: ERR(errNOTDONE).

**wLength > 0**:
- Accepted only in dfuIDLE or dfuDNLOAD-IDLE, and only if wLength <= 1024. Otherwise
  ERR(errSTALLEDPKT).
- Coming from dfuIDLE: off = 0, EF = 0x08002000, first-bytes pending = false.
- **wValue (block number) is ignored.** Blocks are assumed to arrive in order. The address is
  0x08002000 + off, where off is the sum of all previous block lengths of this download (not
  blockNum x 1024).
- Collect the data stage into a 1024-byte buffer. It is complete when the expected length is
  reached or a packet shorter than 64 bytes arrives. Then process the block **before** the
  status stage:
  1. If address + length > flash end: ERR(errADDRESS).
  2. Unlock flash (FLASH_KEYR 0x45670123 then 0xCDEF89AB, only if LOCK is set).
  3. For every 1 KB page that overlaps [address, address + length) and is >= EF: page-erase
     it and set EF = page + 1024. On error: lock, ERR(errERASE).
  4. If off == 0 and length >= 8: copy the first 8 bytes to the first-bytes buffer, set pending,
     and program only from address + 8 (length - 8 bytes).
  5. Program (4.4). Lock flash. Program error: ERR(errPROG). Read-back mismatch: ERR(errVERIFY).
  6. off += received length; state = dfuDNLOAD-SYNC; send a zero-length status IN.

### 4.2 UPLOAD

- From dfuIDLE: upload offset u = 0. From dfuUPLOAD-IDLE: continue. Any other state:
  ERR(errSTALLEDPKT).
- len = min(wLength, 1024). Available n = min(len, flash end - (0x08002000 + u)), or 0 if
  already past the end.
- Reply with n bytes read directly from flash at 0x08002000 + u. Then u += n.
- If n < len, state = dfuIDLE (short block ends the upload). Otherwise state = dfuUPLOAD-IDLE.
- wValue is ignored. The upload covers 0x08002000 up to flash end.

### 4.3 GETSTATUS

Before replying:
- In dfuDNLOAD-SYNC: state = dfuDNLOAD-IDLE. The block is already programmed, so dfuDNBUSY is
  never reported.
- In dfuMANIFEST-SYNC: if first bytes are pending, program those 8 bytes at 0x08002000 (4.4)
  and clear pending.
  - On any failure: state = dfuERROR, status = errPROG (a verify mismatch is also reported as
    errPROG here).
  - On success: state = dfuIDLE, and request a reset (section 8).

Reply, 6 bytes: `[bStatus, bwPollTimeout = 5 ms as 24-bit LE (05 00 00), bState, iString = 0]`.
bState is the state *after* the update above. Examples:
- block accepted: `00 05 00 00 05 00`;
- manifestation done: `00 05 00 00 02 00`;
- address error: `08 05 00 00 0A 00`.

### 4.4 Flash programming rules

- Program halfword by halfword. A trailing odd byte is padded with 0xFF in the high byte.
- **Skip every halfword equal to 0xFFFF**, because it is already erased.
- For each written halfword:
  - set PG;
  - write the halfword;
  - wait for BSY to clear;
  - read FLASH_SR and clear EOP/PGERR/WRPRTERR by writing them back.
  - If PGERR or WRPRTERR was set: program error, stop.
  - Read the halfword back. If it differs: verify error, stop.
  - Clear PG.
- Page erase: wait for BSY to clear, set PER, write FLASH_AR, set STRT, wait, check the errors
  as above, clear PER.
- Because the first 8 bytes are written last, an interrupted download leaves SP/PC erased
  (0xFFFFFFFF). The validity test (02 section 4) then fails, and the board stays in the
  bootloader.

## 5. State machine summary

```
            DNLOAD(len>0)                 GETSTATUS
 dfuIDLE ------------------> DNLOAD-SYNC ----------> DNLOAD-IDLE --DNLOAD(len>0)--> DNLOAD-SYNC ...
    ^                                                    |
    |                                            DNLOAD(len=0)
    |                                                    v
    |  GETSTATUS (first 8 bytes OK, reset requested)  MANIFEST-SYNC
    +----------------------------------------------------+
 dfuIDLE --UPLOAD(full)--> UPLOAD-IDLE --UPLOAD(full)--> UPLOAD-IDLE --UPLOAD(short)--> dfuIDLE
 any --error--> dfuERROR --CLRSTATUS--> dfuIDLE ;  any --ABORT--> dfuIDLE
```

## 6. Host sequence expected by the existing DFU flashing tool

See 10 section 2. In short:
1. GETSTATUS; if dfuERROR then CLRSTATUS, else if not dfuIDLE then ABORT; expect dfuIDLE.
2. For each 1024-byte block: DNLOAD(wValue = index), then GETSTATUS polls until dfuDNLOAD-IDLE.
3. DNLOAD with length 0, then **one** GETSTATUS, which must already report status OK. The
   device programs the first 8 bytes inside that GETSTATUS.
4. The device resets about 200 ms later into the application.

`dfu-util -d 1209:0001 -D image.bin` also works with this device.

## 7. LED (PC13, active low) in DFU mode

The LED toggles every **500 ms** (1 Hz blink) while the state is dfuIDLE. It toggles every
**50 ms** (10 Hz) in any other state. That includes dfuDNLOAD-IDLE, dfuUPLOAD-IDLE and
**dfuERROR**, so an error keeps the LED blinking fast until CLRSTATUS, ABORT or a reset.

## 8. Reset after DETACH or manifestation

- A reset request starts a deadline 200 ms later, measured on the 1 ms tick. The deadline is set
  on the first tick after the request.
- At the deadline:
  - USB_CNTR = 0x0003 (FRES | PDWN), which detaches the device from the bus logically;
  - drive PA12 low for 20 ms (as in 1.4);
  - DSB;
  - SCB_AIRCR = 0x05FA0004.
- The next boot sees no markers, because the bootloader cleared them, and starts the application
  if it is valid.

## 9. Error handling summary

| Condition | Result |
|---|---|
| block would pass flash end | dfuERROR / errADDRESS, STALL |
| page erase error | dfuERROR / errERASE, STALL |
| program error (PGERR/WRPRTERR) | dfuERROR / errPROG, STALL |
| read-back mismatch | dfuERROR / errVERIFY, STALL |
| zero-length DNLOAD not in dfuDNLOAD-IDLE | dfuERROR / errNOTDONE, STALL |
| DNLOAD in wrong state or > 1024 bytes; UPLOAD in wrong state | dfuERROR / errSTALLEDPKT, STALL |
| manifestation write fails | dfuERROR / errPROG (reported in the GETSTATUS reply, no STALL) |
| wrong interface index, unknown request, wrong direction | STALL only |

## Open points

1. The block number is ignored and blocks are assumed sequential. A host that retries the same
   block after a lost status stage would shift the image. A new implementation may check
   wValue == expected index (0, 1, 2, ...) and fail with errSTALLEDPKT otherwise. This stays
   compatible with the existing tool and with dfu-util, which both count from 0.
2. If the first block is shorter than 8 bytes it is programmed directly, without protecting
   SP/PC. This is harmless, since such an image is not valid anyway.
3. A verify error during manifestation is reported as errPROG, not errVERIFY.
4. bitManifestationTolerant is advertised, but the device always resets after manifestation.
   Hosts must not expect to issue more requests after the final GETSTATUS.
5. bwPollTimeout is always 5 ms. Erase and program actually happen during the DNLOAD data/status
   stage (about 20 ms erase + about 25 ms programming per KB). Hosts need a control transfer
   timeout of a few hundred ms. The existing tool uses 5 s.
6. Device qualifier requests are stalled. This is correct for a full-speed-only device with
   bcdUSB 0x0201.
7. The HSI fallback runs USB from the HSI-derived PLL (48 MHz). HSI accuracy is outside the USB
   tolerance, so enumeration may be unreliable without a crystal.
