# 02 - Flash map, device-ID page and boot handshake

## 1. Flash map (1 KB pages)

| Range | Size | Content | Written by |
|---|---|---|---|
| 0x08000000 - 0x08001BFF | 7 KB (pages 0..6) | bootloader code + vector table | SWD only |
| 0x08001C00 - 0x08001FFF | 1 KB (page 7) | device-ID page | bootloader, once |
| 0x08002000 - flash end | rest | application (vector table at 0x08002000) | bootloader over USB DFU, or SWD |

- Page size is 1024 bytes for the whole range used. The bootloader treats the page size as a
  constant 1024.
- **Flash end**: read the 16-bit flash-size register at 0x1FFFF7E0 (size in KB). If it reads 0
  or more than 512, assume 64 KB. Flash end = 0x08000000 + size x 1024. Clone parts may report
  128 KB. The bootloader then accepts images up to 0x08020000 (open point 1).
- The application is linked for 0x08002000 with a 56 KB region (up to 0x08010000) and 20 KB of
  RAM (initial stack pointer 0x20005000). The bootloader uses the same RAM size.
- The bootloader never erases or programs anything below 0x08002000 except the device-ID page,
  and that only in the one-time generation step.

## 2. Device-ID page (0x08001C00)

The record is 20 bytes at the start of the page, all words little-endian:

| Offset | Size | Field | Value |
|---|---|---|---|
| 0 | 4 | magic | 0x4E53314B (bytes `4B 31 53 4E`) |
| 4 | 4 | ID word 0 | W0 |
| 8 | 4 | ID word 1 | W1 |
| 12 | 4 | ID word 2 | W2 |
| 16 | 4 | check | bitwise NOT of (magic XOR W0 XOR W1 XOR W2) |

- The page is **valid** if magic matches and check equals the formula. Example: 11 section 6.
- The rest of the page stays erased (0xFF).
- The SWD programming script reads these five words and evaluates the same formula (10).

### 2.1 Serial selection (bootloader and application)

1. If the hardware UID is valid (01 section 3), use it.
2. Else, if the device-ID page is valid, use W0..W2.
3. Else:
   - application: use zeros;
   - bootloader in USB mode: generate an ID once (2.2).

The bootloader runs selection only after it has decided to stay in USB mode (section 3). A
board that always boots straight into its application never gets an ID page. Entering the
bootloader once (for example with a RESET double-tap while USB is connected) creates it.

### 2.2 One-time ID generation (bootloader only)

The exact random algorithm is not an interface. Any method with good entropy is acceptable as
long as these rules hold:
- The result must be a valid UID by the rule in 01 (not all zero, not all ones). If it is not,
  change W0 (the old code XORs W0 with 0xA5A5A5A5).
- Erase page 0x08001C00, then program the 20-byte record (halfword writes, verify). If the
  erase fails, skip programming. The serial still uses the generated words for this session,
  and a new ID will be generated at the next boot.
- Entropy used by the old implementation, for reference:
  - an FNV-1a hash of the uninitialised SRAM words from 0x20002000 to 0x20002FFF, taken at
    reset before .data/.bss setup;
  - 3 x 512 conversions of ADC1 channel 16 (internal temperature sensor, shortest sample time,
    TSVREFE set), each mixed with the SysTick current value;
  - a 32-bit mix/finaliser per word.
- A full-chip erase by SWD removes the page, so a new ID is generated. Programming only the
  bootloader pages (0..6) or only the application keeps it.

## 3. Boot decision (bootloader, straight from reset)

The bootloader starts on the reset clock (HSI 8 MHz) and **does not change clocks before
deciding**. The steps run in this order:

1. Enable the PWR and BKP clocks (RCC_APB1ENR bits 28 and 27).
2. `request = 0`.
3. If BKP_DR1 (0x40006C04) low 16 bits == **0x424C**, set request (software entry).
4. If BKP_DR2 (0x40006C08) low 16 bits == **0xB007** *and* RCC_CSR.PORRSTF (bit 27) is
   **clear**, set request (double-tap, or early application reset).
   - After a power-on/power-down reset a stale DR2 is ignored. Contact bounce when a USB cable
     is plugged in can power-cycle the board inside the window, and the backup domain may
     survive the dip.
5. Set RCC_CSR.RMVF (bit 24) to clear all reset flags. As a result the application never sees
   reset-cause flags.
