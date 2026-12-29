<!-- SPDX-License-Identifier: MIT -->
<!-- Copyright (c) 2026 mgsgo -->

# usbkmhost (Linux)

Host program for a Linux PC that is connected to a SLAVE board of the USB
keyboard/mouse sharer. It implements the **SLAVE PC role only**: it shows whether
PC A controls this PC, sends "back to PC A", and puts the SLAVE into its bootloader.
The PC A role exists only in the Windows host program. Behaviour is specified in
`docs/spec/09-usbkmhost-linux.md`.

Only libc and the Linux kernel headers (`linux/hidraw.h`, `linux/input.h`) are used.
`notify-send` (libnotify) is optional and used for desktop notifications.

## Build and install

    make                 # -> bin/usbkmhost
    sudo ./install.sh    # binary, udev rule, group 'input', autostart entry
    make clean

`install.sh` installs `/usr/local/bin/usbkmhost`, the udev rule
`/etc/udev/rules.d/99-usb-km.rules`, adds the invoking user to group `input`
(needed for the hotkey; log in again afterwards), and creates the autostart entry and
a default `~/.config/usbkmhost/usbkmhost.ini` (never overwritten).

## Usage

| Command | Effect |
|---|---|
| `usbkmhost` | run the daemon in the foreground |
| `usbkmhost --autostart` | daemon, quiet; silent exit if already running |
| `usbkmhost status` | print the SLAVE state |
| `usbkmhost pca` | give control back to PC A, then verify |
| `usbkmhost bootloader` | put the SLAVE into its USB bootloader |
| `usbkmhost stop` | stop the running daemon |

`kill -USR1 <pid>` makes the daemon send "back to PC A" as well.

## Settings

`~/.config/usbkmhost/usbkmhost.ini` (or `$XDG_CONFIG_HOME/usbkmhost/usbkmhost.ini`):
`Hotkey=Ctrl+Alt+F12` (empty = off) and `Notify=1`. Restart the daemon after changes.
The diagnostic log is `usbkmhost-diag.log` in the same directory.

## Notes

- The hotkey is read passively from `/dev/input/event*`; keys are never grabbed.
- The SLAVE's own keyboard is ignored for the hotkey.
- The udev rule uses group `plugdev`; where that group does not exist, the `uaccess`
  tag still gives the logged-in user access.

License: MIT.
