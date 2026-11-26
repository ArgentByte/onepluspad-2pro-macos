<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# 准备一加原厂构建输入

[English](STOCK-INPUTS.en.md)

常规构建直接读取仓内 `firmware/vendor/erhai/` 的十一项 C.34 通用固件：一份 UEFI 配置、四个 Adreno 固件和六个 WCN7860 文件。以下命令用于在单独目录从原厂输入复原这些文件，供比对或维护。[固件清单](../pins/vendor-firmware.lock.toml) · [构建说明](BUILD.md)

## 从 Ubuntu 复原 UEFI 配置与 GPU 固件

```sh
python3 tools/stock-inputs.py --ssh user@tablet --inputs /path/to/inputs
```

平板需要 Python 3、`lsblk` 和 SSH 访问。压缩的固件使用平板上的 `zstd` 解包。SSH 账户须能读取活动 UEFI 分区，直接读取权限不足时工具尝试 `sudo -n cat`，分区属性查询必要时使用只读的 `sudo -n blkid -p`。所有输出留在构建主机，平板可继续运行 Ubuntu。

采集器从内核命令行、bootconfig 和设备树核对活动槽。这台设备的引导器有时省略槽号，此时按两个 boot 分区的 GPT 活动位和不可启动位识别唯一活动槽。工具从对应的 `uefi_a` 或 `uefi_b` 中提取 `SecParti.cfg`。GPU 固件从 `/usr/lib/firmware/qcom` 读取，包括 `sm8750/erhai` 下该型号签名的 ZAP。通用 Linux 固件即使同名也可能与 C.34 内容不同。工具列出仍缺的文件，已核对成功的输入可继续使用。

## 从固定版完整 OTA 复原十一项文件

准备官方完整更新包 `OPD2413_11.C.34_1340_202607031844`。工具按锁文件校验整个归档。厂商 CDN 链接可能需要重新签发，已下载的同版完整 ZIP 可直接使用。[版本和摘要](../pins/firmware.lock.toml)

工具用 `mcopy` 读取 modem FAT，用 `fsck.erofs` 提取 ODM 和 vendor EROFS。主机缺少相应程序时，采集器会将固定 Ubuntu 包解到临时目录。离线可提供[Wi-Fi 锁文件](../pins/wifi.lock.toml)所列的 `mtools`、`erofs` 包。工具会复用 PATH 中哈希匹配的 `payload_dumper`，或从上游取得固定的 x86_64 Linux 版本 0.8.4，校验后临时使用。离线时可将 `payload_dumper-linux-x86_64.zip` 放在输入目录。归档和可执行文件的哈希见锁文件。[工具锁文件](../pins/image-tools.lock.toml) · [payload-dumper-rust 0.8.4](https://github.com/rhythmcache/payload-dumper-rust/releases/tag/payload-dumper-rust-v0.8.4)

```sh
python3 tools/stock-inputs.py --ota /path/to/C.34-full.zip --inputs /path/to/inputs
```

也可在同一条命令中同时给出 `--ssh user@tablet` 和 `--ota /path/to/C.34-full.zip`。工具按缺项选取 OTA 中的 `uefi`、`vendor`、`modem`、`odm` 分区，核对后清理临时文件。Wi-Fi 从 `modem:/image/peach` 取 `amss20.bin`、`phy_ucode20.elf`、`aux_ucode20.elf`、`qdss_trace_config_v2.cfg`，从 `odm:/etc/wifi/peach` 取 `bdwlan.elf`、`regdb.bin`。六个文件保存到 `inputs/firmware/WCN7860/`，大小和 SHA-256 见[板级清单](../boards/erhai/board.toml)。单独采集 Wi-Fi 可用 `tools/wifi-stock.py --ota /path/to/C.34-full.zip --inputs /path/to/inputs`。

## 复用 Apple 加密镜像

将锁文件指定的 `.dmg.aea` 放在 `inputs/apple/<构建号>/`。若已有对应的 Apple FCS PEM，放入 `inputs/apple/<构建号>/keys/<完整 .aea 文件名>.fcs.pem`。构建器核对密文及密钥摘要，在输出目录解密；没有本地密钥时从 Apple 获取。已解密的镜像也可按锁文件的明文名放在同一构建号目录。[Apple 成员及摘要](../pins/apple.lock.toml)

仓内 `firmware/vendor/erhai/audio/` 包含 C.34 modem 的 ADSP 和 DTB 分段，以及 odm 的 AW88261 型号配置。桌面构建逐件校验 SHA-256、核对 MDT 的签名元数据并按 ELF 偏移重组固件。板上功放的电压和电流校准值在启动时分别读取各芯片的 efuse。[成员与来源](../pins/audio.lock.toml)
