# 09 - Linux host program (usbkmhost)

The Linux program implements only the **SLAVE PC role**:
- show whether PC A controls this PC;
- send "back to PC A";
- put the SLAVE into its bootloader.

The PC A role is Windows only. The program is a single C program with no external libraries.
The old build was `gcc -O2 -Wall -Wextra` to `bin/usbkmhost`. Version text: `1.00`. There is no
tray icon; user feedback goes through notifications and the log.

## 1. Command line

Only the first argument is examined.

| Invocation | Behaviour | Exit code |
|---|---|---|
| `usbkmhost` | run the daemon in the foreground; log to stderr and to the diag log | 0 on signal stop; 1 if already running |
| `usbkmhost --autostart` or `usbkmhost /autostart` | daemon, quiet (no stderr log); if already running, exit silently | 0 |
| `usbkmhost status` | read the SLAVE once and print (section 6) | 0, 1 on read failure, 2 if no SLAVE or no access |
| `usbkmhost pca` | back to PC A, then verify | 0 ok, 1 failed, 2 no SLAVE or no access |
| `usbkmhost bootloader` | send the bootloader feature command | 0, 1 on failure, 2 |
| `usbkmhost stop` | stop the running daemon | 0 stopped, 1 not running |
| `usbkmhost -h`, `usbkmhost --help` | usage text | 0 |
| anything else | usage text | 1 |

Usage text, printed to stdout. Its wording is free, but it must contain:
- a title line with the program name, the version `1.00` and the purpose (host for a Linux
  SLAVE PC);
- one line per invocation in the table above, with a short description;
- a last line naming the settings file and its two keys with their defaults.

## 2. Files

- Config directory D:
  - `$XDG_CONFIG_HOME/usbkmhost` if XDG_CONFIG_HOME is set and non-empty;
  - else `$HOME/.config/usbkmhost`;
  - else `/tmp/.config/usbkmhost`.
  The daemon creates D (mode 0755) at start.
- `D/usbkmhost.lock`:
  - opened read/write and created with mode 0644;
  - single instance via `flock(LOCK_EX | LOCK_NB)`;
  - after locking, truncated and filled with `<pid>\n`.
- `D/usbkmhost-diag.log`:
  - append mode;
  - at start, if larger than **524 288 bytes**, renamed to `D/usbkmhost-diag.log.old`, replacing it;
  - line format `YYYY-MM-DD HH:MM:SS <message>` (local time, no milliseconds);
  - each line is also written to stderr unless started with `--autostart`.
- `D/usbkmhost.ini`, key=value lines:
  - a line is skipped if it has no `=` or its **first character** is `#` or `;`;
  - key and value are trimmed;
  - keys are case-insensitive:

| Key | Default | Meaning |
|---|---|---|
| `Hotkey` | `Ctrl+Alt+F12` | hotkey on this PC's own keyboard: back to PC A. Empty = none. |
| `Notify` | 1 | desktop notifications, integer, non-zero = on |

  The ini installed by the installer has:
  - one comment line saying a restart is needed after changes;
  - `Hotkey=Ctrl+Alt+F12`, preceded by a comment line that explains it;
  - `Notify=1`, preceded by a comment line that explains it.
  The comment wording is free.

## 3. Finding the SLAVE (hidraw)

1. Scan `/sys/class/hidraw/hidraw*`. Read `device/uevent` and look for a line starting with
   `HID_ID=0003:00001209:00000003` (case-insensitive compare of the first 29 characters).
2. Open `/dev/hidrawN` read/write.
   - On EACCES, remember "no access" (result -2) unless something better is found.
   - Skip other errors.
3. Read the report descriptor (HIDIOCGRDESCSIZE, HIDIOCGRDESC). Accept the node if the
   descriptor contains the byte sequence `06 00 FF` (vendor usage page 0xFF00). That is
   interface 2. Otherwise close it and continue.
4. Results: 0 = opened, -1 = none, -2 = found but no permission.

- **Read** (HIDIOCGFEATURE, 8 bytes, buffer[0] = 2):
  - present = 1;
  - version = b[1] | b[2] << 8;
  - flags = b[3];
  - LEDs = b[4];
  - selected = b[5] != 0.
  Any ioctl error means "lost".
