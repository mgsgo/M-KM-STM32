# 08 - Windows host program (UsbKmHost.exe)

A single tray program runs on every Windows PC:
- target platform: Windows 10/11 x64;
- the old build used the C# compiler and .NET Framework 4.8 that ship with Windows, as a
  WinForms app (`/target:winexe /platform:x64`);
- application manifest: `asInvoker`, per-monitor DPI aware (`true/pm`), Windows 10
  compatibility GUID; the process also calls SetProcessDPIAware.

User-visible Korean strings are quoted below as data and must be reproduced exactly.

## 1. Process start

1. Determine the exe directory. All files live there (UsbKmHost.ini, UsbKmHost-diag.log,
   UsbKmHost-diag.log.old, UsbKmHost.log).
2. Arguments are matched case-insensitively after stripping leading `/` or `-` characters.
   `log` anywhere in the arguments enables the verbose log.
3. Start the logger (section 11). Install an unhandled-exception handler that writes the diag
   line `CRASH (unhandled): <exception text>` and flushes.
4. Write the diag line `---- UsbKmHost start pid=<pid> session=<session id> elevated=<True|False> args=<args joined by space>`.
   "elevated" means a member of the Administrators role.
5. If the **first** argument is `install` or `uninstall`, run the autostart command (section 9),
   set the process exit code to its result and exit. No mutex is taken in this case.
6. Single instance: open the named mutex `UsbKmHost.SingleInstance` and wait up to 5000 ms to
   own it. An abandoned mutex counts as owned.
   - If it is not owned:
     - write the diag line `another instance is running - exit`;
     - unless `autostart` is among the arguments, show a message box (title `UsbKmHost`,
       information icon, OK, default-desktop-only) with:
       `UsbKmHost가 이미 실행 중입니다.\n트레이 아이콘 메뉴에서 종료한 뒤 다시 실행하세요.`;
     - exit.
7. Enable visual styles and load the settings (section 2).
8. Choose the role:
   - `looptest` among the arguments, or `Role=host`: PC A role.
   - Else `Role=slave`: SLAVE PC role.
   - Else **auto**: PC A if a MASTER is present; else SLAVE PC if a SLAVE is present; else the
     waiting role.
   Detection (section 10):
   - "MASTER present" = at least one present device interface of the MASTER GUID.
   - "SLAVE present" = at least one present HID interface whose path, lower-cased, contains
     `vid_1209&pid_0003`.
9. Run the role's message loop. When a role asks for a role switch, start the next role in the
   same process. Otherwise leave the loop.
10. On a fatal exception: write the diag line `fatal: <exception>`, flush, and show a message box
    `UsbKmHost 오류: <message>` (title `UsbKmHost`).
11. Release the mutex. Write the diag line `---- UsbKmHost end pid=<pid>` and flush.

## 2. Settings file UsbKmHost.ini

- Location: next to the exe.
- If it is missing, create it (CRLF line ends, UTF-8 without BOM) with these lines, in order:
  1. `;` comment lines, written in Korean (wording free). They say:
     - a restart is needed after changes;
     - the hotkey syntax is Ctrl / Alt / Shift / Win plus a key name;
     - in the PC A role each press steps PC A -> SLAVE1 -> SLAVE2 -> SLAVE3 -> PC A, ready
       SLAVEs only;
     - in the SLAVE PC role it means "back to PC A" from that PC's own keyboard.
  2. `Hotkey=Ctrl+Alt+F12`
  3. `;` comment lines in Korean explaining `auto` (role from the attached board), `host` and
     `slave`.
  4. `Role=auto`
- Parsing:
  - trim each line;
  - skip lines that start with `;`;
  - `Hotkey=` (prefix, case-insensitive): the value is the trimmed rest;
  - `Role=` (prefix, case-insensitive): the value is trimmed and lower-cased;
  - the last occurrence wins;
  - errors are logged as `config error: <message>`.
- Defaults: Hotkey `Ctrl+Alt+F12`, Role `auto`. Changes take effect after a restart.
- "Open settings" menu items start `notepad.exe "<ini path>"`.

## 3. Tray icons

Icons are 16x16, drawn at run time:
- PC A and waiting roles: a filled circle (ellipse 0,0,15,15);
- SLAVE PC role: a filled square (1,1,14,14);
- each with one white bold character centred, "Segoe UI" 8 px, anti-aliased.

| Role | State | Colour | Text |
|---|---|---|---|
| PC A | MASTER not connected | Gray | `-` |
| PC A | target PC A | SeaGreen | `A` |
| PC A | target SLAVE n | RoyalBlue | `1` / `2` / `3` |
| SLAVE PC | no SLAVE | Gray (square) | `-` |
| SLAVE PC | SLAVE without MASTER link | DarkOrange (square) | `!` |
| SLAVE PC | this PC uses its own input | SeaGreen (square) | `B` |
| SLAVE PC | PC A controls this PC | RoyalBlue (square) | `A` |
| waiting | no board | Gray (circle) | `?` |

Colours are the .NET named colours: Gray #808080, SeaGreen #2E8B57, RoyalBlue #4169E1,
DarkOrange #FF8C00. Tooltip text is limited to 63 characters (truncate).

## 4. PC A role

### 4.1 Construction order (this order fixes a start-up race; keep it)

1. Write the diag line `role: PC A` (+ ` (auto)` when the role was auto-detected). With
   `/looptest`, also write the diag line `looptest mode`.
2. Get a UI synchronization context that is **guaranteed to marshal to the UI thread** (a
   WinForms context). Without one, posted callbacks would run on the thread pool, which caused
   a crash in the old program.
3. Create the icons.
4. Start the MASTER link worker (section 5). Its threads start at once.
5. Start input capture (section 6), and set its loop-test flag.
6. Parse the hotkey (4.3). On an error, write the diag line `hotkey error: <message>` and keep
   the default.
