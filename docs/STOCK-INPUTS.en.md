<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Prepare the OnePlus stock inputs

[中文](STOCK-INPUTS.md)

Run either command below from the repository on the build host. The tool writes a SHA-256-verified `SecParti.cfg` and four Adreno firmware files to the same `--inputs` directory. Prepare the Apple inputs and build the desktop using the build guide. [Build guide](BUILD.en.md)

## Read from a tablet running Ubuntu

```sh
python3 tools/stock-inputs.py --ssh user@tablet --inputs /path/to/inputs
```

The tablet needs Python 3, `lsblk` and SSH access. The tablet's `zstd` decompresses any compressed firmware candidates. The SSH account needs read access to the active UEFI partition. The tool tries `sudo -n cat` if direct access is denied, and uses read-only `sudo -n blkid -p` if partition attributes require it. All output stays on the build host while the tablet continues running Ubuntu.

The collector checks slot information from the kernel command line, bootconfig and device tree. When the bootloader omits the slot, the collector uses the active and unbootable GPT attributes on the two boot partitions to identify a unique active slot. It extracts `SecParti.cfg` from the corresponding `uefi_a` or `uefi_b` partition. It reads GPU firmware under `/usr/lib/firmware/qcom`, including the device-signed ZAP under `sm8750/erhai`. Generic Linux firmware may have the same filename with different contents. The tool lists any inputs still missing and preserves the files that passed verification.

## Fill missing inputs from a local full OTA

Use the official `OPD2413_11.C.34_1340_202607031844` full update. The tool checks the entire archive against the lock file. Vendor CDN links may require a fresh signature. A previously downloaded full ZIP of the pinned release works directly. [Release and digest](../pins/firmware.lock.toml)

The host needs `fsck.erofs` (Ubuntu's `erofs-utils`). The tool reuses a matching `payload_dumper` from PATH or fetches the pinned upstream x86_64 Linux 0.8.4 release for this extraction. For offline use, place `payload_dumper-linux-x86_64.zip` in the inputs directory. The lock file records the archive and executable digests. [Tool lock](../pins/image-tools.lock.toml) · [payload-dumper-rust 0.8.4](https://github.com/rhythmcache/payload-dumper-rust/releases/tag/payload-dumper-rust-v0.8.4)

```sh
python3 tools/stock-inputs.py --ota /path/to/C.34-full.zip --inputs /path/to/inputs
```

You can supply `--ssh user@tablet` and `--ota /path/to/C.34-full.zip` together. The tool selects the `uefi` and `vendor` partitions as needed, extracts them temporarily under the inputs directory and removes the temporary files when finished. Subsequent builds need only the five verified outputs.

## Reuse encrypted Apple images

Place each pinned `.dmg.aea` under `inputs/apple/<build>/`. If you already have its Apple FCS PEM, place it at `inputs/apple/<build>/keys/<full .aea filename>.fcs.pem`. The builder verifies the ciphertext and key digests and decrypts in the output directory. When a local key is absent, it retrieves the key from Apple. Alternatively, place decrypted images under their locked plaintext names in the same build directory. [Apple members and digests](../pins/apple.lock.toml)
