<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# 架构

[English](ARCHITECTURE.en.md)

```
原厂 XBL / TZ / Gunyah → ABL（已解锁，不改动）
  → 板级 UEFI（firmware/）
  → DarwinBoot：加载内核集合，由板级参数生成设备树（boot/、boards/）
  → XNU，EL1，4 KiB 页（kernel/）
  → 内核扩展（drivers/）
  → macOS 用户态（userland/、image/）
```

- **Gunyah 留在 EL2。** 这些设备上拿不到 EL2，所以不运行 Apple 原版的 16 KiB 页内核，而是从公开的 XNU 源码构建。
- **芯片通用与板级分开。** `drivers/soc/` 对所有 SM8750 板子通用，板级差异只出现在 `boards/<板>/board.toml` 和 `drivers/board/<板>/`。
- **硬件事实来自 Linux 移植。** 地址、时序、上电顺序对照同设备的主线 Linux 驱动和设备树。