7. With both `/looptest` and `/log`, start the loop-test echo logger (section 6.6).
8. Build the tray menu (4.2), hook up the tray double-click to "step", and show the tray icon.
9. **Only now** subscribe to hotkey events (each posts "step" to the UI thread) and to
   link-status events (each posts the status handler, 4.5, to the UI thread).
10. Post one status-handler call with the link's *current* status. The link worker may have
    received its first status record before the subscription existed. Status events fire only on
    a change, so without this resync the first state would never reach the UI.
11. Start a 1000 ms UI timer for the periodic check (4.6). Subscribe to session-switch,
    power-mode and session-ending events. Run the periodic check once and update the UI.
12. Unless in loop-test mode, check the autostart registration in the background (section 9.4).
    Write the diag line `autostart: ok` or `autostart: <reason>`. If it is not ok, show a
    5000 ms warning balloon:
    - title `로그인 시 자동 시작 확인 필요`
    - text `자동 시작이 이 UsbKmHost.exe로 올바르게 등록되어 있지 않습니다 (<reason>).\n트레이 메뉴 > 로그인 시 자동 시작 등록`

### 4.2 Tray menu (top to bottom)

| Item | Action |
|---|---|
| status line (disabled) | text from 4.7 |
| `다음 대상으로 전환  (<hotkey text>)` | step to the next target (4.4) |
| `PC A`, `SLAVE1`, `SLAVE2`, `SLAVE3` | request that target (4.4); checked = current target; enabled = PC A always, SLAVE n only when connected and SLAVE n is ready |
| separator | |
| `부트로더 진입 (펌웨어 업데이트)` submenu: `MASTER` | send MASTER_TO_BOOT |
| submenu: `SLAVE1 (연결된 PC에서 업데이트)` .. `SLAVE3 (...)` | send SLAVE_TO_BOOT_FWD [n] |
| separator | |
| `설정 파일 열기` | open the ini in notepad |
| `로그인 시 자동 시작 등록 (관리자)` | elevated install (9.2) |
| `종료` | exit the role (4.9) |

A double-click on the tray icon steps to the next target.

### 4.3 Hotkey parsing (PC A role)

- Split the text on `+` and trim each part.
- Lower-cased `ctrl` or `control` = Ctrl, `alt` = Alt, `shift` = Shift, `win` = Win.
- Any other part is parsed as a .NET `System.Windows.Forms.Keys` enum name (case-insensitive),
  for example `F12`, `Pause`, `Scroll`, `D1`, `Oem3`. Its numeric value is the Windows
  virtual-key code.
- If no key part was found, keep the previous setting. A part that is not a valid name raises an
  error, which is logged; the default `Ctrl+Alt+F12` stays active.
- On success, write the diag line `hotkey <text>`. The hotkey text is shown in the menu.
- Default: VK_F12 (0x7B) with Ctrl and Alt required, Shift and Win required to be **up**.

### 4.4 Switching

Name(t) = `PC A` for 0, `SLAVE<n>` for n.

**Refusal text for SLAVE n** (first match):
1. not connected: `MASTER가 연결되어 있지 않습니다.`
2. SLAVE n not heard: `SLAVE<n>와 연결되어 있지 않습니다 (UART).`
3. SLAVE n not enumerated: `SLAVE<n>가 PC에 USB로 연결되어 있지 않습니다.`
4. a SLAVE is plugged into this PC and not in loop-test mode:
   `SLAVE가 이 PC에 연결되어 있습니다. 제어할 PC에 연결하세요.` (prevents an input loop)
5. otherwise: no block.

"Connected", "heard" and "enumerated" come from the last status record:
- connected = a status record is being received;
- heard = state bit 0x80;
- enumerated = state bit 0x01.

**Step to the next target** (hotkey, double-click):
1. Refresh "SLAVE on this PC".
2. For n = current target + 1 .. 3: if n has no refusal text, request n and stop.
3. Else, if the current target != 0, request 0.
4. Else write the diag line `switch refused: <reason of SLAVE1>` and show a 2000 ms warning
   balloon. Title: `전환할 SLAVE 없음`. Text: the reason, or `준비된 SLAVE가 없습니다.` if none.

**Ask for target t**:
- t = 0: adopt 0 locally at once (take input back immediately), then send TARGET_SET [0].
- t > 0:
  - refresh "SLAVE on this PC";
  - if blocked: write the diag line `switch refused: <reason>` and show a 2000 ms warning
    balloon titled `<Name(t)>(으)로 전환할 수 없음` with the reason;
  - otherwise write the diag line `request <Name(t)>` and send TARGET_SET [t].
  - The capture state does not change until the MASTER confirms in a status record.

**Adopt target t** (make the program act on t):
1. If t > 0 and SLAVE t is blocked:
   - write the diag line `target <Name(t)> refused: <reason>`;
   - send TARGET_SET [0];
   - show a 2000 ms warning balloon titled `PC A 유지` with the reason;
   - continue with t = 0.
2. If t equals the current target, stop here.
3. t = 0: capture goes local. Otherwise, if capture is already remote, re-aim (6.2); else capture
   goes remote.
4. Store t. Write the diag line `target -> <Name(t)>`. Update the UI.

### 4.5 Status handler (UI thread)

1. Store the record as "last".
2. With `/log`, write the verbose line:
   `status: conn=<True|False> target=<t> button=<True|False> refused=<True|False>`
   followed, for n = 1..3, by ` | slave<n> link=<True|False> usb=<True|False> leds=0x<LL>`.
   LL is two upper-case hex digits.
3. If not connected: forget the reported target (-1) and adopt 0.
4. Else, if the record's target differs from the reported target:
   - remember the previously adopted target as "from" and store the reported target;
   - if M_BY_SLAVE_PC is set, the record's target is 0 and from != 0:
     - write the diag line `<Name(from)> PC asked for PC A`;
     - show a 1500 ms info balloon titled `PC A로 복귀` with text `<Name(from)> PC에서 요청`;
   - refresh "SLAVE on this PC" and adopt the record's target;
   - if M_BY_BUTTON is set and the adopted target now equals the record's target: show a
     1500 ms info balloon titled `MASTER 버튼` with text `<Name> 제어`.
