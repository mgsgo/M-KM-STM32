# Spec gaps and implementation decisions

Each work package appends its entries. Do not rewrite other entries.

## WP2 - bootloader (bootloader/)

1. **Flash end / DFU area (02 open point 1).** The DFU download/upload limit and the
   application validity test both use `km_app_area_end()` from `include/flash_layout.h`:
   the flash-size register rule from 02 section 1, capped at 0x08010000. On 64 KB parts this
   is identical to the spec. On clone parts that report 128 KB, DFU stops at 0x08010000
   (errADDRESS beyond it, upload ends there) and an application whose reset vector lies above
   0x08010000 is treated as invalid. The application link region ends at 0x08010000, so no
   valid image is affected. 11 section 5 (upload example, 56 blocks) holds on every part.
2. **Block number (03 open point 1) is not checked.** wValue of DNLOAD/UPLOAD is ignored, as
   required by 03 section 4.1. A retried block would still shift the image, as before.
3. **Odd-sized non-final DNLOAD block.** The spec does not say what happens when a block with an
   odd length is followed by another block (the next block would start at an odd address, and
   flash can only be programmed in aligned halfwords). The bootloader answers such a following
   block with errADDRESS (dfuERROR, STALL) instead of writing misaligned data. The existing tool
   and dfu-util only send 1024-byte blocks before the last one, so they are not affected.
4. **Entropy for the one-time ID (02 section 2.2).** Not an interface. Implemented as: hash of
   the uninitialised SRAM window 0x20002000..0x20002FFF, taken when the ID is generated
   (the linker script asserts that .data/.bss stay below it and the 2 KB stack reserve stays
   above it, so the window is untouched until then), plus 3 x 512 ADC1 channel 16 conversions
   mixed with SysTick VAL, plus a 32-bit finaliser per word. The 0xA5A5A5A5 fix-up on W0 is kept.
   Every ADC end-of-conversion wait is bounded, so a non-working ADC cannot hang the bootloader.
5. **Faults in the bootloader.** The spec defines fault behaviour only for the application.
   The bootloader resets on any fault exception (NMI, HardFault, MemManage, BusFault,
   UsageFault). It enables no interrupts.
6. **Standard request details not covered by 03 section 2.4.** GET_DESCRIPTOR ignores the
   descriptor index for device, configuration and BOS. SET_INTERFACE checks only the alternate
   setting (wValue), not the interface number. No direction checks on standard requests. These
   follow the table in 03 literally.
7. **Size.** The image is about 4.1 KB, a little over 4 KB. 10 section 6 says the SWD script
   erases only the pages the bootloader binary covers ("pages 0..3 for a binary under 4 KB");
   with this image it erases pages 0..4. The device-ID page (page 7) is still kept.

## WP4 - Windows host UsbKmHost.exe (host-windows/)

1. **No Windows installer script.** Spec 08 describes no Windows install helper script.
   Start-at-logon is built into the exe (`/install`, `/uninstall`, tray menus). The only
   installer script in the spec is the Linux `install.sh` (09), so `host-windows/` has none.
2. **Exit sequence (08 open point 1): the intended behaviour is implemented.** The PC A role
   still follows the 4.9 steps: it queues TARGET_SET [0], and going local queues ALL_UP. After
   that the link worker stops the sender thread. If the MASTER is still open, the worker writes
   one packet synchronously, `[TARGET_SET 0][ALL_UP]`, and then closes with reason `exit`.
   TARGET_SET is included only when the target was not PC A.
3. **Other 08 open points (2, 3, 4, 6, 7) keep the old behaviour as described.**
   - The PC A hotkey fires on auto-repeat.
   - An empty `Hotkey=` is a parse error in the PC A role and means "no hotkey" in the SLAVE PC
     role.
   - The mouse accumulators survive a disconnect.
   - Version-only changes raise no status event.
4. **"MASTER open:" diag line (5.2 step 8).** The line is written only when an open attempt
   fails with a text different from the last logged one. After a successful connect, the
   remembered text is cleared. The next failure after a disconnect is therefore logged again,
   for example `MASTER open: not present`. A successful open writes `MASTER connected, SN ...`
   and no `MASTER open:` line.
5. **Hotkey text with no key part** (for example `Ctrl+Alt`) keeps the previous setting silently.
   No diag line is written, because 4.3 asks for `hotkey <text>` only on success. A key part
   must be a `System.Windows.Forms.Keys` member *name* whose value is a plain virtual-key code
   (1..255). These are rejected as parse errors:
   - numbers, which `Enum.Parse` would otherwise accept;
   - comma lists;
   - `None`;
   - modifier-flag members.