- **Command** (HIDIOCSFEATURE, 8 bytes): `[2, cmd, a, c, 0, 0, 0, 0]`.
  - Back to PC A: `cmd = 0xC1, 'P', 'A'`.
  - Bootloader: `0xB1, 'B', 'L'`.

MASTER presence: scan `/sys/bus/usb/devices/*/idVendor` and `idProduct`. A device counts if
idVendor starts with `1209` and idProduct starts with `0002`.

## 4. Hotkey (evdev)

- Parse the text: split on `+`, trim each part, compare case-insensitively.
  - Modifiers: `ctrl` or `control`; `alt`; `shift`; `win`, `super` or `meta`.
  - Key names:

| Name | Key |
|---|---|
| `F1`..`F24` | KEY_F1..KEY_F24 |
| single letter `A`..`Z` | the letter keys |
| single digit `0`..`9`, or `D0`..`D9` | the number-row keys |
| `Pause` | KEY_PAUSE |
| `ScrollLock`, `Scroll` | KEY_SCROLLLOCK |
| `Insert`, `Delete`, `Home`, `End`, `PageUp`, `PageDown` | the matching keys |
| `Space`, `Tab`, `Back` (backspace) | the matching keys |
| `Escape`, `Esc` | KEY_ESC |
| `Enter`, `Return` | KEY_ENTER |
| `Left`, `Right`, `Up`, `Down` | the arrow keys |
| `PrintScreen` | KEY_SYSRQ |

  - An unknown name, or no key at all, makes the hotkey invalid.
    - Log line: `hotkey '<text>' invalid - disabled`.
    - Notification: title `UsbKmHost`, body `단축키 형식이 잘못되었습니다 (usbkmhost.ini Hotkey=).`
    - The hotkey is then off.
  - Otherwise log `hotkey <text>`.
- **Keyboard discovery**: every 3000 ms, scan `/dev/input/event*` for nodes not yet open, up to
  16 open keyboards. Open a node with O_RDONLY | O_NONBLOCK and keep it only if all hold:
  - EVIOCGID works;
  - its EV_KEY capability bits include both the hotkey code and KEY_LEFTCTRL;
  - it is **not** vendor 0x1209 / product 0x0003. The SLAVE's own keyboard carries PC A's input
    and must not trigger the hotkey.
  Log `keyboard: <path> (<name> <vvvv>:<pppp>)` (4-digit lower-case hex). If at least one node
  failed with EACCES, none was opened and no keyboard is open, log once:
  `hotkey: no access to /dev/input/event* (add the user to group 'input' and log in again)`.
- **Matching**, per keyboard:
  - track the Ctrl/Alt/Shift/Meta state from the left and right keys;
  - the hotkey fires on EV_KEY value 1 (press; repeat value 2 is ignored) of the hotkey code,
    when the modifier set equals the required set exactly;
  - a read error other than EAGAIN closes that keyboard and logs `keyboard closed: <path>`.
- The program never grabs the devices (no EVIOCGRAB). The key still reaches the desktop.

## 5. Daemon

### 5.1 Start-up

1. Create the config directory and take the lock. If the lock is held:
   - `--autostart`: exit 0 silently;
   - otherwise print `usbkmhost is already running` to stderr and exit 1.
2. Write the pid. Roll the diag log over if needed, and open it.
3. Load the ini. Log `start usbkmhost 1.00 (Linux, SLAVE PC role), config <ini path>`.
4. Parse the hotkey (section 4).
5. Signals:
   - SIGINT, SIGTERM, SIGHUP: stop;
   - SIGUSR1: request "back to PC A";
   - SIGCHLD: ignored (no zombies from notifications).

### 5.2 Main loop (until stopped)

1. If a hotkey is configured and the rescan time is reached, rescan keyboards (every 3000 ms).
2. Every 2000 ms check MASTER presence. On the transition to present:
   - log `MASTER is plugged into this PC: the PC A role is only in the Windows UsbKmHost`;
   - notify `UsbKmHost` / `MASTER가 이 PC에 연결되어 있습니다. PC A 역할은 Windows UsbKmHost만 지원합니다.`
