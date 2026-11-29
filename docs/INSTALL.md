<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# 安装

[English](INSTALL.en.md)

本页讲第一次安装。已经装好、要换新版本见[升级](UPGRADE.md)；恢复 Android、安装出错以后怎么回来见[恢复](RECOVERY.md)。

> [!CAUTION]
> 安装会清空平板上的全部数据：Android、Linux、macOS 的用户数据都会丢失。安装器只备份分区表和启动分区，不备份你的文件。请先自己备份。

## 开始之前

### 支持的机型

- 一加平板 2 Pro，型号 OPD2413，512 GB 版本。安装器只认 512 GB 的分区布局，别的容量会被拒绝。
- Bootloader 已解锁，当前活动槽是 A。
- 不需要先装 Ubuntu。

### 电脑要求

| 用途 | 要求 |
| --- | --- |
| 构建安装包 | x86_64 Linux 电脑，装有 Docker、Python 3.12 以上、Git、GNU patch、dpkg-deb；组装系统卷还要 QEMU 和可访问的 `/dev/kvm`，完整清单见[构建](BUILD.md)。在支持稀疏文件的 Linux 文件系统上留出约 70 GiB；构建时要能访问 Apple 和 GitHub |
| Apple 开发者文件 | Xcode 26.5 的 iPhoneOS SDK、Xcode 26.1 的 macOS SDK 和 Kernel Debug Kit 26.5.2，从 Apple Developer 网站下载，需要登录，放法见[构建的输入](BUILD.md#输入) |
| 安装 | Linux 或 macOS 电脑，Python 3.11 以上、fastboot，有权限访问 USB 串口。可以和构建用同一台 Linux 电脑 |
| 连接 | 一根 USB-C 数据线 |



Linux 电脑先装一次 udev 规则：

```sh
sudo install -m 644 tools/installer/70-onepluspad-2pro-macos-installer.rules /etc/udev/rules.d/
sudo udevadm control --reload
```

它让安装器能访问平板的串口，同时让 ModemManager 不去碰这个串口，以免往安装环境里打 AT 命令。没装或者是旧版时，安装器在启动平板之前就会提示。

### 会清空什么

| 分区 | 安装时 |
| --- | --- |
| Android 的 `userdata`、`metadata` | 擦除；`userdata` 缩到 16 GiB |
| `userdata` 之后的空间 | 重新分成 macOS 的分区，双系统时还有 Linux 的分区 |
| `boot_a` | 换成 macOS 的启动入口；双系统时先放 RAM 安装环境，Linux 装好后再换成共存入口 |
| 原厂引导程序、固件、Android 系统分区、B 槽、vbmeta、persist 和校准分区 | 不动 |

写盘之前，安装器把当前分区表、当前 A 槽的三个启动分区（`boot_a`、`init_boot_a`、`vendor_boot_a`）和原厂 Android 的这三个分区备份到电脑上的 `--work/backup/`。这些备份是恢复 Android 的唯一依据，见[恢复](RECOVERY.md#备份放在哪)。B 槽不是回退方案。

### 出错时平板停在哪

安装器出错就停下，不重试写盘。平板会停在下面几种状态之一：

| 进行到哪一步 | 平板停在哪 | 怎么回来 |
| --- | --- | --- |
| 只读预览，或者写盘之前 | RAM 安装环境；会话结束或最多 900 秒后回到 fastboot | 什么都没改。`fastboot reboot` 回到原来的系统 |
| `boot_a` 已换成 RAM 安装环境，分区表还没改 | 每次重启都进 RAM 安装环境，之后回到 fastboot | 分区表没变。把备份的 `boot_a` 刷回去，回到原来的系统，见[恢复](RECOVERY.md#安装中途停下) |
| 分区表已改好，擦除或刷写没做完 | 同上 | 用同一个安装包和同一个 `--work` 运行 `resume`，见[中断后续跑](#中断后续跑) |
| 分区表没写完整 | 同上 | `resume` 会拒绝；按[恢复](RECOVERY.md#安装中途停下)处理 |
| 双系统：macOS 已写好，Linux 还没装 | 同上 | 按安装器最后打印的命令装 Linux，见[双系统](#5-linux-与-macos-双系统) |

## 1. 准备安装包

安装包在本地构建，含 Apple 的文件和本机的输入，不能公开分发。完整说明见[构建](BUILD.md#独立安装器与安装包)，顺序是：

1. 按[构建的输入](BUILD.md#输入)准备输入目录。
2. 构建 RAM 安装环境：先 `tools/boot-build-linux.py` 得到 Linux `Image`，再 `tools/installer-build` 得到 `installer.img`。
3. 平板进 fastboot，读出这台平板的内存表（只读）：

   ```sh
   python3 tools/install inspect --serial DEVICE_SERIAL \
     --installer-image /path/to/ram-installer/installer.img \
     --memory-output /path/to/inputs/erhai-memory.json
   ```

4. 构建常驻桌面：`tools/build desktop --inputs /path/to/inputs --output /path/to/build --esp --persistent-data --reset-after 0`。不加 `--reset-after 0` 时，系统会在 300 秒后自动重启。
5. 用 `tools/installer-pack --print-data-size-mib` 按布局和 `root.img` 算出 Data 容量，再用 `--data-size-mib` 构建 Data 种子和 `BOOT.BIN`。两种布局的容量不同，要分别构建。
6. 封装启动入口：只装 macOS 用 `tools/boot-build-direct.py`；双系统按[共存入口](../boot/select/README.md)生成。
7. 用 `tools/installer-pack` 打包。

自动亮度和自动旋转要用本机的传感器校准包，硬件视频解码要用视频固件 `vpu35_4v.mbn`。它们按[构建](BUILD.md#原生显示dpu-零拷贝与-pcc硬件视频解码传感器与-usb-主机)的说明取得，打包时用 `--esp-files` 放进 ESP。

## 2. 只读预览与备份

开始时平板停在 bootloader fastboot，不要用 fastbootd。先运行不带执行开关的命令：

```sh
python3 tools/install --serial DEVICE_SERIAL --bundle /path/to/bundle \
  --layout macos --work /path/to/private-install
```

工具通过 `fastboot boot` 临时运行 RAM 安装环境，从 USB 串口核对机型、project ID、设备身份和 GPT，打印当前分区、完整新布局和写入命令，然后回 fastboot。默认不改 GPT、不擦除、不刷分区。串口只有一个时自动识别；多个时加 `--port /dev/ttyACM0`（Linux）或 `/dev/cu.usbmodem…`（macOS）。串口路径不能代替设备身份检查。

真正安装必须加 `--erase-android`。**这是重新分区安装，会清空 Android、Linux 和 macOS 的用户数据。** 安装器在任何写盘前，将当前 GPT、当前 A 槽三件套和原厂 Android 三件套保存到主机 `--work/backup/` 并检查传输完整性。已有 Linux 时，原厂三件套来自以 `ro,noload` 挂载的 `erhai-switch` 存档；原厂布局默认备份当前三件套。当前启动组件已修改或仅装过 macOS 时，用 `--android-backup /path/to/original-android` 指定同机原厂 `boot_a.img`、`init_boot_a.img`、`vendor_boot_a.img`。不能将修改过的 boot 当作原厂备份。

每次安装使用新的 `--work` 目录，不覆盖之前的备份。GPT 和启动镜像备份不包含用户文件；需要保留的文件必须另行备份。写入失败时工具停止，不重试写盘；保留备份，按[恢复](RECOVERY.md)处理。

## 3. 分区布局与容量

安装器只接受已知的 512 GB 原厂布局、Linux 双系统布局和兼容的三系统布局；不认识的起点、类型、分区名或容量直接拒绝。GPT 由 RAM 环境的发行版 `sgdisk` 编辑，保留原厂前十四个分区及 `userdata` 的起点、类型、唯一 GUID 和属性。`userdata` 改为 16 GiB；其后按 8 MiB 对齐分配。

| `--layout` | Android 之后的分配 | 启动入口 |
| --- | --- | --- |
| `macos` | ESP 1 GiB、根卷、Data 占全部剩余空间 | 直接启动 macOS，无系统选择器 |
| `dual` | 先 Linux，后 macOS；两者总份额相等，差不超过 8 MiB | 共存选择器，默认 Ubuntu，一次性请求进入 macOS |

Linux 份额里 `linux_rootfs` 为 60 GiB，余下为 `linux_data`。macOS 的 `macos_root` 至少 48 GiB，以后更大的系统卷可以原地刷写，不用重新分区、清空 Data；完整 `root.img` 的逻辑长度更大时按它向上对齐，不能按稀疏文件的实际磁盘占用算。`macos_esp` 的类型必须是 EFI System，`macos_root` 与 `macos_data` 必须是 Apple APFS。

覆盖层容量：令 `N=ceil(Data逻辑字节数/4096)`，`macos_data` 至少需要 `4096*(1+ceil(N/32768)+N)` 字节。512 GB、48 GiB root 的布局中，单装 macOS 的 Data 分区约 394.969 GiB；双系统的 Linux 与 macOS 各约 221.984 GiB，macOS Data 分区约 172.984 GiB。打包按目标布局和 root 实际长度计算最大的整数 MiB Data 容量：上述示例双系统 177130 MiB、单装 404435 MiB。先用 BUILD 中的容量查询命令取值，再用该值构建 Data 种子与 BOOT.BIN；打包拒绝容量不符。两种布局需要分别构建满容量的载荷，不自动扩大已有文件系统。

ESP、完整 root 和 Data 初始化块使用 `fastboot -S 256M flash` 写入 Android sparse 镜像。Data 种子在 `BOOT.BIN` 内；**不向 `macos_data` 写入 APFS `data.img` 或 `scratch-data.img`**。安装仅将覆盖层首块初始化，之后由驱动展开种子。固件/XNU 的分区写入规则不变；主机安装器的有损流程是单独的显式操作。

## 4. 只装 macOS

```sh
python3 tools/install --serial DEVICE_SERIAL --bundle /path/to/bundle \
  --layout macos --work /path/to/private-install --erase-android
```

完成备份后，工具回 fastboot 把 RAM 安装器写入 `boot_a`，重新临时启动它、读回核对后再改表、回 fastboot、核对新容量、擦除 `userdata` 和 `metadata`，写入 macOS 三个分区，最后写直启 `boot_a` 并重启。不改 `init_boot_a`、`vendor_boot_a`，不安装系统切换菜单。原厂 Android 的系统和固件分区保留，恢复入口是主机上的原厂备份。

## 5. Linux 与 macOS 双系统

```sh
python3 tools/install --serial DEVICE_SERIAL --bundle /path/to/bundle \
  --layout dual --work /path/to/private-install --erase-android
```

本工具创建两套分区并安装 macOS；`boot_a` 里留着 RAM 安装器，这期间复位会启动它，会话结束后回到 fastboot。Linux 安装完成后才写共存入口。输出中会列出恢复原厂三件套、启动 Android 后调用 Linux 项目安装器的命令：

```sh
python3 /path/to/onepluspad-2pro-mainline/tools/install.py \
  --serial DEVICE_SERIAL --work /path/to/linux-install --phase backup
python3 /path/to/onepluspad-2pro-mainline/tools/install.py \
  --serial DEVICE_SERIAL --work /path/to/linux-install --phase prepare \
  --rootfs /path/to/rootfs.squashfs
python3 /path/to/onepluspad-2pro-mainline/tools/install.py \
  --serial DEVICE_SERIAL --work /path/to/linux-install --phase install --erase-linux
```

Linux 安装器仍有自己的前提（root Android、KernelSU 切换组件、adb 和构建环境），按它的安装文档准备。它负责 Linux 内容与启动激活，不负责 macOS。Linux 安装完成后会换掉共存入口；再进入 fastboot，按[升级](UPGRADE.md)运行 `update` 恢复匹配的共存 `boot_a`，并按[共存入口](../boot/select/README.md#保留-androidubuntu-与-macos-的切换入口)在 Ubuntu 更新 `erhai-switch` 存档和安装 macOS 菜单。未更新存档时，从 Android 切回 Ubuntu 会恢复旧入口。

### 中断后续跑

改表前已将旧 `boot_a` 完整备份，并换成 RAM 安装器：它带 AVB 尾部、填满整个分区，安装器整分区读回核对哈希后才改表。不能只擦除 `boot_a`：这台机器的 ABL 在 `boot_a` 缺 AVB 尾部时拒绝 `fastboot boot`（`Load Error`），安装就无法继续。之后任何复位都只会启动只读的 RAM 安装器，不会在已改的分区上启动旧 Ubuntu。主机断开时 RAM 会话仍受 900 秒期限约束，到期回 fastboot。

GPT 已完整写入后，从 fastboot 使用原包和原工作目录续跑：

```sh
python3 tools/install resume --serial DEVICE_SERIAL --bundle /path/to/bundle \
  --work /path/to/private-install --erase-android
```

省略执行开关可只读核对。工具读取 live GPT，校验全部几何、类型、名字、唯一 GUID 和属性与保存计划相等，并运行 GPT 校验；不再改表或覆盖备份，只执行尚未记录完成的擦除/刷写。中断于操作完成和主机记录之间时，该操作会重做；仅用于首次安装尚未投入使用的分区，不能用来续跑已经日用的数据卷。若 GPT 写入不完整，续跑拒绝；当前表仍能通过检查时可走保存的 GPT 恢复流程（[恢复 Android](RECOVERY.md#恢复-android)），否则不要再写任何分区，保留整个 `--work` 目录，提 Issue 并附上安装器的完整输出。保留整个工作目录；双系统结束仍不写共存 boot。

常规安装与升级不写 B 槽、vbmeta、xbl/abl/tz/hyp/aop/devcfg/uefi、persist、校准、dtbo、recovery 或 misc。
