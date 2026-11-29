<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# 恢复

[English](RECOVERY.en.md)

本页讲出了问题以后怎么回来。先看平板停在哪，再按对应的一节做。几乎所有恢复都要用到安装时存在电脑上的备份，所以先读[备份放在哪](#备份放在哪)。

| 现象 | 看哪一节 |
| --- | --- |
| 平板停在 fastboot，或者开机后自己重启、进不了桌面 | [平板开不了机](#平板开不了机) |
| 安装中途停下 | [安装中途停下](#安装中途停下) |
| 双系统，想回到 Ubuntu | [双系统时回 Ubuntu](#双系统时回-ubuntu) |
| 不想用了，想回原厂 Android | [恢复 Android](#恢复-android) |

## 备份放在哪

安装和升级时，安装器把备份存在电脑上 `--work` 指定的目录里：

| 位置 | 内容 | 什么时候用 |
| --- | --- | --- |
| `backup/gpt.bin`、`backup/table.txt`、`backup/backup.json` | 安装前的分区表和它的记录 | 恢复 Android 时还原分区表 |
| `backup/current/` | 安装前 A 槽的 `boot_a.img`、`init_boot_a.img`、`vendor_boot_a.img` | 分区表还没改时回到原来的系统 |
| `backup/android/` | 原厂 Android 的这三个启动分区 | 恢复 Android；双系统装 Linux 之前启动 Android |
| `install-state.json` | 安装做到了哪一步 | 安装中断后续跑 |
| `update-backup/` | 升级前的 `BOOT.BIN`、`VERSION`，以及被替换的 `boot_a` | 升级以后出问题时对照、回退 |

要保留的：每次安装和升级的整个 `--work` 目录，以及对应的安装包（恢复时要用里面的 RAM 安装环境 `installer.img`）。每次安装都用新的 `--work`，不要覆盖旧的备份。这些备份只有分区表和启动分区，**不含你的文件**。

## 平板开不了机

**进 fastboot**：用解锁 Bootloader 时进入 fastboot 的方法；已装 Ubuntu 时，也可以在 Ubuntu 里运行 `sudo reboot bootloader`。平板完全没有反应时，长按电源键强制重启。

**macOS 没进桌面**：启动守卫在开机 180 秒时检查桌面是否已经启动，没有就重启平板。双系统时重启后回到 Ubuntu。只装 macOS 时，重启后会再次启动 macOS；连续进不了桌面，就进 fastboot 按下面处理。

平板停在 fastboot 时可以：

- **刚升级完出的问题**：用旧安装包运行一次 `update`，换回旧版本，见[升级的回退](UPGRADE.md#回退)。
- **先看看平板现在的状态**：下面的命令只读，启动 RAM 安装环境核对机型、打印当前分区表，然后回到 fastboot，不写盘。

  ```sh
  python3 tools/install inspect --serial DEVICE_SERIAL \
    --installer-image /path/to/bundle/installer.img
  ```

- **回到原厂 Android**：见[恢复 Android](#恢复-android)。会清空数据。
- **重新安装**：按[安装](INSTALL.md)重来一遍，用新的 `--work`。会清空数据。

## 安装中途停下

安装器出错就停下，不重试写盘。按停下的位置处理：

- **分区表还没改**：原来的系统还在，只是 `boot_a` 换成了 RAM 安装环境，所以每次重启都会进它、再回到 fastboot。把备份的 `boot_a` 刷回去就回到原来的系统：

  ```sh
  fastboot -s DEVICE_SERIAL flash boot_a /path/to/private-install/backup/current/boot_a.img
  fastboot -s DEVICE_SERIAL reboot
  ```

  不确定分区表有没有改，先运行上面那条只读命令，它会打印当前的分区表。

- **分区表已经改好，擦除或刷写没做完**：用同一个安装包和同一个 `--work` 运行 `resume`，见[中断后续跑](INSTALL.md#中断后续跑)。
- **分区表没写完整**：`resume` 会拒绝。当前分区表仍能通过检查时，按下面的[恢复 Android](#恢复-android) 还原保存的分区表；否则不要再写任何分区，保留整个 `--work` 目录，提 Issue 并附上安装器的完整输出。

## 恢复 Android

把平板恢复成安装前的分区表和原厂 Android。**会擦除 `userdata` 和 `metadata`。**

平板在 fastboot 时，先去掉执行开关查看恢复计划，再执行：

```sh
python3 tools/install restore-android --serial DEVICE_SERIAL \
  --installer-image /path/to/installer.img --backup /path/to/private-install/backup \
  --erase-android
```

工具核对备份所属设备、磁盘与保留分区，先回 fastboot 把 RAM 安装器写入 `boot_a`，重新临时启动它恢复保存的 GPT，再通过 fastboot 擦除 `userdata` 和 `metadata`、恢复原厂 A 槽三件套（`boot_a` 最后写），然后启动 Android。恢复的是**安装前保存的分区表**；若备份来自双系统或三系统，相关分区仍会存在。不会恢复已擦除的 Android 文件，也不会恢复之前的 Linux/macOS 文件系统。启动后重新完成 Android 设置；保留解锁状态和主机备份。

恢复三件套是唯一写 `init_boot_a`、`vendor_boot_a` 的操作。

## 双系统时回 Ubuntu

- **从 macOS 回 Ubuntu**：正常重启就行。共存入口默认进 Ubuntu，“重启到 macOS”只管下一次启动。
- **macOS 起不来**：启动守卫重启平板后回到 Ubuntu，见[平板开不了机](#平板开不了机)。
- **Ubuntu 里进不了 macOS 了**：Ubuntu 的内核包 `erhai-kernel` 升级时会换掉共存入口。安装“重启到 macOS”菜单时它被固定在当前版本，不要解除固定；要换内核，先基于新内核重新构建共存入口，见[共存入口](../boot/select/README.md#保留-androidubuntu-与-macos-的切换入口)。
- **从 Android 回 Ubuntu**：用 Linux 项目的 `erhai-switch to-ubuntu`。装好共存入口以后，要按[共存入口](../boot/select/README.md#保留-androidubuntu-与-macos-的切换入口)更新它的 Ubuntu 存档，否则切回来的是没有 macOS 的旧入口。
- **双系统装到一半**（macOS 已写好、Linux 还没装）：`boot_a` 里是 RAM 安装环境，重启会回到 fastboot。按安装器打印的命令装好 Linux，见[双系统](INSTALL.md#5-linux-与-macos-双系统)。
