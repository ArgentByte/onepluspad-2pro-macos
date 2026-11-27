<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Pinned inputs

[中文](README.md)

Git inputs are pinned by URL and commit; downloaded files by SHA-256. SDK settings hashes cover only SDKSettings.json, not the entire SDK. Apple inputs stay outside this repository.

- [apple.lock.toml](apple.lock.toml)
- [audio-input.lock.toml](audio-input.lock.toml)
- [audio.lock.toml](audio.lock.toml)
- [backlight.lock.toml](backlight.lock.toml)
- [bluetooth.lock.toml](bluetooth.lock.toml)
- [camera.lock.toml](camera.lock.toml)
- [dp.lock.toml](dp.lock.toml)
- [firmware.lock.toml](firmware.lock.toml)
- [image-tools.lock.toml](image-tools.lock.toml)
- [kernel-build.lock.toml](kernel-build.lock.toml)
- [kernel.lock.toml](kernel.lock.toml)
- [keyboard.lock.toml](keyboard.lock.toml)
- [linux-build.lock.toml](linux-build.lock.toml)
- [memory.lock.toml](memory.lock.toml)
- [power.lock.toml](power.lock.toml)
- [sensors.lock.toml](sensors.lock.toml)
- [stock-license-status.lock.toml](stock-license-status.lock.toml)
- [usb-host.lock.toml](usb-host.lock.toml)
- [usb-network.lock.toml](usb-network.lock.toml)
- [vendor-firmware.lock.toml](vendor-firmware.lock.toml)
- [video.lock.toml](video.lock.toml)
- [wifi.lock.toml](wifi.lock.toml)
- [linux-toolchain-debs.sha256](linux-toolchain-debs.sha256)

The builder pinned in kernel-build.lock.toml supplies its own locks for NativeMetal, metal2vulkan, Rust and build dependencies. Follow that fixed builder and its lockfiles; do not maintain a second copy of those pins. Two component locks currently live at [boot/select/sources.lock.toml](../boot/select/sources.lock.toml) and [firmware/ufs-loader/sources.lock.toml](../firmware/ufs-loader/sources.lock.toml).

stock-license-status.lock.toml supplements the existing firmware, audio and backlight manifests with per-member redistribution status. Unknown permission is not a license grant.
