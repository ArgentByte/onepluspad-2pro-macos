<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# 安装与回退

[English](INSTALL.en.md)

当前提供构建和启动组件，没有自动分区安装器。以下为手工安装流程；命令中的设备、分区号和路径必须由本机读回，不能套用别人的数字。构建见 [BUILD](BUILD.md)，选择器机制及封装参数见 [共存入口](../boot/select/README.md)，安全差异见 [SECURITY](../SECURITY.md)。

## 1. 适用布局与备份

支持已解锁、已装可启动 Ubuntu 的一加平板 2 Pro（erhai），保留原厂 Android 与原厂引导链，以 A 槽和 `erhai-switch` 存档切换。B 槽不能作为恢复方案。目标 UFS 使用 GPT、4096 字节逻辑块，并有独立的以下分区；不支持覆盖现有系统分区安装。

| 名字 | GPT 类型 GUID | 内容 |
| --- | --- | --- |
| `macos_esp` | `C12A7328-F81F-11D2-BA4B-00A0C93EC93B` | FAT32，建议 1 GiB，UEFI 只读载荷 |
| `macos_root` | `7C3457EF-0000-11AA-AA11-00306543ECAC` | 完整 `root.img`，含 manifest 和两个系统窗口 |
| `macos_data` | `7C3457EF-0000-11AA-AA11-00306543ECAC` | 持久覆盖层；不是直接可挂载的 APFS 镜像 |

在平板 Ubuntu 读 `lsblk -b -o NAME,SIZE,LOG-SEC,PARTLABEL,PARTTYPE,MOUNTPOINTS`，用 `sgdisk --print /dev/目标磁盘` 确定目标磁盘、空闲区和分区号。把 GPT 备份（`sgdisk --backup=/path/to/gpt.bin /dev/目标磁盘`）、Ubuntu/Android 用户数据、`/var/lib/erhai/switch/` 整目录和当前 A 槽三件套（`boot_a`、`init_boot_a`、`vendor_boot_a`）保存到主机。三件套用完整分区读取，例如以 root 执行 `dd if=/dev/disk/by-partlabel/boot_a of=/path/to/backup/boot.img bs=4M status=progress`，另外两份同理。确认备份可读、来源和容量正确。

恢复依赖主机 fastboot 和原三件套。安装前准备好对应设备的恢复命令，不用其他设备的镜像。

## 2. 手工准备分区

已有三个专用分区时不重建、不格式化。没有足够的未分配空间时，先备份并在原文件系统卸载的维护环境中用适合该文件系统的工具缩小文件系统，再缩小分区；不能只移动 GPT 末端，不能在线缩小已挂载的 ext4，也不能触碰 Android userdata。现有工具不自动完成这一步；不能安全腾出连续空间时停止安装。

在未分配空间中用 `sgdisk` 手工创建三个分区：每个分区用 `--new=编号:首LBA:末LBA --typecode=编号:上述GUID --change-name=编号:上述名字`，最后传入目标磁盘。各区间不得重叠，原分区起点不动。重新读分区表（必要时重启 Ubuntu）后，用 `sgdisk --info=编号 /dev/目标磁盘` 和 `lsblk` 核对每个类型、名字、首块、块数和挂载状态。名字必须唯一；不得只凭 `/dev/sdaN` 或标签符号链接判断。

`macos_root` 至少容纳 `root.img` 的完整逻辑长度。Data 容量按构建的逻辑 Data 大小计算：令 `N=ceil(Data字节数/4096)`，覆盖层至少需要 `4096*(1+ceil(N/32768)+N)` 字节。例如 50 GiB Data 需要略多于 50 GiB 的分区；不能按稀疏文件实际占用空间计算。选择小一些的 `--data-size-mib` 或留足分区余量。

## 3. 构建并铺设载荷

按 BUILD 从本机取得内存图，构建一套匹配的 root、Data 种子、KC、信任缓存和 ESP 载荷。首次临时启动保留五分钟复位：

```sh
tools/build desktop --inputs /path/to/inputs --output /path/to/build \
  --esp --persistent-data
```

将需要的输出传到平板 Ubuntu 的临时目录。每次写入前重新核对类型 GUID、名字、容量和未挂载状态。以下命令由平板 Ubuntu 的 root 执行，路径指向刚核对的专用分区：

```sh
dd if=/path/to/build/desktop/volumes/root.img \
  of=/dev/disk/by-partlabel/macos_root bs=4M conv=fsync status=progress
```

写完整 root 文件，不单独格式化为 APFS，不跳过 manifest。写入完成后可用 `cmp -n 镜像逻辑字节数 镜像 分区设备` 读回比较。

