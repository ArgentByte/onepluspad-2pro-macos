<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# macos-sm8750

[English](README.en.md)

在骁龙 8 Elite（SM8750）平板上原生运行 macOS 的移植工程。

| 设备 | 代号 | 状态 |
| --- | --- | --- |
| 一加平板 2 Pro / OnePlus Pad 3 | `erhai` | 开发中，尚不能启动 |
| 小米平板 8 Pro | `piano` | 计划中 |

**现在还不能用。** 仓库处于早期开发阶段，下面的结构已经定好，内容在逐步填入。支持状态见 [docs/STATUS.md](docs/STATUS.md)，它只写已经在真机上能用的能力。

## 思路

- **启动**：不改动原厂引导链。解锁后由原厂 ABL 加载一个板级 UEFI，再由 DarwinBoot 加载内核。
- **内核**：Apple 公开的 XNU 源码加一组补丁，使用 4 KiB 页，运行在 EL1；高通的 Gunyah 留在 EL2。补丁在 [kernel/](kernel/)。
- **驱动**：独立的内核扩展，在 [drivers/](drivers/)。芯片通用的部分只写一份，板级差异收在 [boards/](boards/) 的参数表和 `drivers/board/` 里。硬件事实对照同设备的主线 Linux 移植（[linux-sm8750](https://github.com/yzddmr6/linux-sm8750)）。
- **系统**：macOS 的系统文件由构建工具从 Apple 的服务器下载并在本地组装。**本仓库不包含、也不分发任何 Apple 的文件。**

## 目录

| 目录 | 内容 |
| --- | --- |
| [pins/](pins/) | 所有外部输入的地址、版本和 SHA-256 |
| [kernel/](kernel/) | XNU 补丁序列和配置 |
| [firmware/](firmware/) | 板级 UEFI |
| [boot/](boot/) | 设备树生成和启动镜像打包 |
| [boards/](boards/) | 每块板子的参数 |
| [drivers/](drivers/) | 内核扩展 |
| [userland/](userland/) | 图形和系统服务适配 |
| [image/](image/) | 系统卷和数据卷的组装配方 |
| [tools/](tools/) | 构建入口 |
| [docs/](docs/) | 构建、启动、状态、架构 |

## 你需要知道的

- 需要已解锁 Bootloader 的设备。任何刷写都有风险，请先读 [docs/BOOT.md](docs/BOOT.md)。
- 做不到的：Apple 账户、iCloud、App Store、系统在线更新、FileVault、运行 x86 应用。
- 本项目与 Apple、Qualcomm、OnePlus、小米均无关联。macOS 是 Apple Inc. 的商标。使用 macOS 须遵守 Apple 的软件许可协议。

## 致谢与许可

本项目建立在 UniXNU 及多个设备移植项目的成果之上，来源和许可见 [NOTICE](NOTICE)。本仓库的原创代码以 BSD-2-Clause-Patent 许可；XNU 补丁以 APSL-2.0 许可；取自 Linux 的代码以 GPL-2.0-only 许可。每个文件以其文件头的 SPDX 标识为准，许可证全文在 [LICENSES/](LICENSES/)。

参与贡献请读 [CONTRIBUTING.md](CONTRIBUTING.md)。
