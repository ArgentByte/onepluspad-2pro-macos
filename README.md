<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# 一加平板 2 Pro 原生 macOS

[English](README.en.md)

在一加平板 2 Pro（海外名 OnePlus Pad 3，代号 `erhai`，骁龙 8 Elite / SM8750）上原生运行 macOS 的移植工程。

原生的意思是：macOS 的内核直接运行在平板的硬件上，和 Android、Linux 一样是这台平板的一个系统，不是在别的系统里开虚拟机。

**已能原生启动到 Finder 桌面。** 支持通过电脑临时启动，也支持从 Ubuntu 一次性进入 macOS；Data 保存到专用分区，复位后默认回到 Ubuntu。支持约 120 Hz 面板扫描、专用应用前后摄抓帧和手电；日用功能仍在开发。支持状态见 [docs/STATUS.md](docs/STATUS.md)，安装入口见 [docs/INSTALL.md](docs/INSTALL.md)，启动机制见 [docs/BOOT.md](docs/BOOT.md)。

## 构建

完整桌面构建入口是 `tools/build desktop --esp --persistent-data`。依赖获取、随仓通用固件和各组件产物见 [构建说明](docs/BUILD.md)；只需本项目与说明中列出的外部输入。

## 思路

- **启动**：不改动原厂引导链。解锁后由原厂 ABL 加载一个板级 UEFI，再由 DarwinBoot 加载内核。
- **内核**：Apple 公开的 XNU 源码加一组补丁，使用 4 KiB 页，运行在 EL1；高通的 Gunyah 留在 EL2。补丁在 [kernel/](kernel/)。
- **驱动**：独立的内核扩展，在 [drivers/](drivers/)。芯片通用的部分和这块板子的差异分开写，板级差异收在 [boards/](boards/) 的参数表和 `drivers/board/` 里。硬件事实对照这台平板的主线 Linux 移植（[linux-sm8750](https://github.com/yzddmr6/linux-sm8750)）。
- **系统**：macOS 的系统文件由构建工具从 Apple 的服务器下载并在本地组装。**本仓库不包含、也不分发任何 Apple 的文件。**

## 目录

| 目录 | 内容 |
| --- | --- |
| [pins/](pins/) | 所有外部输入的地址、版本和 SHA-256 |
| [kernel/](kernel/) | XNU 补丁序列和配置 |
| [firmware/](firmware/) | 板级 UEFI 与随仓型号通用固件 |
| [boot/](boot/) | 设备树生成和启动镜像打包 |
| [boards/](boards/) | 板级参数 |
| [drivers/](drivers/) | 内核扩展 |
| [userland/](userland/) | 图形和系统服务适配 |
| [image/](image/) | 系统卷和数据卷的组装配方 |
| [tools/](tools/) | 构建入口 |
| [docs/](docs/) | 构建、启动、状态、架构 |

## 你需要知道的

- 需要已解锁 Bootloader 的设备。任何刷写都有风险，请先读 [docs/BOOT.md](docs/BOOT.md)。
- 做不到的：Apple 账户、iCloud、App Store、系统在线更新、FileVault、运行 x86 应用。
- 本项目与 Apple、Qualcomm、OnePlus 均无关联。macOS 是 Apple Inc. 的商标。使用 macOS 须遵守 Apple 的软件许可协议。

## 致谢与许可

本项目建立在 UniXNU 及多个设备移植项目的成果之上，来源和许可见 [NOTICE](NOTICE)。

很多驱动和启动参数以 `Piano` / `piano-` 开头（例如 PianoVideo、PianoA830、`piano-video=6`、`kern.piano_bootargs`）。它们来自 Leo Zhang 的 [UniXNU-xiaomipad8pro](https://github.com/lenzhang/UniXNU-xiaomipad8pro)，piano 是小米平板 8 Pro 的代号；这台平板与一加平板 2 Pro 同为 Snapdragon 8 Elite（SM8750）。这些驱动按钉住的上游版本取源码、再打本项目的补丁，所以沿用上游的名字，以便继续合入上游的修复；本项目自己写的驱动用 `Erhai` 前缀。名字里的 piano 不表示它们只适用于小米平板。本仓库的原创代码以 BSD-2-Clause-Patent 许可；XNU 补丁以 APSL-2.0 许可；取自 Linux 的代码以 GPL-2.0-only 许可。每个文件以其文件头的 SPDX 标识为准，许可证全文在 [LICENSES/](LICENSES/)。

参与贡献请读 [CONTRIBUTING.md](CONTRIBUTING.md)。
