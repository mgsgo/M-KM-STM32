# Firmware

One folder per firmware version. Every folder builds on its own (`make -C firmware/<version>`) and
uses the shared headers in [`../include`](../include) and the bootloader in [`../bootloader`](../bootloader).

| Folder | Version | Contents |
|---|---|---|
| [`v400/`](v400/) | 4.00 | MASTER and SLAVE application (role chosen by the PB8 strap), USB keyboard/mouse sharing |

Built binaries of each version are in [`../images`](../images). A block diagram of version 4.00 is in the
[top-level README](../README.md#firmware-v400-block-diagram).

Licence: MIT, see [`../LICENSE`](../LICENSE).