6. **UI-thread exceptions.** The spec only asks for an unhandled-exception logger. These
   choices were made:
   - Every posted UI callback and every timer tick is wrapped. An exception writes
     `ui callback error: <exception>` and the program continues.
   - `RefreshUi` has its own try/catch (`ui update error: ...`).
   - Anything else on the UI thread goes to `Application.ThreadException`. With
     `UnhandledExceptionMode.CatchException`, it writes `CRASH (unhandled): ...`, flushes and
     continues.
   - Other threads use `AppDomain.UnhandledException`, which writes the same line and flushes.
7. **Hook start failure** (`SetWindowsHookEx failed: a/b` or `hook thread did not start`) is
   treated as fatal. It produces the `fatal:` diag line and the message box
   `UsbKmHost 오류: <message>` (section 1 item 10).
8. **ECHO MOUSE `btnflags` format.** 6.6 gives `0x<usButtonFlags hex>` without a width or case.
   The choice is upper case with no padding (`0x0`, `0x1`, `0x400`). The loop-test regexes in
   10 section 5 do not read this field. All verbose and echo lines are formatted with the
   invariant culture, so the loop-test regexes (`-?\d+`) hold in every locale.
9. **SLAVE PC "send failed" balloon (8.3 step 2).** No title is given. The choice is
   `PC A로 돌아가기`, the title of the other 8.3 balloons.
10. **SLAVE PC hotkey parse error.** A hotkey text that cannot be parsed is handled like a
    failed registration (8.5 "not registered"): the diag line plus the 3000 ms warning
    balloon.
11. **Status reset on close (5.3 step 4)** clears the connected flag, the master flags, the
    target and every SLAVE state. The LED bytes and versions are kept, because the step does
    not list them.
12. **Registration check (9.4).** Environment variables in the task's `<Command>` are expanded
    before the full-path comparison.
13. **PC A bootloader menu items** send MASTER_TO_BOOT or SLAVE_TO_BOOT_FWD [n] at once. They
    ask no confirmation and write no diag line, because 4.2 lists neither.
14. **Hook thread stop.** Besides the 500 ms watchdog tick, the hook thread is woken with a
    private thread message, so stopping and "reinstall requested" take effect at once.
15. **The `UsbKmHost.ini` comment wording** is new text. 08 section 2 leaves the wording free.
16. **Test location and the loop-test path (10 open point 4).**
    - The C# protocol test is in `host-windows/tests/csharp_proto_test/`.
    - The exe is built to `host-windows/bin/UsbKmHost.exe`. The end-to-end loop test must be
      pointed at that path, because the old build-output folder no longer exists.
17. **Spec 11 vs `gen_vectors.py`.** Every frame, payload and CRC-table byte that the C# test
    uses was found in the generator output, and every generator frame is in the test. The one
    exception is the two-frame host packet in 11 section 2. It is hand-written in the md only,
    as a concatenation of two generator frames.

## WP3 - application firmware, MASTER/SLAVE (firmware/)

1. **Pending flags instead of "time 0 = none" (05 open point 4, 06 open point 7).** MASTER_TO_BOOT,
   SLAVE_TO_BOOT / feature 0xB1 and the back-to-PC-A request each use a separate pending flag.
   All time comparisons are wrap-safe (`(uint32_t)(now - t) >= d`; the back-to-PC-A deadline
   uses a signed difference). Wire behaviour is unchanged.
2. **Repeated MASTER_TO_BOOT.** 05 section 7 does not say whether a second MASTER_TO_BOOT inside
   the 20 ms window reschedules. Chosen: the first schedule is kept (same rule as the SLAVE,
   06 section 6).
