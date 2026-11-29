<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# 升级

[English](UPGRADE.en.md)

已经装好的系统换成新版本，用 `tools/install update`。它只换启动载荷，不擦 Android，不写系统卷和 Data，不改分区表；你的文件和设置都留着。

## 升级会换什么

| 内容 | 升级时 |
| --- | --- |
| ESP 上的 `BOOT.BIN` 和 `VERSION` | 换成新版本：内核、驱动和项目自己的组件都在 `BOOT.BIN` 里 |
| `boot_a` | 只在新安装包的启动镜像和平板上的不同时才写 |
| ESP 上的其他固件和校准文件 | 保留 |
| 系统卷（`macos_root`）、Data（你的文件和设置）、Android、分区表 | 不动 |

项目自己的组件（图形插件、Wi‑Fi 和蓝牙服务、相机应用、命令行工具、外设固件）装在 `BOOT.BIN` 里的只读项目映像中，和内核一起更换；Data 卷只放你的数据和设置。项目的程序在 `/opt/erhai` 下，`/usr/local/bin` 里的命令和“应用程序”里的应用是指向它的链接，每次启动时自动核对。`/Applications`、`/usr/local/bin`、`/Library/LaunchDaemons` 这些目录照常可写。从更早的版本升级时，旧版本留在这些目录里的项目文件，会在第一次启动时移到 `/private/var/db/erhai-relocated/`，不会删除。`VERSION` 里的 `project_sha256` 是这份映像的标识，`update` 会显示升级前后的值。

## 什么时候能用

- 新安装包系统卷里的程序和 Data 容量必须和已装的一样。安装器按 `VERSION` 里系统卷的代码身份（全部程序的代码签名哈希）、构建输入（Apple 系统映像、系统卷里的文件和组装脚本）和 Data 长度核对，不要求系统卷镜像逐字节相同：重新克隆仓库、换构建目录重建之后，仍可直接升级，不用重装、不清数据。不一样就拒绝，什么都不写；换系统卷或者改 Data 容量不属于升级，要重新[安装](INSTALL.md)。
- 已装系统的 ESP 上没有可识别的 `VERSION` 时拒绝，不猜兼容性。
- 双系统时，安装器只在 `boot_a` 是这个安装包里 Ubuntu 内核的共存入口时才更新它。Ubuntu 的内核升级过、或者当前切到了 Android，就停下，什么都不写；先切回 Ubuntu，或者换用按当前内核构建的安装包。

## 步骤

1. 按[安装](INSTALL.md#1-准备安装包)构建新版本的安装包，布局和 Data 容量与已装的一致。
2. 让平板进入 fastboot，方法见[恢复](RECOVERY.md#平板开不了机)。
3. 先预览，再执行：

   ```sh
   python3 tools/install update --serial DEVICE_SERIAL --bundle /path/to/new-bundle \
     --work /path/to/private-update
   python3 tools/install update --serial DEVICE_SERIAL --bundle /path/to/new-bundle \
     --work /path/to/private-update --execute
   ```

   两条命令都会先显示已装的版本和新版本。第一条只预览；第二条才执行。**update 不擦 Android，不写系统卷和 Data，不改分区表。** 旧写法 `--erase-android` 在这里和 `--execute` 等效。ESP 上没有传感器校准包时，update 会再读一次并补写。

4. 完成后平板自动重启，进入新版本。

执行时，安装器先把旧的 `BOOT.BIN`、`VERSION` 和要替换的 `boot_a` 备份到 `--work/update-backup/`，再把新文件传进 RAM 安装环境核对，然后通过 USB 串口在 ESP 上先写 `.NEW` 文件、同步、改名、卸载。`boot_a` 只在完整镜像的哈希变了时才用 fastboot 写入。

## 回退

保留旧的安装包和 `--work/update-backup/`。新版本有问题时，用旧安装包再运行一次 `update`，换回旧的 `BOOT.BIN`。

## 查看版本

- 终端运行 `ioreg -p IODeviceTree -n chosen -r -l`，看 `system-firmware-version`（项目版本和提交号）。
- `uname -v` 显示内核的项目版本。
- `/Library/Application Support/onepluspad-2pro-macos/VERSION` 记着项目版本、提交号和构建日期。

详见[系统版本与许可](SYSTEM-IDENTITY.md)。
