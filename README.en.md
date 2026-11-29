<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Native macOS on the OnePlus Pad 2 Pro

[中文](README.md) · v0.1.0 · **Preview**

Runs macOS natively on the OnePlus Pad 2 Pro (sold outside China as the OnePlus Pad 3, Snapdragon 8 Elite). The macOS kernel drives the tablet's hardware directly, with no virtual machine; like Android and Linux, it is one of the systems on this tablet.

> [!WARNING]
> **This is an experimental preview. It is not mature and is not recommended as your main system.**
>
> - Installation **erases all data on the tablet** (Android, Linux and macOS user data). Back up everything important yourself before you start.
> - Flashing can leave the tablet unable to boot and may affect your warranty.
> - This project is provided "as is", without any warranty. You install and use it at your own risk; the authors and contributors accept no liability for data loss, device damage or any other loss, and provide no after-sales support.
> - **If you do not accept these terms, do not install.** The full terms are in the [disclaimer](#disclaimer) at the end.

<p align="center"><img src="docs/images/photo-desktop.jpg" alt="OnePlus Pad 2 Pro running macOS" width="720"></p>

## What works today

| Area | Status |
| --- | --- |
| System | macOS 27.3 developer beta, boots straight to the desktop; Simplified Chinese by default, with Pinyin input |
| Performance | All eight cores on, single- and multi-threaded CPU on par with Linux on the same tablet; Adreno 830 hardware graphics acceleration, 120 Hz screen |
| Touch and input | Touchscreen, active pen (pressure, tilt), keyboard cover (keyboard, touchpad), USB keyboards and mice |
| Display | Auto-brightness, auto-rotation, screen off when the cover closes |
| Connectivity | Wi‑Fi, USB-C peripherals; Bluetooth scans but cannot pair peripherals yet |
| Sound | Six speakers, two microphones |
| Power | Battery level, USB PD charging, sleep and wake |
| Cameras | Front and rear photos (dedicated app), torch |

Details for each item are in [support status](docs/STATUS.en.md).

<p align="center">
  <img src="docs/images/screenshot-desktop.png" alt="Desktop" width="32%">
  <img src="docs/images/photo-about.jpg" alt="About This Mac" width="32%">
  <img src="docs/images/screenshot-safari.png" alt="Safari" width="32%">
</p>

**Not available**: Apple Account, iCloud, the App Store, online system updates, FileVault, x86 apps, external displays. Video is currently decoded in software, so video playback uses a lot of power.

## Installation

> [!CAUTION]
> Installation erases all data on the tablet. Back up first.

You need:

- a OnePlus Pad 2 Pro with an unlocked bootloader, 512 GB model;
- an x86_64 Linux computer with Docker and about 70 GiB of free disk space, to build the installation bundle;
- an Apple Account (a free one is enough) to download the Xcode SDKs and the Kernel Debug Kit from Apple's developer site;
- a USB-C data cable.

Steps (put the tablet in fastboot and connect it to the computer with the cable):

1. **Build the installation bundle**. `--layout macos` installs macOS alone, `--layout dual` alongside Linux:

   ```sh
   tools/build bundle --inputs /path/to/inputs --output /path/to/build --layout macos --serial DEVICE_SERIAL
   ```

   The macOS system files are downloaded from Apple's servers in this step. During the build the tablet is started once to read its memory layout; nothing is written.

2. **Install**. Run it first without `--erase-android` for a read-only preview, then add it to proceed. The installer first backs up the partition table and boot partitions to the computer, then starts writing:

   ```sh
   python3 tools/install --serial DEVICE_SERIAL --bundle /path/to/build/bundle-macos \
     --layout macos --work /path/to/private-install --erase-android
   ```

3. After installation the tablet boots straight to the macOS desktop. The default account is `erhai` with the password `yzddmr6`; change it in System Settings → Users & Groups right after installation.

Full steps are in [installation](docs/INSTALL.en.md), upgrades in [upgrading](docs/UPGRADE.en.md), restoring Android in [recovery](docs/RECOVERY.en.md), and common questions in the [FAQ](docs/FAQ.en.md).

## How it works

```
stock bootloader (unmodified) → board UEFI → DarwinBoot → XNU kernel built by this project → macOS
```

The kernel is Apple's published XNU source plus this project's patches. The drivers are written against this tablet's mainline Linux port ([linux-sm8750](https://github.com/yzddmr6/linux-sm8750)). See [architecture](docs/ARCHITECTURE.en.md); all documents are listed in the [documentation index](docs/README.en.md).

## Feedback and contributing

Please report problems as an [issue](../../issues), with the version, the installation method and the steps to reproduce; how to collect logs is in the [FAQ](docs/FAQ.en.md). To take part in development, read [CONTRIBUTING](CONTRIBUTING.en.md); for security issues see [SECURITY](SECURITY.en.md).

## Credits

This project stands on the shoulders of UniXNU, Leo Zhang's UniXNU-xiaomipad8pro, Droid-VM, Mesa (Turnip), SunUEFI, and the community ports for SM8750 devices. Full sources and licences are in [NOTICE](NOTICE). Drivers whose names start with `Piano` keep the names from UniXNU-xiaomipad8pro (piano is the codename of the Xiaomi Pad 8 Pro, which uses the same chip as this tablet); see [architecture](docs/ARCHITECTURE.en.md#where-the-names-come-from) for the background.

## Disclaimer

- This project is an experimental preview provided "as is", without warranty of any kind, express or implied, including but not limited to the warranties of merchantability, fitness for a particular purpose and non-infringement.
- Unlocking the bootloader, repartitioning and installing a third-party system all carry risk: you may lose all data, the tablet may fail to boot, you may lose your warranty, or suffer other loss. You must decide for yourself whether to accept these risks, and make your own backups before installing.
- In no event shall the authors or contributors be liable for any direct or indirect loss arising from installing or using this project, and no after-sales support is provided.
- By downloading, building, installing or using this project you confirm that you have read and agree to these terms. **If you do not agree, do not install.**
- This project is not affiliated with or endorsed by Apple, Qualcomm or OnePlus. macOS is a trademark of Apple Inc. This repository neither contains nor distributes Apple binaries or macOS system files; you obtain the system files locally from Apple, and their use is subject to Apple's software licence agreement, compliance with which is your own responsibility.

## Licence

Original code is BSD-2-Clause-Patent, the XNU patches APSL-2.0, code taken from Linux GPL-2.0-only, the Mesa/Turnip patches MIT, and the project photographs CC-BY-4.0 (the macOS interface and wallpaper on screen remain Apple's). The SPDX identifier in each file or its `.license` sidecar is authoritative; texts are in [LICENSES/](LICENSES/), third-party sources in [NOTICE](NOTICE).

The bundled stock firmware comes from the OnePlus C.34 OTA and is marked `LicenseRef-OnePlus-C34-Stock`, which records provenance and grants no rights; no redistribution licence was found, and the files will be removed at a rights holder's request.

This repository distributes source only. Build outputs (BOOT.BIN, the kernel collection, system volumes, installer bundles) contain Apple files and link GPL-2.0-only drivers with APSL-2.0 XNU; build them for your own tablet and do not distribute them.
