<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Installation and recovery

[中文](INSTALL.md)

The project provides build and boot components, not an automatic partitioning installer. This is a manual procedure. Read device names, partition numbers and paths from your own tablet; do not copy another device's numbers. See [BUILD](BUILD.en.md), the [coexistence selector](../boot/select/README.en.md) for packaging details, and [SECURITY](../SECURITY.en.md).

## 1. Supported layout and backups

This procedure supports an unlocked OnePlus Pad 2 Pro (erhai) with working Ubuntu, retaining stock Android and the stock boot chain, using slot A and the `erhai-switch` archives. Slot B is not a recovery option. The target UFS disk must use GPT and 4096-byte logical blocks, with these dedicated partitions. Installing over existing system partitions is unsupported.

| Name | GPT type GUID | Contents |
| --- | --- | --- |
| `macos_esp` | `C12A7328-F81F-11D2-BA4B-00A0C93EC93B` | FAT32, 1 GiB recommended; read-only payload access from UEFI |
| `macos_root` | `7C3457EF-0000-11AA-AA11-00306543ECAC` | Complete `root.img`, including its manifest and two system windows |
| `macos_data` | `7C3457EF-0000-11AA-AA11-00306543ECAC` | Persistent overlay, not a directly mountable APFS image |

In tablet Ubuntu, read `lsblk -b -o NAME,SIZE,LOG-SEC,PARTLABEL,PARTTYPE,MOUNTPOINTS` and `sgdisk --print /dev/TARGET_DISK` to identify the disk, free space and partition numbers. Save a GPT backup (`sgdisk --backup=/path/to/gpt.bin /dev/TARGET_DISK`), Ubuntu/Android user data, the whole `/var/lib/erhai/switch/` directory and the current slot-A triplet (`boot_a`, `init_boot_a`, `vendor_boot_a`) on the host. Read complete partitions, for example as root: `dd if=/dev/disk/by-partlabel/boot_a of=/path/to/backup/boot.img bs=4M status=progress`; repeat for the other two. Confirm readable backups with correct origins and sizes.

Recovery requires host fastboot and the original triplet. Prepare the recovery commands for this device before installation; do not use another device's images.

## 2. Prepare partitions manually

Do not recreate or format existing dedicated partitions. If unallocated space is insufficient, back up first, unmount the original filesystem in a maintenance environment, shrink it using a suitable filesystem tool, and only then shrink its partition. Moving the GPT end alone is insufficient; do not shrink mounted ext4 or touch Android userdata. Existing tools do not automate this step. Stop if contiguous free space cannot be made safely.

Use `sgdisk` in unallocated space to create each partition with `--new=NUMBER:FIRST_LBA:LAST_LBA --typecode=NUMBER:GUID_ABOVE --change-name=NUMBER:NAME_ABOVE`, followed by the target disk. Extents must not overlap; retain original partition starts. Reread the partition table (reboot Ubuntu if necessary), then use `sgdisk --info=NUMBER /dev/TARGET_DISK` and `lsblk` to check every type, name, first block, block count and mount state. Names must be unique. A `/dev/sdaN` name or label symlink alone is insufficient identification.

`macos_root` must fit the full logical length of `root.img`. For Data, let `N=ceil(logical_Data_bytes/4096)`; the overlay needs at least `4096*(1+ceil(N/32768)+N)` bytes. A 50 GiB logical Data disk therefore needs slightly more than 50 GiB of partition space. Do not size it from sparse-file allocated space. Choose a smaller `--data-size-mib` or leave sufficient partition headroom.

## 3. Build and install payloads

Follow BUILD to obtain this tablet's memory map and build matching root, Data seed, KC, trust cache and ESP payload. Retain the five-minute reset for the initial temporary boot:

```sh
tools/build desktop --inputs /path/to/inputs --output /path/to/build \
  --esp --persistent-data
```

Transfer the required outputs to temporary storage in tablet Ubuntu. Before each write, recheck the type GUID, name, capacity and unmounted state. Run the following as root in tablet Ubuntu, targeting the dedicated partition just checked:

```sh
dd if=/path/to/build/desktop/volumes/root.img \
  of=/dev/disk/by-partlabel/macos_root bs=4M conv=fsync status=progress
```

Write the complete root file; do not separately format APFS or skip the manifest. Read back with `cmp -n IMAGE_LOGICAL_BYTES IMAGE PARTITION_DEVICE`.