5. On the rising edge of M_REJECTED: show a 2000 ms warning balloon titled `전환 거부` with text
   `선택한 SLAVE가 준비되지 않았습니다 (MASTER).`
6. Update the UI.

### 4.6 Periodic check (every 1 s)

1. **Resync**: read the link's current status. If its connected flag differs from "last", write
   the diag line `status resync: link connected=<True|False>` and run the status handler with it.
2. Query "SLAVE on this PC". If it changed:
   - write the diag line `SLAVE on this PC: <True|False>`;
   - if the target != 0, it is now true and not in loop-test mode: request 0;
   - update the UI.
   Otherwise, if not connected, update the UI (so the reason text stays current).
3. **Role auto-switch**: count the seconds in which all of these hold:
   - the role was auto-detected and not in loop-test mode;
   - not connected;
   - a SLAVE is on this PC;
   - the link's open-failure text is empty (meaning "MASTER not present", not "MASTER busy").
   When the count reaches **5**: write the diag line
   `no MASTER, SLAVE on this PC - switching to SLAVE PC role` and switch the role to SLAVE PC.
   Any tick where a condition fails resets the count.

### 4.7 UI text

- Not connected: icon Gray `-`. State: if the open-failure text starts with `in use` then
  `MASTER 사용 중 (다른 UsbKmHost/세션)`, else `MASTER 연결 안 됨`.
- Target 0: icon `A`, state `PC A 사용 중`.
- Target n: icon `n`, state `<Name(n)> 제어 중`.
- When connected, append a per-SLAVE summary: ` | S1 <x>, S2 <x>, S3 <x>`. x is `끊김` (not
  heard), `USB없음` (heard but not enumerated) or `정상`.
- Status line text = state + summary.
- Tooltip = `UsbKmHost (PC A): ` + state + summary, truncated to 63 characters.

### 4.8 Session and power events (handled on the UI thread)

- Every session-switch event writes the diag line `session: <Reason>`, using the .NET
  SessionSwitchReason names.
  - SessionLock, SessionLogoff, ConsoleDisconnect, RemoteDisconnect: pause the hook watchdog;
    if the target != 0, request 0.
  - SessionUnlock, SessionLogon, ConsoleConnect, RemoteConnect: un-pause; ask for a hook
    reinstall.
- Every power-mode event writes the diag line `power: <Mode>`.
  - Suspend with target != 0: request 0.
  - Resume: ask for a hook reinstall.
- Session ending writes the diag line `session ending: <Reason>` and flushes the log.

### 4.9 Exit (menu `종료` or role switch)

Do these in order:
1. Write the diag line `PC A role end`.
2. Stop the timer and unsubscribe the system events.
3. If the target != 0, send TARGET_SET [0].
4. Stop input capture: if remote, go local first (which also sends ALL_UP).
5. Stop the link worker.
6. Stop the echo logger. Hide and dispose the tray icon.

## 5. MASTER link worker

The worker has three parts:
- producer methods, called from the hook thread or the UI thread, which must return quickly;
- a **sender thread**;
- a **reader thread** per connection.

Both threads are background threads.

### 5.1 Producer side (under one lock)

- **queue frame**:
  - With `/log`, write the verbose line `TX ` + the frame bytes from TYPE through the last
    payload byte (START and CRC excluded), as upper-case hex pairs joined by `-`. Example:
    `TX 13-01-01`.
  - Flush pending mouse motion into the queue first, so ordering is kept.
  - Enqueue the frame and wake the sender.
- **add motion(dx, dy)**: add to the pending dx/dy; mark pending; wake.
- **add scroll(w, p)**: add to the pending wheel/pan; mark pending; wake.
- **set buttons(b)**:
  - flush pending motion (it carries the *old* buttons);
  - set buttons = b and mark pending;
  - flush again, which emits a frame with the new buttons;
  - wake.
- **reset and release**:
  - clear the frame queue;
  - clear the pending mouse state, including buttons = 0 and all accumulators;
  - enqueue ALL_UP;
  - wake.
- **motion flush**: while pending:
  - dx' = clamp(dx, +-32767), dy' = clamp(dy, +-32767), w' = clamp(w, +-127), p' = clamp(p, +-127);
  - enqueue MOUSE_REPORT [buttons, dx', dy', w', p'];
  - with `/log`, write the verbose line `TX MOUSE b=<b> dx=<dx'> dy=<dy'> w=<w'> p=<p'>`
    (decimal);
  - subtract the sent values; pending = any remainder != 0.

### 5.2 Opening the MASTER (sender thread only)

1. Enumerate the present device interfaces of the MASTER GUID. If there are none: open-failure text =
   "" (meaning not present). Fail.
2. Open the first path with CreateFile:
   - access GENERIC_READ | GENERIC_WRITE;
   - share READ | WRITE;
   - OPEN_EXISTING;
   - FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED.
   On failure the open-failure text is:
   - Win32 error 5: `in use by another process/session (error 5)`;
   - otherwise: `CreateFile error <n>`.
3. WinUsb_Initialize. On failure: `WinUsb_Initialize error <n>`; close the file.
4. Pipe policy PIPE_TRANSFER_TIMEOUT (policy 0x03, 4-byte value):
   - IN pipe 0x82 = **200 ms**;
   - OUT pipe 0x01 = **500 ms**.
5. **Reset the pipes**: WinUsb_ResetPipe(0x01), WinUsb_ResetPipe(0x82), then
   WinUsb_FlushPipe(0x82). This brings the data toggles on both sides back to DATA0 and drops a
   stale status packet, however the previous owner left them. The device must implement
   CLEAR_FEATURE(ENDPOINT_HALT) accordingly (05 section 10.3).
6. Board serial = the part of the device path between the 2nd and 3rd `#`, upper-cased. It is ""
   if that part cannot be found.
7. Mark connected:
   - last-receive time = now; clear "read failed"; open-failure text = "";
   - write the diag line `MASTER connected, SN <serial>`;
   - start the reader thread.
