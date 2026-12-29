#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 mgsgo
#
# Install usbkmhost, the udev rule and the per-user autostart entry.
# Usage: sudo ./install.sh
set -e
cd "$(dirname "$0")"

if [ "$(id -u)" -ne 0 ]; then
    echo "run with sudo: sudo ./install.sh"
    exit 1
fi

U="${SUDO_USER:-}"
if [ -z "$U" ]; then
    U="$(logname 2>/dev/null || true)"
fi

[ -x bin/usbkmhost ] || make
make install

if [ -n "$U" ] && [ "$U" != "root" ]; then
    H="$(getent passwd "$U" | cut -d: -f6)"
    G="$(id -gn "$U")"

    if ! id -nG "$U" | tr ' ' '\n' | grep -qx input; then
        usermod -aG input "$U"
        echo "added $U to group input (hotkey works after the next login)"
    fi

    install -d -o "$U" -g "$G" "$H/.config" "$H/.config/usbkmhost" "$H/.config/autostart"
    if [ ! -e "$H/.config/usbkmhost/usbkmhost.ini" ]; then
        install -m 0644 -o "$U" -g "$G" usbkmhost.ini "$H/.config/usbkmhost/usbkmhost.ini"
    fi
    install -m 0644 -o "$U" -g "$G" usbkmhost.desktop "$H/.config/autostart/usbkmhost.desktop"
fi

echo "installed. run: usbkmhost   (or log in again for autostart)"
