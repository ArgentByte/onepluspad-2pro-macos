<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# 支持状态

[English](STATUS.en.md)

本页只记录已经在真机上能用的能力：能用记 ✅，缺功能记 🟡 并写明缺什么。

一加平板 2 Pro（`erhai`），macOS 27.3 开发版本。

| 能力 | 状态 |
| --- | --- |
| 原生启动 | ✅ XNU 直接运行，八个 CPU 核心启用；按目标内存图接管可用内存，16 GB 机型约 14.8 GiB |
| 系统根卷 | ✅ 从内部 UFS 读取 macOS 系统 |
| 桌面与图形 | ✅ Finder 桌面、菜单栏、Dock，Adreno 830 GPU 渲染 |
| 原生 arm64 应用 | ✅ 命令行程序与 AppKit 图形窗口，包括 ad-hoc 签名应用 |
| 触控控制器与 HID 接入 | ✅ 控制器初始化、固件通信与输入驱动接入 |
| 温度监测 | ✅ 硬件温度读数 |
| 临时启动与返回 | ✅ 电脑通过 fastboot 临时启动，定时复位后返回 Ubuntu |
| Finder 窗口与键盘输入 | ✅ USB 键盘输入可打开 Finder 窗口 |
| USB 调试与网络 | ✅ 实时内核日志、用户态串口、键鼠输入及 CDC-NCM 文件传输 |
| 数据保存与共存安装 | ✅ 专用 Data 持久保存；Ubuntu 可一次性选择 macOS，复位默认回 Ubuntu |
| Wi-Fi 联网 | ✅ 5 GHz WPA2、系统接口关联、DHCP、DNS 与 HTTPS访问 |
| 声音、电量与背光控制、键盘盖 | 🟡 尚未接入 |
| 待机、蓝牙、外屏、硬解、相机、笔 | 🟡 尚未接入 |

默认开发配置运行五分钟后自动返回 Ubuntu；常驻配置使用启动守卫，不设置定时结束。系统文件与启动镜像在本地生成，本仓库不分发 Apple 二进制文件。