8. When the open-failure text changes, write the diag line `MASTER open: <error or "not present">`.
   It is written only on a change.

### 5.3 Closing (reason text)

1. Mark not connected.
2. WinUsb_AbortPipe on both pipes, then wait up to 1000 ms for the reader to end. On timeout,
   write the diag line `reader thread did not stop`.
3. WinUsb_Free and close the file.
4. Reset the status: not connected, master flags 0, target 0, every SLAVE state 0.
5. Write the diag line `MASTER disconnected: <reason>` and raise a status event.

### 5.4 Sender loop

Repeat while running:
1. If connected and the reader reported a failure: close with reason `read failed`.
   Else if connected and now - last-receive > **2000 ms**: close with reason
   `no status from MASTER for 2000 ms`.
2. If not connected:
   - if now >= next retry: try to open; on failure, next retry = now + **1000 ms**;
   - if still not connected: clear the frame queue and the mouse-pending flag, wait up to
     **200 ms** for a wake-up, and restart the loop.
3. Build one USB packet of up to **64 bytes**:
   - flush the mouse;
   - move whole frames from the queue while they fit;
   - if now >= next keep-alive and 4 more bytes fit: append STATUS_POLL and set next keep-alive
     = now + **100 ms**.
4. If the packet is empty: wait for a wake-up until the next keep-alive (at least 1 ms), then
   restart the loop.
5. WinUsb_WritePipe(0x01, packet) synchronously. On failure: close with reason
   `write failed, error <n>`. On success: count it.

### 5.5 Reader loop

Repeat while running and connected:
1. WinUsb_ReadPipe(0x82, 64 bytes).
2. Error 121 (semaphore timeout, from the 200 ms policy): continue.
3. Error 995 (aborted), or not connected any more: end quietly.
4. Any other error: write the diag line `read failed, error <n>`, set "read failed", wake the
   sender, end.
5. Feed the bytes to a stream parser (04 section 2). For each MASTER_REPORT with LEN >= 16:
   - set last-receive = now;
   - under the lock, compute "changed" = not yet connected, or the master flags, target, any
     SLAVE state or any SLAVE LED byte differ (version changes do not count);
   - store everything, including the versions, and set connected;
   - if changed, raise a status event with a copy of the status.
   All other frame types are ignored and do **not** refresh last-receive.

### 5.6 Shutdown

Stop running, wake the sender, wait up to 2000 ms for it (on timeout, write the diag line
`sender thread did not stop`), then close with reason `exit`.

## 6. Input capture

### 6.1 Hook thread

- Low-level hooks are installed on a dedicated STA thread with its own message loop:
  WH_KEYBOARD_LL (13) and WH_MOUSE_LL (14), module = the exe's module handle, thread id 0.
- Windows silently removes a low-level hook whose callback blocks for longer than
  LowLevelHooksTimeout (about 1 s). The hook thread must never do slow work. Dialogs, balloons
  and device enumeration run on the UI thread.
- Start-up:
  - if installing fails: error `SetWindowsHookEx failed: <err kbd>/<err mouse>`;
  - the creator waits up to 5000 ms for the thread to report ready; otherwise the error is
    `hook thread did not start`.
- Every callback invocation records "last hook time" = now, before anything else.
- A 500 ms timer on the hook thread works as a watchdog:
  - when stopping: leave the message loop, then unhook;
  - if a reinstall was requested, reinstall with reason `requested`;
  - else, if not paused and now - last hook install > 5000 ms: read the session's last-input tick
    (GetLastInputInfo). If last-input - last-hook-time > 1000 ms and now - last-input > 300 ms,
    reinstall with reason `hooks missed input for <ms> ms`;
  - reinstall = unhook both, install both. Write the diag line `hooks reinstalled (<reason>)`,
    or on failure `hook reinstall failed (<reason>): <message>`. A failure restarts the 5 s
    hold-off.
  - A successful install sets both the last-hook and the last-reinstall times to now.
- "Paused" is set while the session is locked (4.8). Missing input is then expected.

### 6.2 Modes

- **local**: PC A uses its own input.
- **remote**: input is forwarded and blocked locally.

**Go remote / go local**, under the capture lock:
1. If the mode is unchanged, return.
2. Reset the report state: modifiers, key list, consumer usage, mouse buttons, wheel and pan
   remainders.
3. Call "reset and release" on the link.
4. Set the mode.

After the lock is released:
- when going remote and not in loop-test mode, move the cursor to the centre of the primary
  screen (SetCursorPos), so relative motion is not clipped at an edge;
- write the diag line `capture -> remote` or `capture -> local`.

**Re-aim** (remote, switching to a different SLAVE): reset the report state and call "reset and release".

### 6.3 Keyboard callback

1. Decode the event flags:
   - up = flags & 0x80;
   - injected = flags & 0x10;
   - extended = flags & 0x01.
2. Track the modifier keys by virtual-key code:

| Modifier | Keys (vk) |
|---|---|
| Ctrl | LCONTROL 0xA2, RCONTROL 0xA3 |
| Alt | LMENU 0xA4, RMENU 0xA5 |
| Shift | LSHIFT 0xA0, RSHIFT 0xA1 |
| Win | LWIN 0x5B, RWIN 0x5C |

3. **Hotkey**, in both modes. If vk == hotkey vk:
   - On a key-down where each of Ctrl/Alt/Shift/Win is down exactly when required (all four
     compared): set the "swallow release" mark, fire the hotkey event, and swallow the event
     (return non-zero). Auto-repeat key-downs fire it again (open point 2).
   - On a key-up while the "swallow release" mark is set: clear the mark and swallow the event.
   The hotkey key itself therefore never reaches either PC. The modifier keys do.
4. handled = remote and (not loop-test, or injected).
5. Not handled:
   - local mode: add vk to the "pressed locally" set on down, remove it on up;
   - remote mode in loop-test (non-injected): remove vk from that set on up;
   - pass the event on (CallNextHookEx).
