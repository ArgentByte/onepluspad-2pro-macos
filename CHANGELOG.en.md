<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Changelog

[中文](CHANGELOG.md)

## Unreleased

- Documentation: the front page now leads with highlights, the support status, a three-step install and the key questions; the user documentation is merged into four guides: install, FAQ, build and architecture.
- The repository no longer carries the ADSP firmware (about 39 MiB), nor `tools/build audio`, which only served it: the driver has always read the ADSP firmware from the tablet's own stock partition.

## 0.1.0 (preview)

2026-11-29

The first preview that can be installed and used day to day. It is not mature and is not recommended as your main system; see the [warning on the front page](README.en.md).

### What it can do

- **Installation**: install with one command on a computer, macOS alone or as a dual-boot setup with Linux. Before writing, the installer backs up the partition table and boot partitions to the computer, so Android can be restored if something goes wrong.
- **Upgrades**: only the boot payload is replaced; the system volume and your files and settings in Data stay untouched.
- **System**: macOS 27.3 developer beta, booting straight to the desktop in Simplified Chinese by default, with Pinyin input. The system files are downloaded from Apple's servers at build time.
- **Performance**: all eight CPU cores on, single-threaded about 104% and multi-threaded about 98% of Linux on the same tablet; Adreno 830 hardware graphics acceleration, 120 Hz screen.
- **Touch and input**: touchscreen, active pen (pressure, tilt), keyboard cover (keyboard, touchpad and gestures), USB keyboards and mice.
- **Display**: auto-brightness, auto-rotation, screen off when the keyboard cover closes.
- **Connectivity**: Wi‑Fi, Bluetooth, USB-C peripherals.
- **Sound**: six speakers, two microphones.
- **Power**: battery level, USB PD 9 V fast charging, sleep and wake.
- **Cameras**: front and rear photos (dedicated app), torch.

### Known issues

- Hardware video decoding is off by default; video and the aerial lock-screen wallpaper are decoded in software and use a lot of power.
- External displays do not work yet.
- Bluetooth peripherals cannot be paired yet.
- The original 67 W fast charging and deep standby are not supported yet.
- Apple Account, iCloud, the App Store, online system updates, FileVault and x86 apps are not available.
- The installer supports only the 512 GB model.
- With dual boot, Ubuntu's kernel package is held at its current version.

Details for each item are in the [status on the front page](README.en.md).
