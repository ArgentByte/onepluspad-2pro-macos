<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Support status

[中文](STATUS.md)

This page describes the current support scope: ✅ for supported features, 🟡 for missing features with the limitation stated.

OnePlus Pad 2 Pro (`erhai`), macOS 27.3 development build.

| Capability | Status |
| --- | --- |
| Native boot | ✅ XNU runs directly with all eight CPU cores; usable memory follows the target memory map, about 14.8 GiB on the 16 GB model |
| System root volume | ✅ macOS is read from internal UFS storage |
| Desktop and graphics | ✅ Finder desktop, menu bar and Dock, rendered by the Adreno 830 GPU |
| Native arm64 applications | ✅ Command-line programs and AppKit windows, including ad-hoc signed applications |
| Touch controller and HID integration | ✅ Controller initialization, firmware communication and input driver integration |
| Temperature monitoring | ✅ Hardware temperature readings |
| Temporary boot and return | ✅ Boots from a computer through fastboot and returns to Ubuntu after a timed reset |
| Finder windows and keyboard input | ✅ USB keyboard input opens Finder windows |
| USB debug and networking | ✅ Live kernel logs, userspace serial console, keyboard and pointer input, and CDC-NCM file transfer |
| Saved data and persistent installation | ✅ Persistent dedicated Data; Ubuntu can select macOS once, with Ubuntu as the default after reset |
| Wi-Fi networking | ✅ 5 GHz WPA2, association through the system interface, DHCP, DNS, and HTTPS access |
| Speaker output | ✅ Native system audio output, six amplifiers, and repeated playback/stop |
| Battery status | ✅ System battery level, external power connection, and net charging/discharging state |
| Sustained charging while in use | 🟡 Input from the current computer USB connection does not cover system load |
| Backlight controls | ✅ System brightness control, synchronized dual backlights, and display off/on |
| Keyboard cover | ✅ Keyboard, media keys and Caps state synchronization; touchpad pointer, clicks and two-finger scrolling |
| Microphones | ✅ Built-in dual microphones and 48 kHz stereo system recording |
| Advanced touchpad gestures | 🟡 Not integrated |
| Suspend, Bluetooth, external displays, video decoding, cameras and pen | 🟡 Not integrated |

The default development configuration returns to Ubuntu after five minutes. The continuing configuration uses a boot guard without a fixed session timeout. System files and boot images are generated locally; this repository does not distribute Apple binaries.