6. Handled:
   - if this is an up event and vk is in the "pressed locally" set, remove it and **pass it on**,
     so PC A sees the release of a key pressed before switching;
   - otherwise map the key (section 7):
     - usage > 0: keyboard event (6.4);
     - usage < 0: consumer event with -usage;
     - usage 0: drop;
   - swallow the event.

### 6.4 Keyboard report building

- The program keeps:
  - modifiers (8 bits);
  - an ordered list of up to 6 pressed usages;
  - the current consumer usage.
- Usage 0x90 (LANG1) or 0x91 (LANG2): these keys have no break code. On key-down only:
  - send a report with the current modifiers and keys plus this usage in the next free slot;
  - immediately send a report without it.
  Key-up is ignored.
- Usages 0xE0..0xE7: set or clear modifier bit (usage - 0xE0).
- Other usages:
  - key-down: if already in the list, or the list already has 6 entries, ignore (no report);
    otherwise append;
  - key-up: remove.
- Send KBD_REPORT `[modifiers, 0, keys in list order, zero padding]` only if the modifiers or the
  list length changed.
- Consumer: value = usage on down, 0 on up. Send CONSUMER_REPORT only if the value differs from
  the current one, then store it.

### 6.5 Mouse callback

1. Decode the event:
   - injected = flags & 0x01;
   - button bit: L 0x01, R 0x02, M 0x04; X: 0x08 if the high word of mouseData is 1 (XBUTTON1),
     else 0x10;
   - down = one of the *BUTTONDOWN messages.
2. handled = the same rule as for the keyboard.
3. Not handled:
   - local mode: track the "buttons pressed locally" bits;
   - remote mode in loop-test: clear the bit on up;
   - pass the event on.
4. Handled, button-up of a locally pressed button: clear the bit and pass it on.
5. Handled, otherwise:
   - WM_MOUSEMOVE (0x200): read the current cursor position. delta = event point - cursor.
     If non-zero, call "add motion". The event is swallowed, so the cursor stays parked. The
     deltas are post-acceleration screen pixels.
   - WM_MOUSEWHEEL (0x20A): wheel remainder += (signed high word of mouseData). If remainder / 120
     (truncating toward zero) != 0, call "add scroll"(remainder / 120, 0) and keep
     remainder %= 120.
   - WM_MOUSEHWHEEL (0x20E): the same into the pan remainder, using "add scroll"(0, pan).
   - Button messages: update the button byte and call "set buttons".
   - Swallow the event.

### 6.6 Loop-test echo logger (`/looptest` with `/log`)

- Registers raw input for keyboard (usage page 1, usage 6) and mouse (page 1, usage 2) with
  RIDEV_INPUTSINK on a hidden window. On failure it writes the verbose line
  `RegisterRawInputDevices failed`.
- It handles only devices whose raw-input device name, upper-cased, contains `VID_1209&PID_0003`.
  The result is cached per device handle.
- Keyboard events produce the verbose line
  `ECHO KEY scan=<"E0 " if RI_KEY_E0><make code as 2 upper hex> vk=0x<vk 2 upper hex> <up|down>`.
  Example: `ECHO KEY scan=46 vk=0x91 down`.
- Mouse events produce the verbose line
  `ECHO MOUSE dx=<lLastX> dy=<lLastY> btnflags=0x<usButtonFlags hex> data=<signed usButtonData>`.

### 6.7 Loop-test mode (`/looptest`)

- Forces the PC A role.
- Only injected (SendInput) input is forwarded or blocked; real input passes through.
- A SLAVE on the same PC does not block switching.
- The cursor is not re-centred.
- The autostart check is skipped.
- The role never auto-switches.

## 7. Scan code to HID usage mapping

The input to the mapping is (vk, scan code, extended flag) from the keyboard hook. The output is
one of:
- a keyboard usage (> 0);
- a consumer usage, encoded as a negative number;
- 0 (ignore).

Mapping by physical key leaves the layout handling (Korean, Japanese, ...) to the target PC.

1. Fixed by vk, checked first:

| vk | Usage |
|---|---|
| VK_PAUSE 0x13 | 0x48 |
| VK_CANCEL 0x03 (Ctrl+Break) | 0x48 |
| VK_NUMLOCK 0x90 | 0x53 |
| VK_SNAPSHOT 0x2C | 0x46 |

2. Extended flag set:
   - scan 0x2A or 0x36 (fake shifts) map to 0;
   - else use the "extended keyboard" table;
   - else the "extended consumer" table (result negated);
   - else 0.
3. Extended flag clear: use the "plain" table, else 0.

### Plain table, E0 clear (108 entries; scan -> keyboard usage)

