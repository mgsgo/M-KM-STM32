# host-windows - UsbKmHost.exe

Windows tray program for the USB-KM keyboard/mouse sharer. The same exe runs on every PC and
picks its role from the board attached to that PC:

- **PC A role**: a MASTER board is attached. UsbKmHost captures the local keyboard and mouse with
  low-level hooks and sends them to the MASTER, which forwards them to the selected SLAVE.
- **SLAVE PC role**: a SLAVE board is attached. UsbKmHost shows whether PC A controls this PC and can
  ask for control to go back to PC A. It is optional; the SLAVE works without it.
- **Waiting role**: no board is attached yet. UsbKmHost checks every 2 s.

The behaviour is specified in `docs/spec/08-usbkmhost-windows.md`. The wire protocol is in
`docs/spec/04-wire-protocol.md`.

## Build

Requirements: Windows 10/11 x64. Nothing else needs to be installed. The build uses the C#
compiler and .NET Framework 4.8 that ship with Windows
(`%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe`).

```
host-windows\build.cmd
```

The script works from any current directory and writes `host-windows\bin\UsbKmHost.exe`. It
compiles with `/warn:4`, and the build has no warnings. The exe gets the program icon
`res\UsbKmHost.ico` (`/win32icon`) and the file properties from `src\AssemblyInfo.cs`
(product `USB-KM`, file version 4.0.0.0).

## Icon

`res\UsbKmHost.ico` is original artwork made for this project and is MIT licensed like the rest
of the repository. Its source is the script `scripts\make_icon.ps1`, which draws it with
System.Drawing (Windows PowerShell 5.1, nothing to install). To change the icon, edit the script
and run it again:

```
powershell -NoProfile -ExecutionPolicy Bypass -File host-windows\scripts\make_icon.ps1
```

The 256 px frame is PNG-compressed; the 16 to 64 px frames are 32-bit bitmaps with alpha, because
the .NET Framework icon loader cannot read PNG data in small frames.

## Protocol self-test

```
host-windows\tests\csharp_proto_test\build_and_run.cmd
```

This builds and runs a small console program. It checks the C# protocol code against the
vectors in `docs/spec/11-test-vectors.md`:

- CRC-8 and its table;
- every frame;
- status record decoding and the verbose status line;
- parser resync cases;
- key mapping samples;
- the keyboard report sequence;
- mouse clamping and remainder carry;
- hotkey parsing.

It needs no board.

## Files next to UsbKmHost.exe

| File | Purpose |
|---|---|
| `UsbKmHost.ini` | Settings: `Hotkey=`, `Role=auto\|host\|slave`. It is created with defaults on first start. `UsbKmHost.ini.example` shows the same settings (it has two extra licence comment lines at the top). |
| `UsbKmHost-diag.log` | Always-on diagnostic log: lifecycle, role, connection, target, hook, session and power events. It never holds key or mouse content. When it grows past 512 KiB at start-up, it is moved to `UsbKmHost-diag.log.old`. |
| `UsbKmHost.log` | Verbose log, written only with `/log`. It holds every diag line plus TX frames, status lines and loop-test echo lines. It **does** hold key and mouse content, so use it for testing only. |

## Command-line switches

Each switch can start with `/` or `-`. Case does not matter.

| Switch | Effect |
|---|---|
| `/log` | Write the verbose log `UsbKmHost.log`. |
| `/looptest` | Force the PC A role. Forward only injected (SendInput) input, for the end-to-end loop test. |
| `/autostart` | Used by the logon entries. If another instance is running, exit silently. |
| `/install [DOMAIN\user]` | Create the scheduled task `UsbKmHost`. Needs administrator rights. The tray menu item "로그인 시 자동 시작 등록 (관리자)" starts this elevated. |
| `/uninstall` | Delete the scheduled task. |

There is no separate install script on Windows. Registering for start at logon is built into
the exe (`/install`, the PC A tray menu, and the SLAVE PC tray menu "로그인 시 자동 시작"). Copy
`UsbKmHost.exe` to a folder you can write to, start it, and use the tray menu.

## Source layout (`src\`)

| File | Content |
|---|---|
| `UsbKmHostApp.cs` | Entry point, single-instance mutex, role loop |
| `AssemblyInfo.cs` | File properties of the exe (title, product, version, copyright) |
| `Settings.cs` | Switches, paths, `UsbKmHost.ini` |
| `DiagLog.cs` | Asynchronous diag/verbose log writer |
| `WireProtocol.cs` | CRC-8, frame writer, stream parser, status record |
| `ScanTable.cs` | Scan code to HID usage tables |
| `KeyboardReport.cs` | Keyboard and consumer report state |
| `MouseAccumulator.cs` | Mouse motion/scroll accumulation with clamping |
| `HotkeySpec.cs` | Hotkey text parsing |
| `MasterChannel.cs` | WinUSB link worker (sender and reader threads) |
| `HookInput.cs` | Low-level hooks on their own thread, with a watchdog |
| `EchoLogger.cs` | Raw-input echo logger for the loop test |
| `SlaveHid.cs` | SLAVE vendor HID feature report access |
| `DeviceScan.cs` | SetupAPI device-interface enumeration; `UsbIds`, the only place the VID/PIDs are written |
| `LogonStart.cs` | Scheduled task and per-user Run entry |
| `TrayIconSet.cs` | Tray icon drawing, tooltip truncation, UI-thread dispatcher |
| `RoleBase.cs`, `PcARole.cs`, `SlavePcRole.cs`, `WaitingRole.cs` | The three tray roles |
| `WinApi.cs` | P/Invoke declarations |

## Notes

- The MASTER protocol test tool needs exclusive access to the MASTER. Quit UsbKmHost before you use
  it.
- The end-to-end loop test from the old repository expects the exe under its earlier name and
  build-output path. Point it at `host-windows\bin\UsbKmHost.exe`. See `docs/spec/_gaps.md`.
- The scheduled task, the per-user Run value, the mutex and the file names all use the name
  `UsbKmHost`. A logon entry that an earlier program version created under a different name is
  not touched by `/uninstall` or the tray menu; remove it by hand (Task Scheduler, or
  `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`) so that only one copy starts.
