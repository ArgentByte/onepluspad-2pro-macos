<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# 启动与刷写

[English](BOOT.en.md)

**现在还没有可以启动的版本。** 本页在第一个能启动的版本出现时补全。

届时的原则：

- 需要已解锁 Bootloader 的设备；
- 先用 `fastboot boot` 临时启动，不写入任何分区；
- 不改动原厂引导链、另一个槽位和校准分区；
- 内部存储上只使用为 macOS 单独建立的分区。