| scan | usage | scan | usage | scan | usage | scan | usage |
|---|---|---|---|---|---|---|---|
| 0x01 | 0x29 | 0x02 | 0x1E | 0x03 | 0x1F | 0x04 | 0x20 |
| 0x05 | 0x21 | 0x06 | 0x22 | 0x07 | 0x23 | 0x08 | 0x24 |
| 0x09 | 0x25 | 0x0A | 0x26 | 0x0B | 0x27 | 0x0C | 0x2D |
| 0x0D | 0x2E | 0x0E | 0x2A | 0x0F | 0x2B | 0x10 | 0x14 |
| 0x11 | 0x1A | 0x12 | 0x08 | 0x13 | 0x15 | 0x14 | 0x17 |
| 0x15 | 0x1C | 0x16 | 0x18 | 0x17 | 0x0C | 0x18 | 0x12 |
| 0x19 | 0x13 | 0x1A | 0x2F | 0x1B | 0x30 | 0x1C | 0x28 |
| 0x1D | 0xE0 | 0x1E | 0x04 | 0x1F | 0x16 | 0x20 | 0x07 |
| 0x21 | 0x09 | 0x22 | 0x0A | 0x23 | 0x0B | 0x24 | 0x0D |
| 0x25 | 0x0E | 0x26 | 0x0F | 0x27 | 0x33 | 0x28 | 0x34 |
| 0x29 | 0x35 | 0x2A | 0xE1 | 0x2B | 0x31 | 0x2C | 0x1D |
| 0x2D | 0x1B | 0x2E | 0x06 | 0x2F | 0x19 | 0x30 | 0x05 |
| 0x31 | 0x11 | 0x32 | 0x10 | 0x33 | 0x36 | 0x34 | 0x37 |
| 0x35 | 0x38 | 0x36 | 0xE5 | 0x37 | 0x55 | 0x38 | 0xE2 |
| 0x39 | 0x2C | 0x3A | 0x39 | 0x3B | 0x3A | 0x3C | 0x3B |
| 0x3D | 0x3C | 0x3E | 0x3D | 0x3F | 0x3E | 0x40 | 0x3F |
| 0x41 | 0x40 | 0x42 | 0x41 | 0x43 | 0x42 | 0x44 | 0x43 |
| 0x46 | 0x47 | 0x47 | 0x5F | 0x48 | 0x60 | 0x49 | 0x61 |
| 0x4A | 0x56 | 0x4B | 0x5C | 0x4C | 0x5D | 0x4D | 0x5E |
| 0x4E | 0x57 | 0x4F | 0x59 | 0x50 | 0x5A | 0x51 | 0x5B |
| 0x52 | 0x62 | 0x53 | 0x63 | 0x54 | 0x46 | 0x56 | 0x64 |
| 0x57 | 0x44 | 0x58 | 0x45 | 0x64 | 0x68 | 0x65 | 0x69 |
| 0x66 | 0x6A | 0x67 | 0x6B | 0x68 | 0x6C | 0x69 | 0x6D |
| 0x6A | 0x6E | 0x6B | 0x6F | 0x6C | 0x70 | 0x6D | 0x71 |
| 0x6E | 0x72 | 0x70 | 0x88 | 0x71 | 0x91 | 0x72 | 0x90 |
| 0x73 | 0x87 | 0x76 | 0x73 | 0x79 | 0x8A | 0x7B | 0x8B |
| 0x7D | 0x89 | 0x7E | 0x85 | 0xF1 | 0x91 | 0xF2 | 0x90 |

Not in the table: 0x45 (handled by the vk rules), 0x55, 0x59..0x63, 0x6F, 0x74, 0x75, 0x77,
0x78, 0x7A, 0x7C and others. These map to 0.

### Extended keyboard table, E0 set (24 entries; scan -> keyboard usage)

| scan | usage | scan | usage | scan | usage | scan | usage |
|---|---|---|---|---|---|---|---|
| 0x1C | 0x58 | 0x1D | 0xE4 | 0x35 | 0x54 | 0x37 | 0x46 |
| 0x38 | 0xE6 | 0x46 | 0x48 | 0x47 | 0x4A | 0x48 | 0x52 |
| 0x49 | 0x4B | 0x4B | 0x50 | 0x4D | 0x4F | 0x4F | 0x4D |
| 0x50 | 0x51 | 0x51 | 0x4E | 0x52 | 0x49 | 0x53 | 0x4C |
| 0x5B | 0xE3 | 0x5C | 0xE7 | 0x5D | 0x65 | 0x5E | 0x66 |
| 0x71 | 0x91 | 0x72 | 0x90 | 0xF1 | 0x91 | 0xF2 | 0x90 |

### Extended consumer table, E0 set (18 entries; scan -> consumer usage)

| scan | usage | scan | usage | scan | usage | scan | usage |
|---|---|---|---|---|---|---|---|
| 0x10 | 0x00B6 | 0x19 | 0x00B5 | 0x20 | 0x00E2 | 0x21 | 0x0192 |
| 0x22 | 0x00CD | 0x24 | 0x00B7 | 0x2E | 0x00EA | 0x30 | 0x00E9 |
| 0x32 | 0x0223 | 0x65 | 0x0221 | 0x66 | 0x022A | 0x67 | 0x0227 |
| 0x68 | 0x0226 | 0x69 | 0x0225 | 0x6A | 0x0224 | 0x6B | 0x0194 |
| 0x6C | 0x018A | 0x6D | 0x0183 |  |  |  |  |

The consumer usages correspond to: Scan Previous 0xB6, Scan Next 0xB5, Mute 0xE2,
AL Calculator 0x192, Play/Pause 0xCD, Stop 0xB7, Volume Down 0xEA, Volume Up 0xE9,
AC Home 0x223, AC Search 0x221, AC Bookmarks 0x22A, AC Refresh 0x227, AC Stop 0x226,
AC Forward 0x225, AC Back 0x224, AL Local Browser 0x194, AL Email 0x18A,
AL Consumer Control Config 0x183.

## 8. SLAVE PC role (Windows)

### 8.1 Construction

1. Write the diag line `role: SLAVE PC` (+ ` (auto)`). Create the square icons.
2. Register the hotkey (8.5) on a hidden message window. If the hotkey text is non-empty and
   registration fails:
   - write the diag line `hotkey <text> could not be registered`;
   - show a 3000 ms warning balloon titled `UsbKmHost`:
     `단축키 <text>를 등록할 수 없습니다 (다른 프로그램이 사용 중이거나 잘못된 형식).`;
   - continue without a hotkey (text "").
3. Build the menu:

| Item | Action |
|---|---|
| status line (disabled) | text from 8.4 |
| `PC A로 돌아가기` + `  (<hotkey>)` when a hotkey exists | back to PC A (8.3); enabled only while this PC is the target |
| separator | |
| `로그인 시 자동 시작` (check item) | toggle the per-user Run entry (9.3); its check mark is refreshed each time the menu opens = "Run entry exists or the scheduled task exists" |
| `설정 파일 열기` | notepad on the ini |
| `SLAVE 부트로더 진입 (펌웨어 업데이트)` | 8.6 |
| separator | |
| `종료` | exit the role |

   A double-click on the icon means "back to PC A".
4. Set the next role check to now + 2000 ms. Start a **300 ms** timer that runs the poll, and run
   the poll once.

