<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Support status

[中文](STATUS.md)

This page describes the current support scope: ✅ for supported features, 🟡 for missing features with the limitation stated.

OnePlus Pad 2 Pro (`erhai`), macOS 27.3 development build.

| Capability | Status |
| --- | --- |
| Native boot | ✅ XNU runs directly with all eight CPU cores; usable memory follows the target memory map, about 14.8 GiB on the 16 GB model |
| System root volume | ✅ macOS is read from internal UFS storage |
| Desktop and graphics | ✅ Finder desktop, menu bar and Dock, rendered by the Adreno 830 GPU with native DPU zero-copy flips and neutral PCC color matrix; measured panel scan rate about 119.876 Hz (not an application frame-rate claim) |
| Native arm64 applications | ✅ Command-line programs and AppKit windows, including ad-hoc signed applications; original CotEditor completed keyboard editing and saving on the installed system |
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
| Backlight and auto-brightness | ✅ System brightness control, synchronized dual backlights, ambient-light automatic brightness, and display off/on |
| Auto-rotation | ✅ Accelerometer-driven four-edge screen rotation with synchronized touch coordinate mapping |
| Keyboard cover | ✅ Keyboard, media keys, Caps state synchronization and sleep quiescing; touchpad pointer, clicks and two-finger scrolling |
| Microphones | ✅ Built-in dual microphones and 48 kHz stereo system recording |
| Suspend and wake | ✅ `s2idle` system sleep with power-key, hall-lid and timer wake, plus automatic Wi-Fi rejoin |
| Bluetooth | ✅ WCN7860 firmware bring-up, HCI transport and BLE scan integration |
| Hardware video decoding | ✅ Resident Iris VPU 3.5 sessions for bounded 1080p H.264/HEVC decoding with VideoToolbox integration |
| USB-C host mode | ✅ Type-C UCSI role notifications and xHCI host controller loan/return switching |
| Advanced touchpad gestures | 🟡 Recognition and controls integrated |
| Cameras | ✅ Fixed-focus front/rear PNG capture through `ErhaiCamera.app` / `erhai-camera`; autofocus, recording and system-wide camera interfaces are not provided |
| Torch | ✅ Rear four-channel on/off, with register readback for 100 mA activation and shutdown |
| Active pen | 🟡 HID and scan controls integrated |
| External displays | 🟡 USB-C port state is available; actual DP link training and external scanout remain unimplemented |
| Standard PD fast charging | 🟡 Fixed 9 V, contract current limits and rollback policy integrated; models and idle policy on a computer SDP passed |


The default development configuration returns to Ubuntu after five minutes. The continuing configuration uses a boot guard without a fixed session timeout. System files and boot images are generated locally; this repository does not distribute Apple binaries.
