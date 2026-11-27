<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# 启动与安装

[English](BOOT.en.md)

首次安装从[安装说明](INSTALL.md)开始。

支持临时启动和从 Ubuntu 一次性启动 macOS。需要已解锁 Bootloader、专用 macOS 分区及本地构建的载荷；仅有小型启动镜像还不够。[构建说明](BUILD.md)包含完整依赖和系统卷入口。

## 临时启动

平板进入 fastboot 后，在电脑执行：

```sh
fastboot -s DEVICE_SERIAL boot /path/to/macos-boot.img
```

默认开发配置五分钟后自动回到 Ubuntu。只读配置使用临时 Data；`--persistent-data` 将 Data 保存在专用 `macos_data` 分区。`--esp` 配置从 `macos_esp` 的 `EFI/DARWIN/BOOT.BIN` 读取载荷。

## 共存入口

按[共存安装说明](../boot/select/README.md)生成合体镜像、封装 AVB、保留原启动三件套并安装 Ubuntu 菜单。常驻 macOS 使用 `--reset-after 0`，不设置定时结束；启动守卫在故障时返回默认 Ubuntu。合体入口默认 Ubuntu，菜单“重启到 macOS”只请求一次，复位后的下一次启动恢复默认选择。

Ubuntu 与 Android 通过已有的 `erhai-switch` 切换时，需要同步更新其 Ubuntu 存档；安装说明中的工具会保留原版 boot，并保持 Android 存档和另外两份启动组件。共存内核在面板已通电时继承固件设置的电压，Ubuntu 可从 macOS 普通重启后直接进入登录界面。

内部存储使用专门建立的 `macos_esp`、`macos_root`、`macos_data`。原厂引导链、B 槽和校准分区不作修改。构建产物包含本地取得的 Apple 和原厂组件，不随源码分发。
