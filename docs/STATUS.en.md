<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Support status

[中文](STATUS.md)

This page shows what v0.1.0 supports on the OnePlus Pad 2 Pro: ✅ works; 🟡 works only in part, with what is missing. How each item is implemented is in [architecture](ARCHITECTURE.en.md#how-each-subsystem-is-implemented).

## Features

| Feature | Status |
| --- | --- |
| System | ✅ macOS 27.3 developer beta, boots straight to the desktop. Runs arm64 command-line programs and graphical apps, including ad-hoc signed apps; x86 apps do not run |
| Performance | ✅ All eight CPU cores enabled; single-threaded about 104% and multi-threaded about 98% of Linux on the same tablet. About 14.8 GiB usable on the 16 GB memory model |
| Storage | ✅ macOS is installed on the tablet's internal storage; files persist across restarts |
| Dual boot | ✅ Can share the tablet with Ubuntu. The tablet boots Ubuntu by default; click “Restart to macOS” in Ubuntu's application menu to start macOS once, and the next restart returns to Ubuntu. There is no menu for choosing a system at power-on yet |
| Screen and graphics | ✅ Adreno 830 GPU hardware acceleration, 120 Hz refresh |
| Touchscreen | ✅ Touch input |
| Active pen | ✅ Writing with pressure and tilt. The pen cannot be charged under macOS yet |
| Keyboard cover | ✅ Keyboard, media keys, Caps Lock light, touchpad |
| Touchpad gestures | ✅ Tap to click, double-tap to drag, two-finger tap for right-click, two-finger scroll, two-finger pinch to zoom; three- or four-finger swipe to switch desktops or swipe up for Mission Control, four-finger pinch to show the desktop |
| USB-C peripherals | ✅ USB keyboards, mice and similar devices |
| Wi‑Fi | ✅ Join 5 GHz WPA2 networks from the system Wi‑Fi menu |
| Bluetooth | 🟡 Scans nearby Bluetooth Low Energy devices; pairing Bluetooth peripherals (keyboards, mice, headphones) is not available yet |
| Speakers | ✅ System sound through all six speakers |
| Microphones | ✅ Recording from the two built-in microphones, 48 kHz stereo |
| Brightness | ✅ System brightness control and auto-brightness |
| Auto-rotation | ✅ Rotates to all four orientations; touch follows the rotation |
| Battery and charging | ✅ Battery level and charging state; 9 V fast charging from USB PD chargers. A computer USB port (5 V, 0.5 A) does not supply enough power, so the battery still drains. The original 67 W fast charging is not supported yet |
| Sleep and wake | ✅ System sleep; wake with the power key, by opening the keyboard cover, or on a timer, and Wi‑Fi reconnects after waking; the screen turns off when the keyboard cover closes. The more power-saving deep standby is not available yet |
| Temperature | ✅ The system reads hardware temperatures; CPU frequency scaling keeps thermal protection |
| Cameras | ✅ Take photos with the dedicated ErhaiCamera app (in the Applications folder), front and rear, fixed focus, saved as PNG. No autofocus, no video recording, and other apps cannot use the cameras |
| Torch | ✅ The rear flash works as a torch: run `piano-torch on` in Terminal to switch it on and `piano-torch off` to switch it off. 400 mA by default, up to 1000 mA |
| Video playback | 🟡 Hardware video decoding still has problems and is off by default. Video is decoded in software by the CPU; it plays, but uses more power |
| External displays | 🟡 No picture output to external displays yet |

## Not available

- Apple Account, iCloud, the App Store, online system updates. See the [FAQ](FAQ.en.md#why-the-app-store-icloud-and-apple-account-do-not-work) for why.
- FileVault disk encryption.
- x86 apps.

## Known limitations

- The installer supports only the 512 GB model.
- The aerial lock-screen wallpaper is decoded in software and uses a lot of power; see the [FAQ](FAQ.en.md#why-video-and-the-aerial-lock-screen-use-so-much-power).
- With dual boot, Ubuntu's kernel package is held at its current version and does not follow Ubuntu upgrades; changing the kernel requires rebuilding the dual-boot entry for the new kernel first, see the [coexistence entry](../boot/select/README.en.md#preserve-switching-between-android-ubuntu-and-macos).

## Planned

Roughly in this order, with no promised version:

- choosing the system at power-on;
- the original 67 W fast charging and deep standby;
- external displays, pairing Bluetooth peripherals and charging the pen.