3. **1 ms tick skipping.** The 1 ms tasks run once per observed change of the millisecond
   counter, with the current value. If the main loop is held up for more than 1 ms (for
   example the MASTER's 10 ms busy-wait right before the bootloader reset), the skipped
   milliseconds are not replayed. The only rule that looks at single values is the SLAVE's
   `now % 50 == 0` back-to-PC-A repeat; a skipped boundary drops one repeat, which the 300 ms
   window absorbs.
4. **Button start state (05 section 11).** The debounce state of each MASTER button starts as
   "released". A button that is already held at power-up therefore acts once, 20 ms after the
   main loop starts.
5. **Suspend flag when several bus events are seen in one poll (06 section 7.5).** If ISTR.SUSP
   is set and ISTR.WKUP is not, the flag is set (the suspend came after the last SOF). Otherwise
   WKUP or SOF clears it.
6. **Standard request details.**
   - MASTER GET_DESCRIPTOR answers types 1, 2, 3, 15 regardless of the recipient bits (as the
     bootloader table in 03 section 2.4). SLAVE: interface-recipient handling only for
     bmRequestType 0x81 (06 section 7.3); types 1, 2, 3 only with recipient device; everything
     else STALLs.
   - CLEAR_FEATURE(ENDPOINT_HALT) uses the endpoint number `wIndex & 0x0F` (direction bit
     ignored). With any other feature/recipient, or while not configured, it is acked with no
     effect.
   - At every SETUP both EP0 directions are set to NAK before dispatch; the status OUT of an IN
     transfer is armed after the last IN packet has completed (03 section 2.3).
   - Endpoint (re)initialisation also clears the CTR bits of that endpoint.
7. **SLAVE mouse accumulators** saturate at the int32 limits instead of overflowing. Not
   reachable in practice (needs about 65 000 merged maximum reports).
8. **Approved improvements implemented:** boot-protocol mouse carries the remainder beyond
   +-127 into the next report (06 section 2.5 intended behaviour, 11 section 7 checked by the
   host test); the MS OS 2.0 set is a constant table (bytes equal 07 section 4, checked by
   `firmware/scripts/check_descriptors.py`).
9. **Vector table and stack.** The table has 16 core entries plus 43 external IRQs (through
   USBWakeUp, IRQ 42). No fixed stack size is defined; the linker script asserts that at least
   2 KB stay free between the end of .bss and the initial SP 0x20005000.
10. **Clock routine.** Same register values as 03 section 1. One defensive step was added: if
    SYSCLK is not HSI at entry (never after a reset), it switches back to HSI and stops the PLL
    before reprogramming it.
11. **Version word.** The firmware reports 0x0400 ("4.00", include/version.h). The sample frames
    in 11 sections 2/3/5 that contain a version field were generated with 0x0301 and differ in
    those bytes and the CRC; the host test checks the status-record builder with 0x0301.
12. **Build make targets (10 section 7).** `firmware/Makefile` has `dfu`, `dfu-master` and
    `dfu-slave`, which run `<DFU tool> write build/firmware.bin --serial <sn>`. The tool path
    (`DFU_TOOL`) and the serials (`SERIAL`, `MASTER_SERIAL`, `SLAVE_SERIAL`) must be given on
    the command line; the targets stop with a message if one is missing. No board serial is
    stored in the release tree, so the old fixed per-board serials are deliberately not
    reproduced.

## WP1 - shared headers and protocol test (include/, tests/c_proto_test/)
(Restored after a concurrent overwrite of this file.)
1. Version word: the firmware reports 0x0400, while the samples in spec 11 were generated with 0x0301. New frames that carry a version differ from the samples only in the version bytes and the CRC.
2. Flash end: clone chips can report 128 KB, but the application is linked for 56 KB. `flash_layout.h` offers the register-based rule (`km_flash_end_from_kb`) and a capped variant (`km_app_area_end`, upper limit 0x08010000). The capped variant is used for the DFU range and the application validity test.
3. Oversized payloads: spec 04 says the sender truncates a payload longer than 16 bytes, while `gen_vectors.py` raises an error. The encoder follows the spec and truncates.
4. Record names: the spec has no names for the 16-byte status record and the 4-byte slave report payload; the headers use only the spec's own terms.
5. PB13 wait: the spec gives a 4000-iteration busy loop. The real delay depends on the compiler, so implementations must make sure it lasts at least 1 ms at 8 MHz.
6. JTAG pins: the spec does not say whether to free them with SWJ_CFG. No assigned pin uses them, so SWJ_CFG stays at its reset value.
7. UART wiring: the spec gives no cable length or electrical limits; `docs/hardware.md` states only what the spec says.

## WP8 - rework after verification (whole tree)

1. **Program names.** The Windows program is `UsbKmHost` everywhere: `UsbKmHost.exe`,
   `UsbKmHost.ini` (+ `.example`), `UsbKmHost.log`, `UsbKmHost-diag.log` (+ `.old`), mutex
   `UsbKmHost.SingleInstance`, scheduled task `UsbKmHost`, Run value `UsbKmHost`, task
   description `USB-KM: UsbKmHost tray program`, temporary task file `UsbKmHost-task.xml`,
   message-box and balloon titles. The Linux program is `usbkmhost`: binary, settings directory
   `~/.config/usbkmhost/` with `usbkmhost.ini`, `usbkmhost.lock` and `usbkmhost-diag.log`,
   autostart entry `usbkmhost.desktop` (Name `UsbKmHost (USB-KM)`), notification title and
   notify-send application name `UsbKmHost`. The udev rule is installed as
   `/etc/udev/rules.d/99-usb-km.rules`. Specs 08 and 09 were renamed to
   `08-usbkmhost-windows.md` and `09-usbkmhost-linux.md` and updated. All other behaviour,
   texts, timings and log formats are unchanged.
   **Open item:** a logon task, Run value, autostart entry, settings directory or udev rule
   that an earlier program version created under its earlier name is not migrated or removed.
   Remove it by hand when switching to this version.
2. **USB manufacturer string** (string index 1) is `USB-KM Project` for the bootloader, MASTER
   and SLAVE: `1E 03` + 14 UTF-16LE characters = 30 bytes (07 section 7, 01 section 2). Nothing
   else depends on its length: the bootloader serves its tables by `sizeof`, the application
   string limit (31 characters) still holds, and the serial string is a separate buffer.
   bcdDevice stays 0x0100 because the MS OS 2.0 descriptor sets did not change.
3. **Bug fixes from the verification.**
   - Linux daemon: when the SLAVE disappears while PC A controls this PC, `selected` falls back
     to 0, so it logs `this PC is local` and notifies `이 PC의 입력으로 돌아왔습니다.` (09 section
     5.2 step 3). The MASTER link state keeps its last value while the SLAVE is absent, so a
     re-plug with an unchanged link neither logs nor notifies the link state again.
   - Windows: closing the MASTER connection when it was never opened (or is already closed)
     writes no `MASTER disconnected:` line and raises no status event.
   - Windows: after a successful `/install` the per-user Run value is removed through the
     normal path, which writes `autostart user Run: False` (08 section 9.3).
4. **Clean-room identifier rework.** Functions, variables, macros, types, classes and source
   files whose names were shared with the earlier implementation were renamed (for example the
   USB engines, UART driver, Linux commands and SLAVE access, the Windows log, link, hook,
   key-table and autostart classes). Some code was also restructured without changing what it
   does: the EP0 zero-length-packet decision is now taken per packet (same packets on the
   wire), the MASTER button debounce, the modifier tracking of the Windows hook, the Linux
   argument dispatch and ini parsing. The shared macros `KM_LINK_BAUD`, `KM_LINK_SILENCE_MS`,
   `KM_KEY_SETTLE_MS` and `km_frame_crc()` replace the earlier names; values are unchanged.
5. **USB IDs in one place per program.** Firmware and bootloader use `include/usb_ids.h`. The
   Windows program spells the VID/PIDs only in `UsbIds` (`DeviceScan.cs`); the Linux program
   only in `src/slave.h`, from which the numbers and the sysfs/uevent texts are derived. The
   udev rule repeats them because it is a separate file read by udev, and the test programs
   repeat them as test data.
6. **Icon and file properties.** `UsbKmHost.exe` carries the icon `res/UsbKmHost.ico`
   (original artwork, MIT, generated by `scripts/make_icon.ps1`) and file properties from
   `src/AssemblyInfo.cs` (title `UsbKmHost`, product `USB-KM`, version 4.0.0.0). The icon file
   is not PNG-only: frames below 256 px are 32-bit bitmaps, because the .NET Framework icon
   loader cannot read PNG data in small frames.
7. **Build.** `TOOLCHAIN` means the full tool prefix (`<dir>/arm-none-eabi-`) in both the
   bootloader and the firmware Makefile, and both use `PYTHON ?= python3` with `-I`. The
   bootloader image is now 4172 bytes (still pages 0..4, WP2 item 7).

## WP9 - second clean-room pass (whole tree)

1. **More renames, no behaviour change.** Remaining project abbreviations were renamed (for
   example the HID-queue keyboard array, interface/endpoint/ISTR locals, the Linux modifier mask,
   the C# process-start and drawing locals) and the HIDP_CAPS count fields got descriptive
   names (the struct layout is unchanged). Register-field and USB/Win32 names in comments were
   replaced by plain words.
2. **Linux build without the GNU feature macro.** `-std=gnu11` already provides the default
   glibc feature set; the build has no warnings. The kernel's EVIOCGID id structure and the
   HIDIOCGRDESC argument structure are no longer named: EVIOCGID fills a four-element
   `unsigned short` array (bus, vendor, product, version) and HIDIOCGRDESC a local buffer with
   the same layout (32-bit length, then the descriptor). The evdev event structure is still
   used as declared by the kernel headers; it is the evdev ABI.
3. **Restructured code paths (same results):** EP0 handler helpers and fault handlers, the frame
   encoder (CRC computed over the copied header and payload), the C# frame builders
   (`PutLe16`), keyboard report state, hook-side local key/button tracking, MASTER channel
   locking, pipe-read error handling and handle release, raw-input echo parsing, WinForms timer
   creation (`UiTimer.Every`), single-instance wait, Linux keyboard/hidraw/sysfs scans, event
   drain, feature-report access, ini parsing, log rotation, notification spawn, signal set-up
   and lock file. Verified by all host tests, the WP7 cross-checks and the old-vs-new
   descriptor comparison.
4. **Spec 11 wording.** The COUNTn_RX row now reads "32-byte blocks, block count field 1"
   instead of naming the register fields; the value 0x8400 is unchanged and `gen_vectors.py`
   prints the same text.