3. Every **300 ms** poll the SLAVE:
   - If not open and the next-open time is reached, open it.
     - Success: log `SLAVE opened (<dev path>)`.
     - Failure: next open = now + 2000 ms. If the result was "no access", the first time only:
       log `SLAVE found but /dev/hidraw* not accessible - install the udev rule (sudo ./install.sh)`
       and notify `UsbKmHost` / `SLAVE 장치에 접근할 수 없습니다. sudo ./install.sh 로 udev 규칙을 설치하세요.`
       This one-time flag resets after a successful open.
   - If open, read it. On failure: close it, log `SLAVE lost`, next open = now + 1000 ms, and
     treat the SLAVE as absent.
   - When it becomes present: log `SLAVE fw <X.YY>, flags 0x<FF>`.
   - Link (S_MASTER_SEEN, only evaluated while present; the initial state is "unknown", so the
     first poll always logs):
     - log `MASTER link up` or `MASTER link down`;
     - on down, notify `UsbKmHost` / `SLAVE와 MASTER의 연결이 끊겼습니다.`
   - Pending return check, 800 ms after a request: if it is still the target:
     - log `back to PC A: MASTER did not switch`;
     - notify `PC A로 돌아가지 못함` / `MASTER가 요청을 처리하지 않았습니다. MASTER 펌웨어 2.01 이상이 필요합니다.`
   - When selected changes (initially 0):
     - log `PC A controls this PC` or `this PC is local`;
     - notify `UsbKmHost` / `PC A가 이 PC를 제어합니다.` or `UsbKmHost` / `이 PC의 입력으로 돌아왔습니다.`
4. If SIGUSR1 arrived: run "back to PC A" in non-interactive mode. On success, schedule the
   return check at now + 800 ms.
5. `poll()` the open keyboards with a timeout of (next SLAVE poll - now). Handle readable,
   error or hang-up keyboards, last to first. When a hotkey fires:
   - log `hotkey pressed`;
   - run "back to PC A" (non-interactive); on success schedule the return check.
6. On stop: log `exit` and close the device.

### 5.3 "Back to PC A" checks

These are evaluated on a fresh read. Messages go to stderr when interactive, or to a
notification titled `PC A로 돌아가기` when not:

| Check | Message |
|---|---|
| read works (SLAVE present) | `SLAVE 보드가 이 PC에 연결되어 있지 않습니다.` |
| version >= 0x0101 | `SLAVE 펌웨어 1.01 이상이 필요합니다.` |
| S_MASTER_SEEN | `SLAVE와 MASTER의 연결이 끊겨 있습니다.` |
| selected | `이 PC는 지금 PC A의 제어를 받고 있지 않습니다.` |

If all pass:
1. Log `back to PC A requested`.
2. Send the 0xC1 command. On failure:
   - interactive: `SLAVE에 요청을 보내지 못했습니다: <strerror>`;
   - notification: `SLAVE에 요청을 보내지 못했습니다.`

## 6. One-shot commands

- If no SLAVE is found:
  - "no access" prints `SLAVE found but no access to /dev/hidraw* (install the udev rule: sudo ./install.sh)`;
  - otherwise it prints `no SLAVE board (USB 1209:0003) on this PC`;
  - both to stderr, exit 2.
- `status` prints these lines to stdout (labels padded to 10 characters):
```
device    : /dev/hidrawN
SLAVE fw  : X.YY
flags     : 0xFF (usb configured|not configured[, suspended], MASTER link up|down)
PC LEDs   : 0xLL
target    : yes (PC A controls this PC) | no
state     : <state text>
```
  The state text is the first match of:

| Condition | State text |
|---|---|
| SLAVE absent | `SLAVE 없음` |
| no S_MASTER_SEEN | `MASTER 연결 끊김` |
| selected | `PC A가 제어 중` |
| otherwise | `이 PC 사용 중` |

  A read failure prints `feature report read failed: <strerror>` and exits 1.
- `pca`:
  1. Run the interactive "back to PC A".
  2. Wait 800 ms and read again.
  3. If it is still the target, print `MASTER did not switch (MASTER fw 2.01 or newer needed)`
     to stderr and exit 1. Otherwise print `control returned to PC A`.
- `bootloader`: send 0xB1.
  - On failure: `failed: <strerror>`, exit 1.
  - On success: `SLAVE is entering its USB bootloader (<hint>)`. The hint names the command
    that lists DFU devices in the release's tool set; its wording is free.
