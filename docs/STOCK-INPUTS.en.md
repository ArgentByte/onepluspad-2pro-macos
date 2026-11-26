<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Prepare the OnePlus stock inputs

[中文](STOCK-INPUTS.md)

Normal builds read all eleven Erhai C.34 firmware inputs from `firmware/vendor/erhai/`: one UEFI configuration file, four Adreno files and six WCN7860 files. The commands below reproduce those inputs in a separate directory for comparison or maintenance. [Firmware manifest](../pins/vendor-firmware.lock.toml) · [Build guide](BUILD.en.md)

## Recover the UEFI and GPU files from Ubuntu

```sh
python3 tools/stock-inputs.py --ssh user@tablet --inputs /path/to/inputs
```

The tablet needs Python 3, `lsblk` and SSH access. The tablet's `zstd` decompresses any compressed firmware candidates. The SSH account needs read access to the active UEFI partition. The tool tries `sudo -n cat` if direct access is denied, and uses read-only `sudo -n blkid -p` if partition attributes require it. All output stays on the build host while the tablet continues running Ubuntu.

The collector checks slot information from the kernel command line, bootconfig and device tree. When the bootloader omits the slot, the collector uses the active and unbootable GPT attributes on the two boot partitions to identify a unique active slot. It extracts `SecParti.cfg` from the corresponding `uefi_a` or `uefi_b` partition. It reads GPU firmware under `/usr/lib/firmware/qcom`, including the model-signed ZAP under `sm8750/erhai`. Generic Linux firmware may have the same filename with different contents. The tool lists any inputs still missing and preserves the files that passed verification.

## Reproduce all eleven files from the pinned full OTA

Use the official `OPD2413_11.C.34_1340_202607031844` full update. The tool checks the entire archive against the lock file. Vendor CDN links may require a fresh signature. A previously downloaded full ZIP of the pinned release works directly. [Release and digest](../pins/firmware.lock.toml)

The extractor uses `mcopy` for modem FAT and `fsck.erofs` for ODM and vendor EROFS. When a utility is missing, it extracts the pinned Ubuntu package in a temporary directory. For offline use include the `mtools` and `erofs` packages named in [the Wi-Fi lock](../pins/wifi.lock.toml). The tool reuses a matching `payload_dumper` from PATH or fetches the pinned upstream x86_64 Linux 0.8.4 release for this extraction. For offline use, place `payload_dumper-linux-x86_64.zip` in the inputs directory. The lock file records the archive and executable digests. [Tool lock](../pins/image-tools.lock.toml) · [payload-dumper-rust 0.8.4](https://github.com/rhythmcache/payload-dumper-rust/releases/tag/payload-dumper-rust-v0.8.4)

```sh
python3 tools/stock-inputs.py --ota /path/to/C.34-full.zip --inputs /path/to/inputs
```

You can supply `--ssh user@tablet` and `--ota /path/to/C.34-full.zip` together. The tool selects the required `uefi`, `vendor`, `modem` and `odm` partitions and removes their temporary extracts after verification. Wi-Fi uses `amss20.bin`, `phy_ucode20.elf` `aux_ucode20.elf` and `qdss_trace_config_v2.cfg` from `modem:/image/peach`, and `bdwlan.elf` and `regdb.bin` from `odm:/etc/wifi/peach`. The six files go in `inputs/firmware/WCN7860/`. Their sizes and SHA-256 digests are in [the board manifest](../boards/erhai/board.toml). `tools/wifi-stock.py --ota /path/to/C.34-full.zip --inputs /path/to/inputs` collects only this set.

## Reuse encrypted Apple images

Place each pinned `.dmg.aea` under `inputs/apple/<build>/`. If you already have its Apple FCS PEM, place it at `inputs/apple/<build>/keys/<full .aea filename>.fcs.pem`. The builder verifies the ciphertext and key digests and decrypts in the output directory. When a local key is absent, it retrieves the key from Apple. Alternatively, place decrypted images under their locked plaintext names in the same build directory. [Apple members and digests](../pins/apple.lock.toml)

The repository includes the C.34 modem ADSP and device-tree segments and the ODM AW88261 model profile in `firmware/vendor/erhai/audio/`. The desktop build checks each SHA-256 digest, verifies the MDT metadata against the original hash segment and assembles the images at their ELF offsets. The driver reads voltage and current calibration from each amplifier's own efuses. [Members and provenance](../pins/audio.lock.toml)