Data 种子在 `BOOT.BIN` 内。`macos_data` 用驱动的 `SHNGDATA` 覆盖层格式保存改动，**不要把 `data.img` 或 `scratch-data.img` 用 dd 写入该分区，也不要运行 mkfs.apfs**。仅在首次建立、确认可清空的专用 Data 分区上，把首个 4096 字节块清零：

```sh
dd if=/dev/zero of=/dev/disk/by-partlabel/macos_data bs=4096 count=1 conv=fsync
```

首次持久启动会初始化覆盖层，并把种子展开为自包含存储。已有 Data 绝不能执行清零步骤。更新前备份整个分区及原 `BOOT.BIN`；保留相同逻辑 Data 大小。旧存储尚未展开时必须保留原种子；不要用 `data-store-replace` 或 `sheng-data-reset` 掩盖种子不匹配，它们会丢弃旧数据。

首次 ESP 可使用现有镜像工具：从 GPT 取得首块和块数（4096 字节单位），在主机执行：

```sh
tools/esp-image /path/to/build/BOOT.BIN /path/to/build/esp.fat \
  --first-lba "$esp_first_lba" --blocks "$esp_blocks"
```

传到平板后，将 `esp.fat` 完整写入经 EFI 类型和名字双重确认的、未挂载的 `macos_esp`，方法同 root。固件/XNU 始终只读 ESP；铺设由 Ubuntu 完成。升级已有 ESP 时保留 FAT 和其他文件，挂载专用 ESP，把新载荷写为 `EFI/DARWIN/BOOT.NEW`，确认写入完整后重命名为 `BOOT.BIN`，执行 `sync` 并卸载。保存旧 `BOOT.BIN` 以便回退。

视频固件和本机传感器包按 [BUILD](BUILD.md) 所列路径放到 ESP；校准数据保持私有。系统镜像、KC、信任缓存和账户文件同样不公开上传。

## 4. 临时启动

在平板进入 fastboot 后，主机执行：

```sh
fastboot -s DEVICE_SERIAL boot /path/to/build/boot-esp-persistent.img
```

确认进入桌面，重启回 Ubuntu，再启动确认 Data 的文件保留。默认定时复位只影响运行时长，**临时启动并不代表不写数据**：这里启用了专用 Data 持久写入。需要易失 Data 时构建省略 `--persistent-data`，使用 `boot-esp.img`。

## 5. 持久共存入口

构建常驻版本时加 `--reset-after 0`，按上节更新其匹配的 ESP 载荷；常驻模式保留启动守卫。使用 [选择器文档](../boot/select/README.md) 的 `boot-build-coexist.py` 生成 `combined.img`，以 `fastboot boot` 验证同一合体镜像的 Ubuntu 默认路径及一次性 macOS 路径，再用 `boot-seal-coexist.py` 封装成 `sealed/boot.img`。一次性请求由平板 Ubuntu 的 `tools/reboot-macos` 写入；随后临时启动同一合体镜像即可消费请求。

三件套备份与恢复命令就绪、两条路径均可启动后，在 fastboot 中确认 `current-slot` 为 `a`，仅写 `boot_a`：

```sh
fastboot -s DEVICE_SERIAL getvar current-slot
fastboot -s DEVICE_SERIAL flash boot_a /path/to/sealed/boot.img
fastboot -s DEVICE_SERIAL reboot
```

在 Ubuntu 从 `boot_a` 读回完整镜像并与 `sealed/boot.img` 比较，然后按选择器文档执行 `boot-update-switch-store.py --install`、`erhai-switch verify --slot _a`，同步 Ubuntu 切换存档并保留原 boot。安装 `boot/select/launcher/install` 提供菜单。否则从 Android 切回 Ubuntu 会恢复旧启动入口。

不写 B 槽、vbmeta、原厂固件链、dtbo、recovery、misc、persist、校准或 userdata。`init_boot_a` 和 `vendor_boot_a` 保留原样；仅恢复时使用其原备份。

## 6. 回退与升级

只更新 ESP 时，在 Ubuntu 恢复旧 `BOOT.BIN` 及匹配载荷；涉及 root/Data 版本变化时一起恢复对应备份。恢复默认 Ubuntu boot 时，在 fastboot 执行 `fastboot -s DEVICE_SERIAL flash boot_a /path/to/backup/boot.img` 再重启。其余启动组件若未改变，不重刷；确需整套恢复时只使用同机匹配的 A 槽三件套，不借用 B 槽。

随后按选择器文档执行 `boot-update-switch-store.py --restore` 和 `erhai-switch verify --slot _a`，可用 `boot/select/launcher/install --uninstall` 移除菜单。保留 macOS 专用分区不会影响 Ubuntu 回退；删除分区或重新扩容是另一项手工磁盘操作，先备份。

Ubuntu 内核包升级可能覆盖合体入口。升级后以对应版本重新构建并临时启动两条路径，再安装新合体镜像。保留可恢复的旧三件套和 macOS 载荷直到升级完成。
