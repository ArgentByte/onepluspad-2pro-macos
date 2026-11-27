<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# 固定输入

[English](README.en.md)

Git 输入以 URL 和提交固定，下载文件以 SHA-256 固定。SDK settings 哈希只覆盖 SDKSettings.json，不代表整个 SDK。Apple 输入留在仓外。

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

kernel-build.lock.toml 固定的 builder 通过自身锁文件固定 NativeMetal、metal2vulkan、Rust 及构建依赖；沿用该提交的传递锁，不重复维护第二份。两份组件锁当前位于 [boot/select/sources.lock.toml](../boot/select/sources.lock.toml) 和 [firmware/ufs-loader/sources.lock.toml](../firmware/ufs-loader/sources.lock.toml)。

stock-license-status.lock.toml 为现有固件、音频和背光清单补充逐成员再分发状态。许可未知不等于获得授权。