### 8.2 Poll (every 300 ms)

1. Auto role only, every 2000 ms: if a MASTER is present, write the diag line
   `MASTER found on this PC - switching to PC A role` and switch to the PC A role.
2. If the SLAVE device is not open and now >= next open time:
   - open it (8.7);
   - on failure, next open = now + 2000 ms;
   - on success, write the diag line `SLAVE opened`.
3. If it is open, read the feature report. On failure: close it, write the diag line
   `SLAVE lost`, set next open = now + 1000 ms, and treat the SLAVE as absent.
4. If a back-to-PC-A check is due (set 800 ms after a request) and the SLAVE is still the
   target:
   - write the diag line `back to PC A: MASTER did not switch`;
   - show a 3000 ms warning balloon titled `PC A로 돌아가지 못함` with text
     `MASTER가 요청을 처리하지 않았습니다. MASTER 펌웨어 2.01 이상이 필요합니다.`
5. If selected changed (the initial value is false):
   - write the diag line `PC A controls this PC` or `this PC is local`;
   - when it became true, show a 1500 ms info balloon titled `UsbKmHost` with text
     `PC A가 이 PC를 제어합니다.`
6. Update the UI.

### 8.3 Back to PC A

Check these in order and stop at the first failure. Each failure shows a 2000 ms info balloon
titled `PC A로 돌아가기` with the text below:

| Check | Message |
|---|---|
| SLAVE present | `SLAVE 보드가 이 PC에 연결되어 있지 않습니다.` |
| version >= 0x0101 | `SLAVE 펌웨어 1.01 이상이 필요합니다 (현재 <X.YY>).` |
| S_MASTER_SEEN flag set | `SLAVE와 MASTER의 연결이 끊겨 있습니다.` |
| selected | `이 PC는 지금 PC A의 제어를 받고 있지 않습니다.` |

If all checks pass:
1. Write the diag line `back to PC A requested`.
2. Send the feature report `[02, C1, 'P', 'A', 0...]`. If that fails, show a 2000 ms warning
   balloon `SLAVE에 요청을 보내지 못했습니다.`
3. Otherwise schedule the check 800 ms later.

### 8.4 UI text

| Condition | Icon | State text |
|---|---|---|
| SLAVE absent | off | `SLAVE 없음` |
| no S_MASTER_SEEN | warning | `MASTER 연결 끊김` |
| selected | remote | `PC A가 제어 중` |
| otherwise | local | `이 PC 사용 중` |

- When present, append ` (SLAVE fw <X.YY>)`.
- Status line = `SLAVE PC: ` + state.
- Tooltip = `UsbKmHost (SLAVE PC): ` + state, truncated to 63 characters.
- X.YY = major (decimal) "." minor (two decimal digits).

### 8.5 Hotkey (SLAVE PC role)

- Registered with RegisterHotKey on the program's own hidden window, id 1.
- Modifiers: MOD_NOREPEAT 0x4000 is always set, plus Ctrl 0x2, Alt 0x1, Shift 0x4, Win 0x8.
- The key is parsed the same way as in 4.3. A parse error or no key means "not registered".
  An **empty** `Hotkey=` means no hotkey and no warning.
- WM_HOTKEY (0x0312) with id 1 triggers "back to PC A".
- On exit: unregister and destroy the window.

### 8.6 SLAVE bootloader entry

Only when the SLAVE is present:
1. Ask with an OK/Cancel question box titled `UsbKmHost`:
   `SLAVE를 부트로더(펌웨어 업데이트 모드)로 전환합니다.\n업데이트 후 리셋하거나 USB를 다시 꽂으면 돌아옵니다.\n계속할까요?`
2. On OK, send the feature report `[02, B1, 'B', 'L', 0...]`.

### 8.7 Opening the SLAVE vendor collection

1. Enumerate the present HID interfaces (HidD_GetHidGuid).
2. Consider only paths whose lower-case form contains both `vid_1209&pid_0003` and `mi_02`.
3. Open with GENERIC_READ | GENERIC_WRITE and share READ | WRITE. If that fails, retry with
   access 0.
4. Get the preparsed data and HidP_GetCaps. Accept the device if UsagePage >= 0xFF00 and
   FeatureReportByteLength >= 6. The feature length is taken from the caps; it is 8.
5. Read: buffer of feature length, [0] = 2, HidD_GetFeature. Then:
   - version = b[1] | b[2] << 8;
   - flags = b[3];
   - LEDs = b[4];
   - selected = b[5] != 0.
6. Command: buffer of feature length, all zero, then [0] = 2, [1] = command, [2], [3] = the two
   ASCII letters. Send with HidD_SetFeature.

### 8.8 Waiting role (no board)

- Gray `?` circle. Tooltip `UsbKmHost: MASTER/SLAVE 연결 대기`.
- Menu:
  - disabled `보드 없음: MASTER 또는 SLAVE를 연결하세요`;
  - `설정 파일 열기`;
  - separator;
  - `종료`.
- Write the diag line `role: waiting for a MASTER or SLAVE board`.
- Every 2000 ms run role detection (section 1, item 8). When a board is found, switch to its
  role.

## 9. Autostart

### 9.1 Scheduled task (PC A role, administrator)

- Task name: `UsbKmHost`.
- `/install [DOMAIN\user]`: the user defaults to the current Windows identity name.
  1. Write the task XML (below) as UTF-16 with BOM to `%TEMP%\UsbKmHost-task.xml`.
  2. Run `schtasks.exe /Create /TN "UsbKmHost" /XML "<file>" /F` hidden, capture its output,
     and wait up to 10 s.
  3. Delete the file.
  4. On exit code 0, remove the per-user Run entry (9.3).
  5. Write the diag line `autostart install (<user>): exit <code> <output trimmed>` and flush.
  6. Show a message box (title `UsbKmHost`):
     - success: `로그인 시 자동 시작을 등록했습니다.\n<exe path>` (information icon);
     - failure: `실패 (관리자 권한 필요):\n<output>` (error icon).
  The exit code is that of schtasks.
