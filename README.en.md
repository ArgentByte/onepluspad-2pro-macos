<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Native macOS on the OnePlus Pad 2 Pro

[中文](README.md)

A port that runs macOS natively on the OnePlus Pad 2 Pro (sold elsewhere as the OnePlus Pad 3; codename `erhai`, Snapdragon 8 Elite / SM8750).

Native means the macOS kernel runs directly on the tablet's hardware, as one of its operating systems next to Android and Linux. It is not a virtual machine inside another system.

**Not usable yet.** The repository is at an early stage: the structure below is settled and is being filled in. [docs/STATUS.en.md](docs/STATUS.en.md) lists the support status and only records capabilities that work on real hardware.

## Approach

- **Boot.** The stock boot chain is left alone. On an unlocked device the stock ABL loads a board UEFI, and DarwinBoot loads the kernel.
- **Kernel.** The XNU source Apple publishes plus a patch series, using 4 KiB pages and running at EL1; Qualcomm's Gunyah stays at EL2. The patches are in [kernel/](kernel/).
- **Drivers.** Separate kernel extensions in [drivers/](drivers/). SoC support and the differences of this board are kept apart: board differences live in the parameter tables under [boards/](boards/) and in `drivers/board/`. Hardware facts are taken from the mainline Linux port of this tablet ([linux-sm8750](https://github.com/yzddmr6/linux-sm8750)).
- **System.** The build tools download the macOS system files from Apple's servers and assemble them locally. **This repository contains and distributes no Apple files.**

## Layout

| Directory | Contents |
| --- | --- |
| [pins/](pins/) | URL, revision and SHA-256 of every external input |
| [kernel/](kernel/) | XNU patch series and configuration |
| [firmware/](firmware/) | Board UEFI |
| [boot/](boot/) | Device tree generation and boot image packaging |
| [boards/](boards/) | Board parameters |
| [drivers/](drivers/) | Kernel extensions |
| [userland/](userland/) | Graphics and system service integration |
| [image/](image/) | Recipes that assemble the system and data volumes |
| [tools/](tools/) | Build entry points |
| [docs/](docs/) | Building, booting, status, architecture |

## What you should know

- An unlocked bootloader is required. Flashing always carries risk; read [docs/BOOT.en.md](docs/BOOT.en.md) first.
- Not possible: Apple Account, iCloud, the App Store, online system updates, FileVault, running x86 applications.
- This project is not affiliated with Apple, Qualcomm, or OnePlus. macOS is a trademark of Apple Inc. Use of macOS is subject to Apple's software licence agreement.

## Credits and licence

This project builds on UniXNU and several device ports; sources and licences are listed in [NOTICE](NOTICE). Original code in this repository is licensed under BSD-2-Clause-Patent, the XNU patches under APSL-2.0, and code taken from Linux under GPL-2.0-only. The SPDX identifier in each file is authoritative; licence texts are in [LICENSES/](LICENSES/).

To contribute, read [CONTRIBUTING.en.md](CONTRIBUTING.en.md).