6. If DR1 or DR2 is non-zero: set PWR_CR.DBP (bit 8), write DR1 = 0 and DR2 = 0, clear DBP.
7. Disable the PWR and BKP clocks again.
8. Sample PB13:
   - enable GPIOB, set PB13 to input with pull-up (CRH nibble 0x8, ODR bit 13 = 1);
   - wait about 1-3 ms (old code: a 4000-iteration busy loop at 8 MHz);
   - if PB13 reads low, set request;
   - restore PB13 to floating input (nibble 0x4), clear its ODR bit, and disable the GPIOB clock.
9. If request is clear *and* the application is valid (section 4), start the application
   (section 5). Otherwise enter USB DFU mode (03).

## 4. Application validity test

Let SP = word at 0x08002000 and PC = word at 0x08002004. The application is valid when all of
these hold:
- 0x20000000 < SP <= 0x20010000, and SP is 4-byte aligned;
- PC bit 0 is set (Thumb);
- (PC with bit 0 cleared) >= 0x08002008 and < flash end (section 1).

An erased or partly written image fails this test. The DFU download writes the first 8 bytes
(SP and PC) last for exactly this reason (03).

## 5. Starting the application

Do these in this order:
1. Enable the PWR/BKP clocks, set DBP, write **BKP_DR2 = 0xB007** (open the double-tap
   window), clear DBP, disable the PWR/BKP clocks.
2. SCB_VTOR (0xE000ED08) = 0x08002000.
3. Load MSP from SP, then branch to PC (the Thumb address as stored).

Clocks, SysTick, NVIC and GPIO stay as after reset. Only GPIOB was enabled briefly, and it
was restored.

## 6. Application obligations

An application image that runs behind this bootloader must:

1. Be linked at 0x08002000, with its vector table there. Set SCB_VTOR = 0x08002000 as the
   very first action of the reset handler, before .data/.bss initialisation.
2. **Close the double-tap window**: about 500 ms after start (old code: when its 1 ms tick
   counter first reaches >= 500), enable the PWR and BKP clocks, set DBP, write BKP_DR2 = 0,
   and clear DBP. Do this exactly once. If the application never does this, every reset after
   the first one enters the bootloader. If it resets before doing this, for example in a crash
   loop, the next reset enters the bootloader. This is intended recovery behaviour.
3. **Force USB re-enumeration at start**: before enabling the USB peripheral, drive PA12 (D+)
   low as a push-pull output for about 10 ms, then return it to floating input. The board has a
   fixed D+ pull-up, so without this the host would not notice that the device changed.
4. **Software entry into the bootloader**: enable the PWR and BKP clocks, set DBP, write
   BKP_DR1 = 0x424C, execute DSB, then write SCB_AIRCR = 0x05FA0004 (SYSRESETREQ) and loop.
   The bootloader pulses D+ low itself at start, so the application does not need to.
5. **Fault handling**: any NMI, HardFault, MemManage, BusFault or UsageFault performs an
   immediate SYSRESETREQ. If that happens within the 500 ms window, the bootloader takes over.
   This gives crash-loop recovery. Unused interrupts may spin forever.

## 7. Ways into the bootloader (summary)

| Way | Mechanism | Notes |
|---|---|---|
| Software | application writes BKP_DR1 = 0x424C and resets | normal update path; triggered by host commands (04, 05, 06) |
| RESET double-tap | second reset while BKP_DR2 = 0xB007 (within about 0.5 s of the application starting) | not after power-on reset |
| Early crash | application resets before it clears DR2 | same mechanism as the double-tap |
| PB13 low at reset | external button or jumper to GND | |
| No valid application | validity test fails | |

The BKP registers lose their contents when all power is removed (no battery on VBAT beyond
the 3.3 V rail), so a cold power-on never starts in the bootloader by accident.

## Open points

1. Flash-end handling trusts the flash-size register. Clone parts report 128 KB, so the
   bootloader will program and read back up to 0x08020000. The application link region is only
   56 KB. A new implementation may cap the application area at 64 KB (0x08010000) or keep the
   register-based rule. Writing beyond real flash on a 64 KB part would fail with errPROG/errERASE.
2. If generation fails to program the page (erase error), the board gets a fresh random ID on
   every bootloader start, and the applications report zeros.
3. A SWD-connected debugger that resets the board within 0.5 s of application start puts it
   into the bootloader (double-tap rule). This is expected; one more reset continues normally.
