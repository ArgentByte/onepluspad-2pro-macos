<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
<div align="center">

# Native macOS on the OnePlus Pad 2 Pro

**macOS running directly on a Snapdragon 8 Elite tablet. Not a virtual machine, not a remote desktop: a real system on the tablet.**

[![release](https://img.shields.io/badge/release-v0.1.0_preview-orange)](CHANGELOG.en.md) ![macOS](https://img.shields.io/badge/macOS-27.3-lightgrey) [![license](https://img.shields.io/badge/license-BSD--2--Clause--Patent-blue)](LICENSES/)

[Highlights](#highlights) · [Status](#status) · [Install](#install) · [FAQ](#faq) · [How it works](#how-it-works) · [Support and contact](#support-and-contact) · [中文](README.md)

</div>

> **Preview release**: things are still changing fast. Installing erases the data on the tablet, so back it up first, and read the [disclaimer](#disclaimer) at the end before you use it.

For the OnePlus Pad 2 Pro (sold abroad as the OnePlus Pad 3), 512 GB model.

## Highlights

- 🍎 **Truly native**: the macOS kernel drives the tablet's hardware directly, with no virtual machine in between. Like Android and Linux, it is a system of its own on the tablet.
- ⚡ **Full performance**: all eight CPU cores are on, and benchmarks match Linux on the same tablet (104% single-core, 98% multi-core); Adreno 830 GPU acceleration at 120 Hz.
- ✍️ **Productivity kit**: touchscreen, pressure-sensitive stylus with tilt, and the keyboard cover all work; the trackpad takes three- and four-finger gestures for switching desktops and Mission Control.
- 📶 **Everyday features**: Wi‑Fi, six speakers, two microphones, auto-brightness, auto-rotation, USB PD charging, sleep and wake, front and rear cameras.
- 🇨🇳 **Ready out of the box**: Simplified Chinese with Pinyin input by default (switchable in System Settings), straight to the desktop with no setup assistant.
- 🔀 **Three systems side by side**: share the tablet with Android and Ubuntu, and switch from Ubuntu with one click on "Restart to macOS".
- 🔓 **Fully open source**: kernel patches, drivers, and build and install tools are all here; every external input is pinned by version and hash, and you build from source on your own computer.

## Status

✅ works　🟡 partly works　❌ not yet

| Status | Feature | Notes |
| :---: | --- | --- |
| ✅ | System | macOS 27.3 developer beta, boots straight to the desktop; runs arm64 apps, including ad-hoc signed ones |
| ✅ | Performance | All eight cores; about 14.8 GiB usable on the 16 GB model |
| ✅ | Storage | Installed on the tablet's internal storage; files persist across restarts |
| ✅ | Display and graphics | Adreno 830 acceleration, 120 Hz |
| ✅ | Brightness and rotation | Brightness control, auto-brightness; auto-rotation in all four directions, with touch following |
| ✅ | Touchscreen | Touch input |
| ✅ | Stylus | Writing with pressure and tilt; the stylus cannot be charged under macOS yet |
| ✅ | Keyboard cover | Keyboard, media keys, Caps Lock light, trackpad |
| ✅ | Trackpad gestures | Tap, drag, right click, scroll, zoom; three or four fingers switch desktops and open Mission Control, four-finger pinch shows the desktop |
| ✅ | USB-C peripherals | USB keyboards, mice and the like |
| ✅ | Wi‑Fi | 5 GHz WPA2 networks from the system Wi‑Fi menu |
| ✅ | Sound | Playback on six speakers; recording on the two built-in microphones, 48 kHz stereo |
| ✅ | Battery and charging | Battery level; 9 V fast charging from USB PD chargers. A computer's USB port is too weak and the battery still drains |
| ✅ | Sleep and wake | Wake with the power key, by opening the keyboard cover or on a timer; Wi‑Fi reconnects after wake; closing the cover turns the screen off |
| ✅ | Thermal protection | Hardware temperatures are read, and CPU frequency scaling keeps its overheating protection |
| ✅ | Camera | ErhaiCamera app takes photos with front and rear cameras (fixed focus); no video, and other apps cannot use the cameras |
| ✅ | Flashlight | Run `piano-torch on` or `piano-torch off` in Terminal |
| ✅ | Dual boot | Installed with Ubuntu, which starts by default; "Restart to macOS" from its menu |
| 🟡 | Bluetooth | Scans nearby devices; cannot pair keyboards, mice or headphones yet |
| 🟡 | Video playback | Hardware decoding is off by default; the CPU decodes in software, which plays but uses more power |
| ❌ | External displays | No output yet |
| ❌ | Stock 67 W fast charging, deep standby | Not done yet |
| ❌ | Apple Account, iCloud, App Store, online system updates, FileVault | They need a Mac's security chip, which this tablet lacks |
| ❌ | x86 apps | Only arm64 apps run |

**Next**: choosing the system at boot; stock 67 W fast charging and deep standby; external displays, Bluetooth pairing and stylus charging.

## Install

**What you need**

- A OnePlus Pad 2 Pro (model OPD2413), 512 GB, with an unlocked bootloader
- An x86_64 Linux computer with Docker and about 70 GiB of free disk space
- A free Apple Account, to download the Xcode SDKs and the Kernel Debug Kit (KDK) from Apple's developer site; where to put them is in [Build](docs/BUILD.en.md)
- A USB-C data cable

> Installing **erases all data on the tablet** (Android, Linux and macOS). Back it up first.

**Three steps**: put the tablet in fastboot and connect it with the cable. `DEVICE_SERIAL` is the serial number `fastboot devices` shows.

1. **Build the bundle** (about an hour, fully automatic). `--layout macos` installs macOS alone, `--layout dual` installs it next to Ubuntu:

   ```sh
   tools/build bundle --inputs /path/to/inputs --output /path/to/build --layout macos --serial DEVICE_SERIAL
   ```

2. **Install** (about ten minutes). Run it once without `--erase-android` to preview, then add it to execute. Before writing anything, the installer backs up the partition table and boot partitions to your computer:

   ```sh
   python3 tools/install --serial DEVICE_SERIAL --bundle /path/to/build/bundle-macos \
     --layout macos --work /path/to/private-install --erase-android
   ```

3. **Boot**: the tablet starts straight into the macOS desktop. The default account is `erhai` with password `yzddmr6`; change it right away in System Settings → Users & Groups.

Dual boot, upgrades and restoring Android are in [Install, upgrade and recovery](docs/INSTALL.en.md).

## FAQ

<details>
<summary><b>Does installing erase my data? Can I go back to Android?</b></summary>

It erases all user data of Android, Linux and macOS, so back up first. The stock bootloaders, firmware and Android system partitions are left alone, and before writing anything the installer backs up the partition table and boot partitions to your computer. Run `tools/install restore-android` with that backup to return to stock Android (you set it up again); see [Recovery](docs/INSTALL.en.md#recovery).

</details>

<details>
<summary><b>Why build it myself instead of downloading a ready system?</b></summary>

The bundle contains macOS system files and Apple components that only you can obtain from Apple on your own computer, and the kernel links GPL-licensed drivers with the APSL-licensed XNU. So the build output is for your own tablet only and cannot be distributed. The build is fully automatic: one command.

</details>

<details>
<summary><b>Can I use the App Store, iCloud and an Apple Account?</b></summary>

No. They depend on a Mac's security chip and Apple's secure boot, which this tablet lacks. You can install arm64 apps downloaded from developers' websites, including ad-hoc signed ones.

</details>

<details>
<summary><b>Which devices are supported?</b></summary>

Only the OnePlus Pad 2 Pro (OPD2413), 512 GB. The installer checks the model and the partition layout and refuses anything else, so it never writes to another device.

</details>

<details>
<summary><b>How do I upgrade later?</b></summary>

Build the bundle of the new version and run `tools/install update`: about two minutes. It replaces only this project's kernel and components and leaves your files and settings alone. A new macOS version needs a fresh install. See [Upgrade](docs/INSTALL.en.md#upgrade).

</details>

<details>
<summary><b>Something broke and the tablet won't boot. What now?</b></summary>

The stock bootloader is never changed, so fastboot is always reachable. An interrupted installation resumes from the same work directory. If macOS does not reach the desktop, the boot guard restarts the tablet 180 seconds after power-on, back to Ubuntu in a dual boot. See [Recovery](docs/INSTALL.en.md#recovery).

</details>

More questions in the [FAQ](docs/FAQ.en.md).

## How it works

```text
Your computer (Linux)
│  Inputs: macOS, SDKs and KDK downloaded from Apple, plus this repository
│
├─▶ tools/build    one command, about an hour, makes the bundle (for your own tablet only)
└─▶ tools/install  over a USB cable, about ten minutes, writes the macOS partitions
                       │
                       ▼
OnePlus Pad 2 Pro starts
│  Stock bootloaders (XBL → ABL, unlocked, unchanged); the stock Gunyah hypervisor stays at EL2
│
├─▶ Ubuntu: the default in a dual boot
│
└─▶ Board UEFI: started directly with macOS alone, or via "Restart to macOS" in Ubuntu; reads BOOT.BIN from the ESP
     └─▶ DarwinBoot: loads the kernel and drivers, builds the device tree from the board parameters
          └─▶ XNU kernel: Apple's open-source kernel plus this project's patches, at EL1
               └─▶ Native drivers: display, GPU, storage, touch, stylus, keyboard, Wi‑Fi, sound, sensors, power, cameras
                    └─▶ macOS desktop

Partitions: Android │ Linux (dual boot) │ macOS: ESP · system volume · Data
```

The drivers follow this tablet's mainline Linux port, [linux-sm8750](https://github.com/yzddmr6/linux-sm8750); the macOS system files are downloaded from Apple and assembled on your computer. Details in [Architecture](docs/ARCHITECTURE.en.md).

## Support and contact

This project is hard to maintain: a new chip and a closed system, where every driver is written from scratch and debugged on the device again and again, all on the author's own time and energy. If it helps you, you are welcome to scan the code and buy the author a coffee. Entirely voluntary, and thank you for your support!

Long technical articles and progress updates are on the WeChat official account; the chat group is on Xiaohongshu (RED), scan to join. For problems, please open an [issue](../../issues).

<div align="center">
<table>
<tr><th>Buy the author a coffee</th><th>WeChat: 熵减矩阵</th><th>Xiaohongshu: yzddmr6</th></tr>
<tr>
<td align="center"><img src="docs/images/sponsor-wechat.png" height="260" alt="WeChat tip code"></td>
<td align="center"><img src="docs/images/wechat-official-account.png" height="260" alt="WeChat official account: 熵减矩阵"></td>
<td align="center"><img src="docs/images/xiaohongshu.jpg" height="260" alt="Xiaohongshu: yzddmr6"></td>
</tr>
<tr><td align="center">Tip with WeChat</td><td align="center">Articles · progress</td><td align="center">Chat group · feedback</td></tr>
</table>
</div>

To contribute, read [CONTRIBUTING](CONTRIBUTING.en.md); for security issues see [SECURITY](SECURITY.en.md).

## Acknowledgements

This project stands on the shoulders of UniXNU, Leo Zhang's UniXNU-xiaomipad8pro, Droid-VM, Mesa (Turnip), SunUEFI and the community ports to SM8750 devices. Sources and licences in full are in [NOTICE](NOTICE).

## License

Original code is BSD-2-Clause-Patent, XNU patches APSL-2.0, code taken from Linux GPL-2.0-only, Mesa/Turnip patches MIT, project images CC-BY-4.0. The SPDX identifier in each file is authoritative; full texts are in [LICENSES/](LICENSES/), and third-party sources and the bundled stock firmware are described in [NOTICE](NOTICE). This repository ships source only; build output must not be distributed, see the [FAQ](docs/FAQ.en.md) for why.

## Disclaimer

<details>
<summary>By downloading, building, installing or using this project you confirm that you have read and agree to these terms (expand to read)</summary>

- This project is an experimental preview provided "as is", without warranty of any kind, express or implied, including but not limited to the warranties of merchantability, fitness for a particular purpose and non-infringement.
- Unlocking the bootloader, repartitioning and installing a third-party system carry risks, including total data loss, an unbootable tablet, a void warranty or other damage. Decide for yourself whether you accept these risks, and back up before installing.
- In no event shall the authors or contributors be liable for any direct or indirect damage arising from installing or using this project, and no after-sales support is provided.
- If you do not agree with these terms, do not install.
- This project is not affiliated with or endorsed by Apple, Qualcomm or OnePlus. macOS is a trademark of Apple Inc. This repository neither contains nor distributes Apple binaries or macOS system files; you obtain the system files from Apple locally, must comply with Apple's software license agreements when using them, and are responsible for confirming that you do.

</details>