- `/uninstall`:
  1. Run `schtasks.exe /Delete /TN "UsbKmHost" /F`.
  2. Write the diag line `autostart uninstall (<user>): exit <code> <output>`.
  3. Show a message box: success `로그인 시 자동 시작을 해제했습니다.`, failure as above.
- Task definition (XML task schema version 1.2, namespace
  `http://schemas.microsoft.com/windows/2004/02/mit/task`):

| Element | Value |
|---|---|
| RegistrationInfo/Description | `USB-KM: UsbKmHost tray program` |
| Triggers/LogonTrigger | Enabled true, UserId = user, Delay `PT3S` |
| Principals/Principal (id `Author`) | UserId = user, LogonType `InteractiveToken`, RunLevel `HighestAvailable` |
| Settings/MultipleInstancesPolicy | `IgnoreNew` |
| Settings/DisallowStartIfOnBatteries | false |
| Settings/StopIfGoingOnBatteries | false |
| Settings/AllowHardTerminate | true |
| Settings/StartWhenAvailable | false |
| Settings/RunOnlyIfNetworkAvailable | false |
| Settings/IdleSettings | StopOnIdleEnd false, RestartOnIdle false |
| Settings/AllowStartOnDemand | true |
| Settings/Enabled | true |
| Settings/Hidden | false |
| Settings/RunOnlyIfIdle | false |
| Settings/WakeToRun | false |
| Settings/ExecutionTimeLimit | `PT0S` (no limit) |
| Settings/Priority | 4 (normal) |
| Actions (Context `Author`)/Exec | Command = full exe path, Arguments `/autostart`, WorkingDirectory = exe directory |

Text values are XML-escaped. The task is used, rather than `schtasks /SC ONLOGON`, because that
default has priority 7, a 72 h limit and no start on battery. Running elevated lets the hooks
also see input aimed at elevated windows.

### 9.2 Elevated install from the tray

Start the program's own exe with ShellExecute verb `runas` and arguments
`/install "<DOMAIN\user of the current identity>"`. If that is cancelled or fails, write the
diag line `autostart install cancelled: <message>`.

### 9.3 Per-user Run entry (SLAVE PC role, no admin)

- Key `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`, value name `UsbKmHost`, data
  `"<exe path>" /autostart`.
- Enabling while the scheduled task exists shows the message box
  `이미 작업 스케줄러(관리자 등록)로 로그인 시 자동 시작됩니다.` and changes nothing.
- Disabling deletes the value; a missing value is no error.
- Write the diag line `autostart user Run: <True|False>`, or `autostart user Run failed: <message>`.
- "Task exists" = `schtasks /Query /TN "UsbKmHost"` returns exit code 0.

### 9.4 Registration check (PC A role start)

Run `schtasks /Query /TN "UsbKmHost" /XML ONE`. Return the first matching reason, or OK:

| Condition | Result |
|---|---|
| non-zero exit | `not registered` |
| no `<Command>`...`</Command>` | `unreadable task` |
| the HTML-decoded, trimmed, quote-stripped command's full path differs (case-insensitive) from this exe | `points to <command>` |
| the XML lacks `<ExecutionTimeLimit>PT0S</ExecutionTimeLimit>` or lacks `/autostart` | `old task settings` |
| exception | `check failed: <message>` |
| otherwise | OK |

### 9.5 `/autostart`

Its only effect: if another instance holds the mutex, exit silently with no message box.

## 10. Device presence helpers

"Present device interfaces of a GUID" is:
- SetupDiGetClassDevs(GUID, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
- enumerate the interfaces;
- get each detail path.

The SP_DEVICE_INTERFACE_DETAIL_DATA cbSize is 8 on x64.

## 11. Logging

- One background writer thread consumes a queue. Callers never block on disk I/O (hooks must
  stay fast).
- Line format: `yyyy-MM-dd HH:mm:ss.fff <message>`, local time.
- **Diag log** `UsbKmHost-diag.log`:
  - always on;
  - opened for append, shared read/write/delete;
  - at start, if the file is larger than **524 288 bytes (512 KiB)**, delete any
    `UsbKmHost-diag.log.old` and rename the log to it;
  - contains lifecycle, role, connection, target, hook, session and power events only, **never
    key or mouse content**.
- **Verbose log** `UsbKmHost.log`:
  - only with `/log`;
  - truncated at start;
  - receives **every** line: all verbose lines *and* every diag line;
  - the external loop test relies on this (10).
- Flush = wait up to 500 ms (50 x 10 ms) for the queue to drain.

## Open points

1. **Exit sequence**: on exit the program queues TARGET_SET [0]. Then going local calls "release
   all", which clears the queue (dropping that frame) and queues ALL_UP. The sender may stop
   before writing either. In practice, the MASTER's 500 ms host watchdog returns control to PC A
   and releases the SLAVEs. A new implementation should send TARGET_SET [0] and ALL_UP
   synchronously before closing.
2. The PC A hotkey fires again on auto-repeat key-downs while it is held, so stepping can advance
   more than once. The Linux and SLAVE PC hotkeys ignore auto-repeat.
3. An empty `Hotkey=` behaves differently by role. In the PC A role it raises a parse error and
   the default Ctrl+Alt+F12 stays active. In the SLAVE PC role it means "no hotkey".
4. While disconnected, the sender clears the queue and the mouse-pending flag but **not** the
   mouse accumulators. Motion accumulated before a disconnect can be sent after the next
   reconnect, together with the first new motion.
5. Mouse deltas are measured after Windows pointer acceleration and in screen pixels of PC A.
6. Version changes alone do not raise a status event. The UI may show an old SLAVE version
   until another field changes.
7. A SLAVE that is plugged into PC A (loop) blocks switching except in loop-test mode.
8. The program uses .NET `Keys` names for the hotkey. A non-.NET re-implementation needs a name
   table that covers at least the names in 09 section 4, plus every .NET `Keys` member name
   users may already have in their ini files.
