<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
<div align="center">

# 一加平板 2 Pro 原生 macOS

**让 macOS 直接跑在骁龙 8 至尊版平板上。不是虚拟机，也不是远程桌面，是平板上实实在在的一个系统。**

[![release](https://img.shields.io/badge/release-v0.1.0_preview-orange)](CHANGELOG.md) ![macOS](https://img.shields.io/badge/macOS-27.3-lightgrey) [![license](https://img.shields.io/badge/license-BSD--2--Clause--Patent-blue)](LICENSES/)

[亮点](#亮点) · [支持状态](#支持状态) · [安装](#安装) · [常见问题](#常见问题) · [工作原理](#工作原理) · [赞助与交流](#赞助与交流) · [English](README.en.md)

</div>

> **预览版**：功能还在快速迭代。安装会清空平板上的数据，请先备份；使用前请读文末的[免责声明](#免责声明)。

适用于一加平板 2 Pro（海外名 OnePlus Pad 3），512 GB 版本。

## 亮点

- 🍎 **真·原生**：macOS 的内核直接驱动平板硬件，中间没有虚拟机。它和 Android、Linux 一样，是这台平板上的一个独立系统。
- ⚡ **性能拉满**：八个 CPU 核心全开，跑分和同一台平板上的 Linux 持平（单核 104%、多核 98%）；Adreno 830 GPU 硬件加速，120 Hz 高刷。
- ✍️ **生产力套装**：触屏、压感手写笔（支持倾斜）、键盘盖都能用；触控板支持三指、四指手势，切换桌面、调度中心随手就来。
- 📶 **日常够用**：Wi‑Fi、六扬声器、双麦克风、自动亮度、自动旋转、USB PD 充电、睡眠唤醒、前后摄拍照。
- 🇨🇳 **开箱即用**：默认简体中文，自带拼音输入法（可在系统设置里改成别的语言），开机直接进桌面，不用过设置向导。
- 🔀 **三系统共存**：可以和 Android、Ubuntu 装在同一台平板上，在 Ubuntu 里点一下“重启到 macOS”就能切过去。
- 🔓 **完全开源**：内核补丁、驱动、构建和安装工具都在这里，所有外部输入都钉住了版本和哈希，在自己的电脑上从源码构建。

## 支持状态

✅ 能用　🟡 部分能用　❌ 还不能用

| 状态 | 功能 | 说明 |
| :---: | --- | --- |
| ✅ | 系统 | macOS 27.3 开发者测试版，开机直接进桌面；能运行 arm64 应用，包括 ad-hoc 签名的应用 |
| ✅ | 性能 | 八核全开；16 GB 内存的机型可用约 14.8 GiB |
| ✅ | 存储 | 装在平板的内部存储上，文件重启后保留 |
| ✅ | 屏幕与图形 | Adreno 830 硬件加速，120 Hz 刷新 |
| ✅ | 亮度与旋转 | 亮度调节、自动亮度；四个方向自动旋转，触控方向跟着转 |
| ✅ | 触屏 | 触摸操作 |
| ✅ | 手写笔 | 书写，支持压感和倾斜；还不能在 macOS 下给笔充电 |
| ✅ | 键盘盖 | 键盘、媒体键、Caps Lock 指示灯、触控板 |
| ✅ | 触控板手势 | 轻点、拖移、右键、滚动、缩放；三指或四指切换桌面、打开调度中心，四指捏合显示桌面 |
| ✅ | USB-C 外设 | USB 键盘、鼠标等 |
| ✅ | Wi‑Fi | 用系统的 Wi‑Fi 菜单连接 5 GHz WPA2 网络 |
| ✅ | 声音 | 六个扬声器播放；内置双麦克风录音，48 kHz 双声道 |
| ✅ | 电池与充电 | 显示电量；USB PD 充电器 9 V 快充。电脑的 USB 口功率不够，接着也会掉电 |
| ✅ | 睡眠与唤醒 | 电源键、打开键盘盖或定时唤醒，唤醒后 Wi‑Fi 自动重连；合上键盘盖熄屏 |
| ✅ | 温度保护 | 读取硬件温度，CPU 调频保留过温保护 |
| ✅ | 相机 | 专用应用 ErhaiCamera，前后摄都能拍照（固定焦点）；不能录像，其他应用用不了摄像头 |
| ✅ | 手电筒 | 终端运行 `piano-torch on` 打开，`piano-torch off` 关闭 |
| ✅ | 双系统 | 和 Ubuntu 装在一起，默认进 Ubuntu，从菜单“重启到 macOS” |
| 🟡 | 蓝牙 | 能扫描周围的设备，还不能配对键盘、鼠标、耳机 |
| 🟡 | 视频播放 | 硬件解码默认关闭，由 CPU 软件解码，能播放但更耗电 |
| ❌ | 外接显示器 | 还不能输出画面 |
| ❌ | 原装 67 W 快充、深度待机 | 还没做 |
| ❌ | Apple 账户、iCloud、App Store、系统在线更新、FileVault | 依赖 Mac 的安全芯片，这台平板没有 |
| ❌ | x86 应用 | 只能运行 arm64 应用 |

**接下来**：开机时选择系统；原装 67 W 快充和深度待机；外接显示器、蓝牙配对、给手写笔充电。

## 安装

**你需要准备**

- 一加平板 2 Pro（型号 OPD2413）512 GB 版本，Bootloader 已解锁
- 一台 x86_64 Linux 电脑，装好 Docker，留出约 70 GiB 磁盘空间
- 一个免费的 Apple 账户，用来从 Apple 开发者网站下载 Xcode 的 SDK 和内核调试套件（KDK），放法见[构建](docs/BUILD.md)
- 一根 USB-C 数据线

> 安装会**清空平板上的全部数据**（Android、Linux、macOS），请先备份。

**三步装好**：让平板进入 fastboot，用数据线连上电脑。`DEVICE_SERIAL` 是 `fastboot devices` 显示的序列号。

1. **构建安装包**（约 1 小时，全自动）。`--layout macos` 只装 macOS，`--layout dual` 和 Ubuntu 组成双系统：

   ```sh
   tools/build bundle --inputs /path/to/inputs --output /path/to/build --layout macos --serial DEVICE_SERIAL
   ```

2. **安装**（约 10 分钟）。先去掉 `--erase-android` 预览一遍，确认无误再加上执行。写盘之前，安装器会把分区表和启动分区备份到电脑上：

   ```sh
   python3 tools/install --serial DEVICE_SERIAL --bundle /path/to/build/bundle-macos \
     --layout macos --work /path/to/private-install --erase-android
   ```

3. **开机**：直接进入 macOS 桌面。默认账户 `erhai`，口令 `yzddmr6`，装好后请立即在“系统设置 → 用户与群组”里修改。

双系统、升级和恢复 Android 见[安装、升级与恢复](docs/INSTALL.md)。

## 常见问题

<details>
<summary><b>安装会清空数据吗？还能装回 Android 吗？</b></summary>

会清空 Android、Linux、macOS 的全部用户数据，请先备份。原厂的引导程序、固件和 Android 系统分区不动；写盘之前，安装器会把分区表和启动分区备份到你的电脑上。用这份备份运行 `tools/install restore-android`，就能装回原厂 Android（需要重新设置一遍），见[恢复](docs/INSTALL.md#恢复)。

</details>

<details>
<summary><b>为什么要自己构建，不能直接下载装好的系统？</b></summary>

安装包里有 macOS 的系统文件和 Apple 的组件，只能由你在自己的电脑上从 Apple 获取；内核还把 GPL 许可的驱动和 APSL 许可的 XNU 链在了一起。所以构建产物只能给你自己的平板用，不能分发。好在构建是全自动的，只要一条命令。

</details>

<details>
<summary><b>能用 App Store、iCloud 和 Apple 账户吗？</b></summary>

不能。它们依赖 Mac 的安全芯片和 Apple 的安全启动，这台平板没有。应用可以从开发者网站下载 arm64 版本安装，包括只有 ad-hoc 签名的应用。

</details>

<details>
<summary><b>支持哪些机型？</b></summary>

只支持一加平板 2 Pro（OPD2413）512 GB 版本。安装器会核对机型和分区布局，不对就拒绝，不会在别的设备上写盘。

</details>

<details>
<summary><b>以后怎么升级？</b></summary>

构建新版本的安装包，运行 `tools/install update`，大约 2 分钟。它只换本项目的内核和组件，不动你的文件和设置。换新的 macOS 版本需要重新安装。见[升级](docs/INSTALL.md#升级)。

</details>

<details>
<summary><b>装坏了、开不了机怎么办？</b></summary>

原厂引导程序不会被改动，任何时候都能进 fastboot。安装中断可以用同一个工作目录续跑；macOS 没进桌面时，启动守护会在开机 180 秒时自动重启，双系统时回到 Ubuntu。见[恢复](docs/INSTALL.md#恢复)。

</details>

更多问题见 [FAQ](docs/FAQ.md)。

## 工作原理

```text
你的电脑（Linux）
│  输入：Apple 官方下载的 macOS 系统、SDK、KDK，加上本仓源码
│
├─▶ tools/build    一条命令，约 1 小时，生成安装包（只给你自己的平板用）
└─▶ tools/install  通过 USB 数据线，约 10 分钟，写入 macOS 分区
                       │
                       ▼
一加平板 2 Pro 开机
│  原厂引导程序（XBL → ABL，已解锁，不改动）；原厂 Gunyah 虚拟化层留在 EL2
│
├─▶ Ubuntu：双系统时默认进入
│
└─▶ 板级 UEFI：只装 macOS 时直接进入，双系统时在 Ubuntu 菜单点“重启到 macOS”；从 ESP 分区读取 BOOT.BIN
     └─▶ DarwinBoot：加载内核和驱动，按板级参数生成设备树
          └─▶ XNU 内核：Apple 开源的内核加上本项目的补丁，运行在 EL1
               └─▶ 原生驱动：显示、GPU、存储、触控、笔、键盘、Wi‑Fi、声音、传感器、电源、相机
                    └─▶ macOS 桌面

存储分区：Android │ Linux（双系统时）│ macOS：ESP · 系统卷 · Data
```

驱动对照这台平板的主线 Linux 移植 [linux-sm8750](https://github.com/yzddmr6/linux-sm8750) 编写；macOS 的系统文件在你的电脑上从 Apple 官方下载、组装。详见[架构](docs/ARCHITECTURE.md)。

## 赞助与交流

这个项目的维护难度很大：一颗新芯片、一个闭源系统，每个驱动都要从头写、反复上机调试，全靠作者个人的时间和精力。如果它对你有帮助，欢迎扫码请作者喝杯咖啡，完全自愿，感谢支持！

技术长文和进展动态在公众号；交流群在小红书，扫码进群交流。遇到问题请提 [Issue](../../issues)。

<div align="center">
<table>
<tr><th>请作者喝杯咖啡</th><th>公众号：熵减矩阵</th><th>小红书：yzddmr6</th></tr>
<tr>
<td align="center"><img src="docs/images/sponsor-wechat.png" height="260" alt="微信赞赏码"></td>
<td align="center"><img src="docs/images/wechat-official-account.png" height="260" alt="公众号：熵减矩阵"></td>
<td align="center"><img src="docs/images/xiaohongshu.jpg" height="260" alt="小红书：yzddmr6"></td>
</tr>
<tr><td align="center">微信扫码赞赏</td><td align="center">技术长文 · 进展动态</td><td align="center">进群交流 · 问题反馈</td></tr>
</table>
</div>

参与开发请读 [CONTRIBUTING](CONTRIBUTING.md)，安全问题见 [SECURITY](SECURITY.md)。

## 致谢

本项目站在这些项目的肩膀上：UniXNU、Leo Zhang 的 UniXNU-xiaomipad8pro、Droid-VM、Mesa（Turnip）、SunUEFI，以及各个 SM8750 设备的社区移植。完整的来源和许可见 [NOTICE](NOTICE)。

## 许可

原创代码采用 BSD-2-Clause-Patent，XNU 补丁采用 APSL-2.0，取自 Linux 的代码采用 GPL-2.0-only，Mesa/Turnip 补丁采用 MIT，项目图片采用 CC-BY-4.0。以每个文件的 SPDX 标识为准，全文在 [LICENSES/](LICENSES/)，第三方来源和随仓原厂固件的说明见 [NOTICE](NOTICE)。本仓只发源码，构建产物不得分发，原因见 [FAQ](docs/FAQ.md)。

## 免责声明

<details>
<summary>下载、构建、安装或使用本项目，即表示你已阅读并同意以下条款（点开阅读）</summary>

- 本项目是实验性的预览版，按“现状”提供，不附带任何明示或默示的担保，包括但不限于适销性、特定用途适用性和不侵权的担保。
- 解锁 Bootloader、重新分区和安装第三方系统都有风险，可能导致数据全部丢失、平板无法启动、失去保修，或带来其他损失。你需要自己判断是否接受这些风险，并在安装前自行备份。
- 无论在什么情况下，作者和贡献者都不对因安装或使用本项目而产生的任何直接或间接损失承担责任，也不提供售后支持。
- 不同意这些条款，请不要安装。
- 本项目与 Apple、Qualcomm、OnePlus 都没有关联，也没有得到它们的认可。macOS 是 Apple Inc. 的商标。本仓库不包含、也不分发 Apple 的二进制文件和 macOS 系统文件；系统文件由你在本地从 Apple 获取，使用时须遵守 Apple 的软件许可协议，是否符合由你自己确认。

</details>