The Data seed is inside `BOOT.BIN`. `macos_data` stores changes in the driver's `SHNGDATA` overlay format. **Do not dd `data.img` or `scratch-data.img` onto it and do not run mkfs.apfs.** Only for a newly created dedicated Data partition whose contents may be discarded, clear its first 4096-byte block:

```sh
dd if=/dev/zero of=/dev/disk/by-partlabel/macos_data bs=4096 count=1 conv=fsync
```

The first persistent boot initializes the overlay and flattens the seed into a self-contained store. Never clear an existing Data store. Back up the entire partition and original `BOOT.BIN` before updates; retain the same logical Data size. Until an old store is flattened, retain its original seed. Do not use `data-store-replace` or `sheng-data-reset` to hide a seed mismatch: they discard old data.

For an initial ESP, use the existing image tool. Read its first block and block count from GPT (in 4096-byte units), then run on the host:

```sh
tools/esp-image /path/to/build/BOOT.BIN /path/to/build/esp.fat \
  --first-lba "$esp_first_lba" --blocks "$esp_blocks"
```

Transfer `esp.fat` and write it in full to the unmounted `macos_esp`, identified by both EFI type and name, using the same method as root. Firmware/XNU always access ESP read-only; Ubuntu performs installation. For an existing ESP, retain FAT and other files, mount the dedicated partition, write the new payload to `EFI/DARWIN/BOOT.NEW`, confirm the complete write, rename it to `BOOT.BIN`, run `sync`, and unmount. Save the old `BOOT.BIN` for rollback.

Place video firmware and the device-specific sensor pack on ESP at the paths documented in [BUILD](BUILD.en.md). Keep calibration private. Do not publicly upload system images, KC, trust caches or account files either.

## 4. Temporary boot

With the tablet in fastboot, run on the host:

```sh
fastboot -s DEVICE_SERIAL boot /path/to/build/boot-esp-persistent.img
```

Confirm desktop startup, return to Ubuntu, then boot again to confirm Data files persist. The default timed reset only limits session duration. **Temporary boot does not imply no writes**: this configuration writes dedicated Data. For volatile Data, omit `--persistent-data` when building and use `boot-esp.img`.

## 5. Persistent coexistence entry

Build the continuing configuration with `--reset-after 0` and update its matching ESP payload as above; the boot guard remains active. Follow the [selector guide](../boot/select/README.en.md) to generate `combined.img` with `boot-build-coexist.py`. Temporarily boot the same combined image with `fastboot boot` through both the default Ubuntu path and the one-time macOS path, then package it as `sealed/boot.img` with `boot-seal-coexist.py`. Tablet Ubuntu's `tools/reboot-macos` writes the one-time request; temporarily booting that same combined image then consumes it.

Once the triplet backup and recovery commands are ready and both paths work, confirm fastboot reports `current-slot` as `a` and write only `boot_a`:

```sh
fastboot -s DEVICE_SERIAL getvar current-slot
fastboot -s DEVICE_SERIAL flash boot_a /path/to/sealed/boot.img
fastboot -s DEVICE_SERIAL reboot
```

In Ubuntu, read the complete `boot_a` back and compare it with `sealed/boot.img`, then follow the selector guide for `boot-update-switch-store.py --install` and `erhai-switch verify --slot _a`, updating the Ubuntu switch archive while retaining the original boot. Install the menu with `boot/select/launcher/install`. Otherwise switching back from Android restores the old boot entry.

Do not write slot B, vbmeta, the stock firmware chain, dtbo, recovery, misc, persist, calibration or userdata. Leave `init_boot_a` and `vendor_boot_a` unchanged; use their original backups only for recovery.

## 6. Recovery and upgrades

For an ESP-only update, restore the previous `BOOT.BIN` and matching payloads in Ubuntu. When root/Data versions change, restore their matching backups together. Restore the default Ubuntu boot in fastboot with `fastboot -s DEVICE_SERIAL flash boot_a /path/to/backup/boot.img` and reboot. Do not rewrite other boot components if unchanged. If the entire triplet must be restored, use matching slot-A backups from this device, not slot B.

Then follow the selector guide for `boot-update-switch-store.py --restore` and `erhai-switch verify --slot _a`; remove the menu with `boot/select/launcher/install --uninstall` if desired. Keeping the macOS partitions does not prevent Ubuntu recovery. Deleting partitions or expanding filesystems is a separate manual disk operation requiring backups.

Ubuntu kernel package upgrades may replace the combined entry. Rebuild for the matching version and temporarily boot both paths before installing the replacement. Keep recoverable old triplets and macOS payloads until the upgrade is complete.
