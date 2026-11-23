<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Booting and flashing

[中文](BOOT.md)

**There is no bootable build yet.** This page is completed when the first one exists.

The principles it will follow:

- an unlocked bootloader is required;
- boot with `fastboot boot` first, which writes no partition;
- the stock boot chain, the other slot and the calibration partitions are left alone;
- on the internal storage only partitions created for macOS are used.
