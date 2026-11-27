<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Boot and installation

[中文](BOOT.md)

Start with the [installation guide](INSTALL.en.md) for a first installation.

Temporary boot and a one-time macOS selection from Ubuntu are supported. An unlocked bootloader, dedicated macOS partitions and locally built payloads are required; the small boot image alone is insufficient. The [build guide](BUILD.en.md) covers dependencies and system volume construction.

## Temporary boot

With the tablet in fastboot, run on the computer:

```sh
fastboot -s DEVICE_SERIAL boot /path/to/macos-boot.img
```

The default development configuration returns to Ubuntu after five minutes. The read-only configuration uses temporary Data; `--persistent-data` saves Data in the dedicated `macos_data` partition. With `--esp`, firmware reads `EFI/DARWIN/BOOT.BIN` from `macos_esp`.

## Combined entry

Follow the [coexistence installation guide](../boot/select/README.en.md) to build the combined image, add AVB metadata, retain the original boot triplet and install the Ubuntu menu entry. Use `--reset-after 0` for a continuing macOS session. The boot guard returns to the default Ubuntu on failure. The combined entry defaults to Ubuntu; “Restart to macOS” requests macOS once, and the next reset returns to the default selection.

When using the existing `erhai-switch` to switch Ubuntu and Android, update its Ubuntu archive as described in the installation guide. The tool preserves the original boot image, the Android archive and the other two boot components. The coexistence kernel inherits the firmware voltage when the panel is already powered, allowing a normal reboot from macOS directly to the Ubuntu login screen.

Internal storage uses dedicated `macos_esp`, `macos_root` and `macos_data` partitions. The stock firmware chain, B slot and calibration partitions are not modified. Build outputs contain locally acquired Apple and stock components and are not distributed with the source.