- `stop`:
  1. Read the pid from the lock file and open the lock file.
  2. If the pid is <= 0, the file cannot be opened, or a non-blocking exclusive flock
     **succeeds** (nobody holds it): print `usbkmhost is not running` and exit 1.
  3. Otherwise send SIGTERM to the pid and print `stopped (pid N)`.

## 7. Notifications

- Every notification is also logged as `notify: <title> - <body>`.
- A notification is shown only if Notify is on and DISPLAY or WAYLAND_DISPLAY is set.
- It is shown by forking and exec-ing `notify-send -a UsbKmHost -t 2500 <title> <body>`, with
  stdout and stderr redirected to /dev/null. The parent does not wait.

## 8. Installation artifacts

### 8.1 udev rule `/etc/udev/rules.d/99-usb-km.rules`

Facts the rule must encode (one rule line each):
1. For subsystem `hidraw` where an ancestor has idVendor `1209` and idProduct `0003`: set mode
   `0660`, group `plugdev`, and add the tag `uaccess`, so the logged-in user can open the SLAVE
   hidraw nodes.
2. For subsystem `usb` where the device itself has idVendor `1209` and idProduct `0001`, `0002`
   or `0003` (one pattern with alternatives): set mode `0660`, group `plugdev`, tag `uaccess`.
   This lets libusb-based tools reach the bootloader DFU device and the MASTER without root.

Comment lines are allowed. The old file starts with two comment lines that state the purpose.

### 8.2 Makefile `install` target (PREFIX default `/usr/local`)

1. Install `bin/usbkmhost` to `$(PREFIX)/bin/usbkmhost` with mode 0755.
2. Install the rule file to `/etc/udev/rules.d/99-usb-km.rules` with mode 0644.
3. Run `udevadm control --reload-rules`.
4. Run `udevadm trigger --subsystem-match=hidraw --attr-match=idVendor=1209`. If that fails,
   fall back to `udevadm trigger --subsystem-match=hidraw`.

### 8.3 `install.sh` (run as `sudo ./install.sh`)

1. `set -e`; change to the script directory. If not running as root, print
   `run with sudo: sudo ./install.sh` and exit 1.
2. Target user U = `$SUDO_USER`, otherwise the output of `logname`, otherwise empty.
3. Build if `bin/usbkmhost` is not executable (`make`), then run `make install`.
4. If U is set and not root, with H = U's home directory from the passwd database:
   - if U is not in group `input`: run `usermod -aG input U` and print
     `added U to group input (hotkey works after the next login)`;
   - create `H/.config/usbkmhost` and `H/.config/autostart`, owned by U;
   - copy `usbkmhost.ini` to `H/.config/usbkmhost/usbkmhost.ini` (mode 0644, owner U) **only if it does
     not exist**;
   - copy `usbkmhost.desktop` to `H/.config/autostart/usbkmhost.desktop` (mode 0644, owner U),
     overwriting.
5. Print `installed. run: usbkmhost   (or log in again for autostart)`.

### 8.4 Autostart entry `usbkmhost.desktop`

| Key | Value |
|---|---|
| Type | `Application` |
| Name | `UsbKmHost (USB-KM)` |
| Comment | `USB-KM SLAVE PC agent` |
| Exec | `/usr/local/bin/usbkmhost --autostart` |
| Terminal | `false` |
| X-GNOME-Autostart-enabled | `true` |

The group header is `[Desktop Entry]`.

## Open points

1. The Linux and Windows hotkey name sets differ. Windows uses .NET `Keys` names, for example
   `Scroll`, `Back`, `D1`, `Oem3`. Linux has a small table that partly overlaps. A shared ini
   value such as `Ctrl+Alt+Scroll` works on both; `Ctrl+Alt+OemTilde` works only on Windows.
2. The `stop` command's flock probe takes the lock briefly when the daemon is not running.
   That is harmless.
3. The poll loop waits only on keyboards. A SIGUSR1 is handled at the next 300 ms boundary at
   the latest.
4. The ini comment test looks only at the first raw character. An indented `# ...` line that
   contains `=` would be parsed as a key.
5. The udev rule grants group `plugdev`, which some distributions do not have. The `uaccess`
   tag still gives the logged-in user access.
