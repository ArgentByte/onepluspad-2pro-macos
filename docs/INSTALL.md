<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# 安装、升级和恢复 Android

[English](INSTALL.en.md)

`tools/install` 支持已解锁的一加平板 2 Pro（OPD2413、512 GB、活动 A 槽），不要求平板预装 Ubuntu。安装主机使用 Linux 或 macOS，需要 Python 3.11+、fastboot 和 USB 串口访问权限（Linux 主机先装一次 udev 规则：`sudo install -m 644 tools/installer/70-onepluspad-2pro-macos-installer.rules /etc/udev/rules.d/ && sudo udevadm control --reload`；它同时让 ModemManager 不去碰平板的串口，以免往安装环境里打 AT 命令。没装或是旧版时，工具在启动平板之前就会提示）。安装包在本地按 [BUILD](BUILD.md#独立安装器与安装包) 生成，包含 Apple 输入及可能的本机校准，不能公开分发。开始时将平板置于 bootloader fastboot；不用 fastbootd。

## 1. 只读预览与备份

先运行不带执行开关的命令：

```sh
python3 tools/install --serial DEVICE_SERIAL --bundle /path/to/bundle \
  --layout macos --work /path/to/private-install
```

工具通过 `fastboot boot` 临时运行 RAM 安装环境，从 USB 串口核对机型、project ID、设备身份和 GPT，打印当前分区、完整新布局和写入命令，然后回 fastboot。默认不改 GPT、不擦除、不刷分区。串口只有一个时自动识别；多个时加 `--port /dev/ttyACM0`（Linux）或 `/dev/cu.usbmodem…`（macOS）。串口路径不能代替设备身份检查。

真正安装必须加 `--erase-android`。**这是重新分区安装，会清空 Android、Linux 和 macOS 的用户数据。** 安装器在任何写盘前，将当前 GPT、当前 A 槽三件套和原厂 Android 三件套保存到主机 `--work/backup/` 并检查传输完整性。已有 Linux 时，原厂三件套来自以 `ro,noload` 挂载的 `erhai-switch` 存档；原厂布局默认备份当前三件套。当前启动组件已修改或仅装过 macOS 时，用 `--android-backup /path/to/original-android` 指定同机原厂 `boot_a.img`、`init_boot_a.img`、`vendor_boot_a.img`。不能将修改过的 boot 当作原厂备份。

每次安装使用新的 `--work` 目录，不覆盖之前的备份。GPT 和启动镜像备份不包含用户文件；需要保留的文件必须另行备份。B 槽不是回退方案。写入失败时工具停止，不重试写盘；保留备份，使用恢复命令。

## 2. 分区布局与容量

安装器只接受已知的 512 GB 原厂布局、Linux 双系统布局和兼容的三系统布局；不认识的起点、类型、分区名或容量直接拒绝。GPT 由 RAM 环境的发行版 `sgdisk` 编辑，保留原厂前十四个分区及 `userdata` 的起点、类型、唯一 GUID 和属性。`userdata` 改为 16 GiB；其后按 8 MiB 对齐分配。

| `--layout` | Android 之后的分配 | 启动入口 |
| --- | --- | --- |
| `macos` | ESP 1 GiB、根卷、Data 占全部剩余空间 | 直接启动 macOS，无系统选择器 |
| `dual` | 先 Linux，后 macOS；两者总份额相等，差不超过 8 MiB | 共存选择器，默认 Ubuntu，一次性请求进入 macOS |

Linux 份额里 `linux_rootfs` 为 60 GiB，余下为 `linux_data`。macOS 的 `macos_root` 至少 48 GiB（`boards/erhai/board.toml` 的 `macos_root_gib`），以后更大的系统卷可以原地刷写，不用重新分区、清空 Data；完整 `root.img` 的逻辑长度更大时按它向上对齐，不能按稀疏文件的实际磁盘占用算。`macos_esp` 的类型必须是 EFI System，`macos_root` 与 `macos_data` 必须是 Apple APFS。

覆盖层容量：令 `N=ceil(Data逻辑字节数/4096)`，`macos_data` 至少需要 `4096*(1+ceil(N/32768)+N)` 字节。512 GB、48 GiB root 的布局中，单装 macOS 的 Data 分区约 394.969 GiB；双系统的 Linux 与 macOS 各约 221.984 GiB，macOS Data 分区约 172.984 GiB。打包按目标布局和 root 实际长度计算最大的整数 MiB Data 容量：上述示例双系统 177130 MiB、单装 404435 MiB。先用 BUILD 中的容量查询命令取值，再用该值构建 Data 种子与 BOOT.BIN；打包拒绝容量不符。两种布局需要分别构建满容量的载荷，不自动扩大已有文件系统。

ESP、完整 root 和 Data 初始化块使用 `fastboot -S 256M flash` 写入 Android sparse 镜像。Data 种子在 `BOOT.BIN` 内；**不向 `macos_data` 写入 APFS `data.img` 或 `scratch-data.img`**。安装仅将覆盖层首块初始化，之后由驱动展开种子。固件/XNU 的分区写入规则不变；主机安装器的有损流程是单独的显式操作。

## 3. 只装 macOS

```sh
python3 tools/install --serial DEVICE_SERIAL --bundle /path/to/bundle \
  --layout macos --work /path/to/private-install --erase-android
```

完成备份后，工具回 fastboot 把 RAM 安装器写入 `boot_a`，重新临时启动它、读回核对后再改表、回 fastboot、核对新容量、擦除 `userdata` 和 `metadata`，写入 macOS 三个分区，最后写直启 `boot_a` 并重启。不改 `init_boot_a`、`vendor_boot_a`，不安装系统切换菜单。原厂 Android 的系统和固件分区保留，恢复入口是主机上的原厂备份。

## 4. Linux 与 macOS 双系统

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

Linux 安装器仍有自己的前提（root Android、KernelSU 切换组件、adb 和构建环境），按它的安装文档准备。它负责 Linux 内容与启动激活，不负责 macOS。Linux 安装完成后会换掉共存入口；再进入 fastboot，运行下节 `update` 恢复匹配的共存 `boot_a`，并按[共存入口](../boot/select/README.md)在 Ubuntu 更新 `erhai-switch` 存档和安装 macOS 菜单。未更新存档时，从 Android 切回 Ubuntu 会恢复旧入口。


### 中断后续跑

改表前已将旧 `boot_a` 完整备份，并换成 RAM 安装器：它带 AVB 尾部、填满整个分区，安装器整分区读回核对哈希后才改表。不能只擦除 `boot_a`：这台机器的 ABL 在 `boot_a` 缺 AVB 尾部时拒绝 `fastboot boot`（`Load Error`），安装就无法继续。之后任何复位都只会启动只读的 RAM 安装器，不会在已改的分区上启动旧 Ubuntu。主机断开时 RAM 会话仍受 900 秒期限约束，到期回 fastboot。

GPT 已完整写入后，从 fastboot 使用原包和原工作目录续跑：

```sh
python3 tools/install resume --serial DEVICE_SERIAL --bundle /path/to/bundle \
  --work /path/to/private-install --erase-android
```

省略执行开关可只读核对。工具读取 live GPT，校验全部几何、类型、名字、唯一 GUID 和属性与保存计划相等，并运行 GPT 校验；不再改表或覆盖备份，只执行尚未记录完成的擦除/刷写。中断于操作完成和主机记录之间时，该操作会重做；仅用于首次安装尚未投入使用的分区，不能用来续跑已经日用的数据卷。若 GPT 写入不完整，续跑拒绝；当前表仍能通过检查时可走保存的 GPT 恢复流程，否则需维护者在 RAM 恢复环境还原备份 GPT 后再继续。保留整个工作目录；双系统结束仍不写共存 boot。

## 5. 升级启动载荷

```sh
python3 tools/install update --serial DEVICE_SERIAL --bundle /path/to/new-bundle \
  --work /path/to/private-update
python3 tools/install update --serial DEVICE_SERIAL --bundle /path/to/new-bundle \
  --work /path/to/private-update --erase-android
```

两条命令都会先显示 ESP 上 `EFI/DARWIN/VERSION` 的已装版本和候选版本。第一条只预览；第二条授权执行。此处复用执行开关，但 **update 不擦 Android，不写 root 或 Data，不改 GPT**。只允许 root 内容标识和 Data 逻辑长度都一致的启动载荷更新；旧 ESP 没有可识别的 VERSION 时拒绝执行，不能猜测兼容性。

项目自己的组件（图形插件、无线和蓝牙服务、相机应用、命令行工具、外设固件）装在 `BOOT.BIN` 里的只读项目映像中，和内核集合、信任缓存一起更换；Data 卷只放用户的数据和设置。启动时内核把映像里的目录以只读方式叠在同名目录上，只叠项目专属的目录（如 `/opt/erhai`、`/Library/GPUBundles`）和系统自己的 launchd 任务目录；`/Applications`、`/usr/local/bin`、`/Library/LaunchDaemons` 这类用户和其他软件要写的目录不叠，照常可写。项目的程序在 `/opt/erhai` 下，`/usr/local/bin` 里的命令和 `/Applications` 里的应用是指向它的符号链接，由映像里的服务在每次启动时核对。更早的安装留在这些目录里的项目文件，会在第一次启动时移到 `/private/var/db/erhai-relocated/`，不删除。所以更新只换 `BOOT.BIN`。`VERSION` 里的 `project_sha256` 是这份映像的标识，命令会显示更新前后的值。

更新先把旧 `BOOT.BIN`、`VERSION` 及需要替换的 `boot_a` 备份到 `--work/update-backup/`，将新文件传入 RAM、核对后，再通过 USB 串口在专用 ESP 上写 `.NEW`、同步、重命名并卸载。保留 ESP 上的其他固件和校准文件。`boot_a` 仅在完整镜像哈希变化时用 fastboot 写入。更新后保留旧包和备份；升级系统根卷或改变 Data 容量不属于此命令。

## 6. 恢复 Android

平板在 fastboot 时，先去掉执行开关查看恢复计划，再执行：

```sh
python3 tools/install restore-android --serial DEVICE_SERIAL \
  --installer-image /path/to/installer.img --backup /path/to/private-install/backup \
  --erase-android
```

工具核对备份所属设备、磁盘与保留分区，先回 fastboot 把 RAM 安装器写入 `boot_a`，重新临时启动它恢复保存的 GPT，再通过 fastboot 擦除 `userdata` 和 `metadata`、恢复原厂 A 槽三件套（`boot_a` 最后写），然后启动 Android。恢复的是**安装前保存的分区表**；若备份来自双系统或三系统，相关分区仍会存在。不会恢复已擦除的 Android 文件，也不会恢复之前的 Linux/macOS 文件系统。启动后重新完成 Android 设置；保留解锁状态和主机备份。

常规安装与升级不写 B 槽、vbmeta、xbl/abl/tz/hyp/aop/devcfg/uefi、persist、校准、dtbo、recovery 或 misc。恢复三件套是唯一写 `init_boot_a`、`vendor_boot_a` 的操作。
