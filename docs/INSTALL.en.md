<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Installation, upgrades and Android recovery

[中文](INSTALL.md)

`tools/install` supports an unlocked OnePlus Pad 2 Pro (OPD2413, 512 GB, active slot A) without Ubuntu preinstalled. The installation host runs Linux or macOS with Python 3.11+, fastboot and permission to access USB serial devices (on Linux, install the udev rule once: `sudo install -m 644 tools/installer/70-onepluspad-2pro-macos-installer.rules /etc/udev/rules.d/ && sudo udevadm control --reload`; it also keeps ModemManager from typing AT commands into the installer shell. Without it, or with an older copy, the tool stops before booting the tablet). Generate the local bundle following [BUILD](BUILD.en.md#standalone-installer-and-bundle). It contains Apple inputs and may contain device calibration; do not distribute it publicly. Start with the tablet in bootloader fastboot, not fastbootd.

## 1. Read-only preview and backups

Run without the execution flag first:

```sh
python3 tools/install --serial DEVICE_SERIAL --bundle /path/to/bundle \
  --layout macos --work /path/to/private-install
```

The tool temporarily boots a RAM installer with `fastboot boot`, checks the model, project ID, device identity and GPT over USB serial, prints the current partitions, complete proposed layout and write commands, then returns to fastboot. By default it does not edit GPT, erase or flash partitions. One serial device is detected automatically; with multiple devices use `--port /dev/ttyACM0` on Linux or `/dev/cu.usbmodem…` on macOS. Selecting a port does not replace identity checks.

Execution requires `--erase-android`. **This repartitioning installation destroys Android, Linux and macOS user data.** Before any storage write, the installer saves and checks transfers of the current GPT, current slot-A triplet and original Android triplet in the host's `--work/backup/`. With existing Linux, the original triplet comes from the `erhai-switch` archive mounted with `ro,noload`; with a stock layout it defaults to the current triplet. If boot components were modified, or macOS alone was installed previously, supply `--android-backup /path/to/original-android` containing this device's original full `boot_a.img`, `init_boot_a.img` and `vendor_boot_a.img`. A modified boot image is not a stock backup.

Use a new `--work` directory for every installation; never overwrite an earlier backup. GPT and boot backups do not contain user files: back those up separately. Slot B is not a recovery option. A write failure stops the tool without retrying writes; retain the backup and use recovery.

## 2. Partition layout and capacity

The installer accepts the documented 512 GB stock layout, Linux dual-boot layout and compatible three-system layout. Unknown starts, types, names or capacities are rejected. The RAM environment's distribution `sgdisk` edits GPT, preserving the first fourteen stock partitions and userdata's start, type, unique GUID and attributes. `userdata` becomes 16 GiB; subsequent allocations use 8 MiB alignment.

| `--layout` | Allocation after Android | Boot entry |
| --- | --- | --- |
| `macos` | 1 GiB ESP, root, then Data uses all remaining space | Direct macOS boot, no OS selector |
| `dual` | Linux followed by macOS; equal total shares within 8 MiB | Coexistence selector, Ubuntu by default and macOS on a one-time request |

Linux uses 60 GiB for `linux_rootfs` and the remainder for `linux_data`. `macos_root` is at least 48 GiB (`macos_root_gib` in `boards/erhai/board.toml`), so a later, larger system volume can be flashed in place without repartitioning and erasing Data; a longer full logical length of `root.img` is rounded up to alignment instead. Do not use the sparse file's allocated disk space. `macos_esp` must have the EFI System type; `macos_root` and `macos_data` must have the Apple APFS type.

Overlay capacity: with `N=ceil(logical_Data_bytes/4096)`, `macos_data` needs at least `4096*(1+ceil(N/32768)+N)` bytes. On the 512 GB layout with a 48 GiB root, macOS-only provides about 394.969 GiB for the Data partition. Dual boot allocates about 221.984 GiB each to Linux and macOS, including about 172.984 GiB for macOS Data. Packaging computes the largest whole-MiB Data capacity from the target layout and actual root length: 177130 MiB for dual boot and 404435 MiB for macOS only in this example. Query the capacity as described in BUILD, then build the Data seed and BOOT.BIN with that value; packaging rejects a mismatch. Each layout needs its own full-capacity payload. Existing filesystems are not grown automatically.

ESP, the complete root and the Data initialization block are written as Android sparse images using `fastboot -S 256M flash`. The Data seed is inside `BOOT.BIN`; **never flash APFS `data.img` or `scratch-data.img` to `macos_data`**. Installation initializes the overlay header; the driver subsequently expands the seed. Firmware/XNU storage rules remain unchanged; the destructive host installation workflow is a separate explicit operation.

## 3. macOS only

```sh
python3 tools/install --serial DEVICE_SERIAL --bundle /path/to/bundle \
  --layout macos --work /path/to/private-install --erase-android
```

After backup, the tool returns to fastboot, writes the RAM installer to `boot_a`, temporarily boots it again, reads it back, edits GPT, returns to fastboot, checks new capacities, erases `userdata` and `metadata`, writes the three macOS partitions, then writes the direct `boot_a` and reboots. It leaves `init_boot_a` and `vendor_boot_a` unchanged and installs no OS switching menu. Android system and firmware partitions remain; recovery uses the original host backup.

## 4. Linux and macOS dual boot

```sh
python3 tools/install --serial DEVICE_SERIAL --bundle /path/to/bundle \
  --layout dual --work /path/to/private-install --erase-android
```

This tool creates both sets of partitions and installs macOS. It leaves the RAM installer in `boot_a`: a reset in the meantime starts it, and its session ends in fastboot. Write the coexistence entry only after installing Linux. Output lists commands to restore the saved Android triplet, boot Android and invoke the Linux project's own installer:

```sh
python3 /path/to/onepluspad-2pro-mainline/tools/install.py \
  --serial DEVICE_SERIAL --work /path/to/linux-install --phase backup
python3 /path/to/onepluspad-2pro-mainline/tools/install.py \
  --serial DEVICE_SERIAL --work /path/to/linux-install --phase prepare \
  --rootfs /path/to/rootfs.squashfs
python3 /path/to/onepluspad-2pro-mainline/tools/install.py \
  --serial DEVICE_SERIAL --work /path/to/linux-install --phase install --erase-linux
```

The Linux installer retains its own prerequisites: rooted Android, KernelSU switching components, adb and its build environment. Follow its installation guide. It owns Linux content and activation, not macOS. Linux installation replaces the coexistence entry; enter fastboot again, run `update` below to restore the matching coexistence `boot_a`, then follow the [selector guide](../boot/select/README.en.md#preserve-switching-between-android-ubuntu-and-macos) in Ubuntu to update the `erhai-switch` archive and install the macOS menu. Without the archive update, switching back from Android restores the old boot entry.


### Resume after interruption

Before changing GPT, the installer backs up the complete old `boot_a` and replaces it with the RAM installer, which carries an AVB footer and fills the partition; the installer reads the whole partition back and checks its hash before the table changes. Erasing `boot_a` is not enough: this tablet's ABL refuses `fastboot boot` when `boot_a` lacks an AVB footer (`Load Error`), which would strand the installation. Any reset afterwards starts only the read-only RAM installer, never old Ubuntu on re-pointed partitions. The RAM session retains its 900-second deadline if the host disconnects, and then returns to fastboot.

After GPT has been fully written, resume from fastboot with the original bundle and work directory:

```sh
python3 tools/install resume --serial DEVICE_SERIAL --bundle /path/to/bundle \
  --work /path/to/private-install --erase-android
```

Omit the execution flag for read-only inspection. The tool reads live GPT, requires every geometry, type, name, unique GUID and attribute to match the saved plan, and runs GPT verification. It leaves GPT and backups unchanged and performs only erases/flashes not recorded as complete. An operation interrupted between completion and the host record is repeated; resume is only for an initial installation that has not entered use, never for daily-use Data volumes. An incomplete GPT write is rejected. If inspection still accepts the table, use the saved GPT recovery workflow; otherwise a maintainer must restore the saved GPT from a RAM recovery environment before resuming. Keep the complete work directory. Dual boot still finishes without writing the coexistence boot.

## 5. Upgrade boot payloads

```sh
python3 tools/install update --serial DEVICE_SERIAL --bundle /path/to/new-bundle \
  --work /path/to/private-update
python3 tools/install update --serial DEVICE_SERIAL --bundle /path/to/new-bundle \
  --work /path/to/private-update --erase-android
```

Both commands first display the installed `EFI/DARWIN/VERSION` and candidate version. The first previews; the second authorizes execution. The execution flag is shared, but **update never erases Android, writes root or Data, or changes GPT**. Boot-only updates require an unchanged root content identity and logical Data size. Execution refuses an old ESP without recognizable VERSION metadata rather than guessing compatibility.

The project's own components (graphics plugin, Wi-Fi and Bluetooth services, camera app, command-line tools, peripheral firmware) live in a read-only project image inside `BOOT.BIN` and are replaced together with the kernel collection and the trust cache; the Data volume holds only the user's data and settings. At boot the kernel shows directories of the image read-only over the directories of the same path, but only directories that are the project's own (for example `/opt/erhai`, `/Library/GPUBundles`) and the system's own launchd job directories; directories that you and other software write, such as `/Applications`, `/usr/local/bin` and `/Library/LaunchDaemons`, are not covered and stay writable. The project's programs live under `/opt/erhai`; the commands in `/usr/local/bin` and the app in `/Applications` are symbolic links to them, checked at each boot by a service from the image. Project files that an earlier installation left in those directories are moved to `/private/var/db/erhai-relocated/` at the first boot, not deleted. An update therefore replaces `BOOT.BIN` only. `project_sha256` in `VERSION` identifies the image, and the command displays its value before and after.

Update saves the old `BOOT.BIN`, `VERSION` and any boot image being replaced in `--work/update-backup/`, uploads and checks new files in RAM, then writes `.NEW` files to the dedicated ESP over USB serial, syncs, renames and unmounts it. Other ESP firmware and calibration files are retained. Fastboot writes `boot_a` only when its full-image hash changes. Keep the previous bundle and backup; root upgrades and Data size changes are outside this command's scope.

## 6. Restore Android

With the tablet in fastboot, omit the execution flag to inspect recovery, then run:

```sh
python3 tools/install restore-android --serial DEVICE_SERIAL \
  --installer-image /path/to/installer.img --backup /path/to/private-install/backup \
  --erase-android
```

The tool checks the backup's device, disk and protected partitions, returns to fastboot to write the RAM installer to `boot_a`, temporarily boots it to restore GPT, then uses fastboot to erase `userdata` and `metadata` and restore the original slot-A triplet with `boot_a` last before booting Android. It restores **the partition table saved before installation**; a backup from a dual- or three-system layout retains those partitions. It cannot recover erased Android files or previous Linux/macOS filesystems. Complete Android setup again and retain the unlocked bootloader and host backup.

Normal installation and update do not write slot B, vbmeta, xbl/abl/tz/hyp/aop/devcfg/uefi, persist, calibration, dtbo, recovery or misc. Triplet recovery is the only operation that writes `init_boot_a` and `vendor_boot_a`.
