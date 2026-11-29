<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# 一加平板 2 Pro 原生 macOS

[English](README.en.md) · v0.1.0 · **预览版**

让 macOS 原生运行在一加平板 2 Pro（海外名 OnePlus Pad 3，骁龙 8 Elite）上。macOS 的内核直接驱动平板硬件，不经过虚拟机；它和 Android、Linux 一样，是这台平板上的一个系统。

> [!WARNING]
> **这是实验性的预览版，还不成熟，不建议作为主力系统使用。**
>
> - 安装会**清空平板上的全部数据**（Android、Linux、macOS 的用户数据）。开始之前，请自己备份好所有重要数据。
> - 刷机有让平板无法开机的风险，还可能影响保修。
> - 本项目按“现状”提供，没有任何担保。安装和使用的风险由你自己承担；造成数据丢失、设备损坏或其他损失，作者和贡献者都不承担责任，也不提供售后。
> - **不同意这些条件，请不要安装。** 完整条款见文末的[免责声明](#免责声明)。

<p align="center"><img src="docs/images/photo-desktop.jpg" alt="一加平板 2 Pro 运行 macOS" width="720"></p>

## 现在能做到什么

| 方面 | 状态 |
| --- | --- |
| 系统 | macOS 27.3 开发者测试版，开机直接进桌面；默认简体中文，带拼音输入法 |
| 性能 | 八核全开，CPU 单线程、多线程都与同机 Linux 相当；Adreno 830 硬件图形加速，120 Hz 屏幕 |
| 触控与输入 | 触屏、主动笔（压感、倾斜）、键盘盖（键盘、触控板）、USB 键鼠 |
| 显示 | 自动亮度、自动旋转、合盖熄屏 |
| 连接 | Wi‑Fi、USB-C 外设；蓝牙能扫描，还不能配对外设 |
| 声音 | 六扬声器、双麦克风 |
| 电源 | 电量显示、USB PD 充电、睡眠和唤醒 |
| 相机 | 前后摄拍照（专用应用）、手电筒 |

逐项说明见[支持状态](docs/STATUS.md)。

<p align="center">
  <img src="docs/images/screenshot-desktop.png" alt="桌面" width="32%">
  <img src="docs/images/photo-about.jpg" alt="关于本机" width="32%">
  <img src="docs/images/screenshot-safari.png" alt="Safari" width="32%">
</p>

**不能用**：Apple 账户、iCloud、App Store、系统在线更新、FileVault、x86 应用、外接显示器。视频目前用软件解码，播放视频比较耗电。

## 安装

> [!CAUTION]
> 安装会清空平板上的全部数据。请先备份。

你需要：

- 已解锁 Bootloader 的一加平板 2 Pro，512 GB 版本；
- 一台 x86_64 Linux 电脑，装有 Docker，留出约 70 GiB 磁盘空间，用来构建安装包；
- 一个 Apple 账户（免费的就行），用来从 Apple 开发者网站下载 Xcode 的 SDK 和内核调试套件（KDK）；
- 一根 USB-C 数据线。

步骤（把平板置于 fastboot，用数据线连上电脑）：

1. **构建安装包**。`--layout macos` 只装 macOS，`--layout dual` 和 Linux 双系统并存：

   ```sh
   tools/build bundle --inputs /path/to/inputs --output /path/to/build --layout macos --serial DEVICE_SERIAL
   ```

   macOS 的系统文件在这一步从 Apple 的服务器下载。构建途中会临时启动平板一次，只读取它的内存布局，不写任何东西。

2. **安装**。先不加 `--erase-android` 只读预览，确认无误再加上它执行。安装器先把分区表和启动分区备份到电脑上，再开始写盘：

   ```sh
   python3 tools/install --serial DEVICE_SERIAL --bundle /path/to/build/bundle-macos \
     --layout macos --work /path/to/private-install --erase-android
   ```

3. 装完开机直接进入 macOS 桌面。默认账户 `erhai`，口令 `yzddmr6`，请装好后立即在“系统设置 → 用户与群组”里修改。

完整步骤见[安装](docs/INSTALL.md)，升级见[升级](docs/UPGRADE.md)，恢复 Android 见[恢复](docs/RECOVERY.md)，常见问题见 [FAQ](docs/FAQ.md)。

## 工作原理

```
原厂引导程序（不改动） → 板级 UEFI → DarwinBoot → 本项目构建的 XNU 内核 → macOS
```

内核是 Apple 公开的 XNU 源码加上本项目的补丁。驱动对照这台平板的主线 Linux 移植（[linux-sm8750](https://github.com/yzddmr6/linux-sm8750)）编写。详见[架构](docs/ARCHITECTURE.md)；全部文档见[文档索引](docs/README.md)。

## 反馈与参与

遇到问题请提 [Issue](../../issues)，写明版本、安装方式和复现步骤；日志的取法见 [FAQ](docs/FAQ.md)。参与开发请读 [CONTRIBUTING](CONTRIBUTING.md)，安全问题见 [SECURITY](SECURITY.md)。

## 致谢

本项目站在这些项目的肩膀上：UniXNU、Leo Zhang 的 UniXNU-xiaomipad8pro、Droid-VM、Mesa（Turnip）、SunUEFI，以及各个 SM8750 设备的社区移植。完整的来源和许可见 [NOTICE](NOTICE)。以 `Piano` 开头的驱动沿用 UniXNU-xiaomipad8pro 的名字（piano 是小米平板 8 Pro 的代号，两台平板是同一颗芯片），来历见[架构](docs/ARCHITECTURE.md#名字的来历)。

## 免责声明

- 本项目是实验性的预览版，按“现状”提供，不附带任何明示或默示的担保，包括但不限于适销性、特定用途适用性和不侵权的担保。
- 解锁 Bootloader、重新分区和安装第三方系统都有风险，可能导致数据全部丢失、平板无法启动、失去保修，或带来其他损失。你需要自己判断是否接受这些风险，并在安装前自行备份。
- 无论在什么情况下，作者和贡献者都不对因安装或使用本项目而产生的任何直接或间接损失承担责任，也不提供售后支持。
- 下载、构建、安装或使用本项目，即表示你已阅读并同意以上条款。**不同意，请不要安装。**
- 本项目与 Apple、Qualcomm、OnePlus 都没有关联，也没有得到它们的认可。macOS 是 Apple Inc. 的商标。本仓库不包含、也不分发 Apple 的二进制文件和 macOS 系统文件；系统文件由你在本地从 Apple 获取，使用时须遵守 Apple 的软件许可协议，是否符合由你自己确认。

## 许可

本项目的原创代码采用 BSD-2-Clause-Patent，XNU 补丁采用 APSL-2.0，取自 Linux 的代码采用 GPL-2.0-only，Mesa/Turnip 补丁采用 MIT，项目照片采用 CC-BY-4.0（照片里屏幕上的 macOS 界面和壁纸版权仍属 Apple）。以每个文件头或同名 `.license` 里的 SPDX 标识为准，全文在 [LICENSES/](LICENSES/)，第三方来源见 [NOTICE](NOTICE)。

随仓提供的原厂固件取自一加 C.34 OTA，标为 `LicenseRef-OnePlus-C34-Stock`：它只记录来源，不授予任何权利；没有找到允许再分发的许可，权利人要求时移除。

本仓只发源码。构建产物（BOOT.BIN、内核集合、系统卷、安装包）含 Apple 的文件，并把 GPL-2.0-only 驱动和 APSL-2.0 的 XNU 链在一起，只供自己的平板使用，不得分发。
