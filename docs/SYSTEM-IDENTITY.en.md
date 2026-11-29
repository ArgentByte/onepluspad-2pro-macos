<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# System version and licenses

Project: https://github.com/yzddmr6/onepluspad-2pro-macos ; author: yzddmr6.

The source root `VERSION` is the sole project version source. Builds record the repository's 12-character Git revision; uncommitted changes are not represented by that revision.

Run `ioreg -p IODeviceTree -n chosen -r -l` for `system-firmware-version` (project version and revision) and `firmware-version` (pinned DarwinBoot and UEFI revisions). Run `uname -v` for the kernel's project version and author. Project kexts and the camera App also carry version and copyright metadata in Info.plist.

Here, `VERSION` records the project version, revision and UTC build date. `NOTICE`, `LICENSE`, `LICENSES` and `components` contain project and component notices and licenses. Set `SOURCE_DATE_EPOCH` to fix the build date.

To upgrade, obtain the target release from the project URL, build it following its BUILD instructions, then run `tools/install update` as described in its UPGRADE guide. This directory and the project's apps and tools live in the read-only project image inside the boot payload `BOOT.BIN` and are replaced together with it; your data on the Data volume is left alone. Do not use this directory's version as a substitute for checking the currently loaded kernel.
