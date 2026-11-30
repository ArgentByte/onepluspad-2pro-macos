<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Installation

[中文](INSTALL.md)

This page covers the first installation. To move an installed system to a new version see [upgrading](UPGRADE.en.md); to restore Android or get back after a failed installation see [recovery](RECOVERY.en.md).

> [!CAUTION]
> Installation erases all data on the tablet: Android, Linux and macOS user data are all lost. The installer backs up only the partition table and boot partitions, not your files. Back up yourself first.

## Before you start

### Supported model

- OnePlus Pad 2 Pro, model OPD2413, 512 GB version. The installer only accepts the 512 GB partition layout and rejects other capacities.
- The bootloader is unlocked and the active slot is A.
- Ubuntu does not need to be installed first.

### Computer requirements

| Purpose | Requirements |
| --- | --- |
| Building the bundle | An x86_64 Linux computer with Docker, Python 3.12 or later, Git, GNU patch and dpkg-deb; assembling the system volume also needs QEMU with access to `/dev/kvm`; the full list is in [building](BUILD.en.md). About 70 GiB free on a Linux file system that supports sparse files; the build needs access to Apple and GitHub |
| Apple developer files | The iPhoneOS SDK from Xcode 26.5, the macOS SDK from Xcode 26.1 and Kernel Debug Kit 26.5.2, downloaded from the Apple Developer website, which requires signing in; where to put them is in [build inputs](BUILD.en.md#inputs) |
| Installing | A Linux or macOS computer with Python 3.11 or later, fastboot and permission to access USB serial devices. It can be the same Linux computer as the build host |
| Connection | A USB-C data cable |

On a 12-core computer with 32 GB of memory, building from an empty directory to the bundle takes about an hour, not counting downloads. The inputs take about 40 GB and the build directory about 70 GB.

On Linux, install the udev rule once:

```sh
sudo install -m 644 tools/installer/70-onepluspad-2pro-macos-installer.rules /etc/udev/rules.d/
sudo udevadm control --reload
```

It lets the installer access the tablet's serial port and keeps ModemManager away from that port, so it does not type AT commands into the installer shell. Without it, or with an older copy, the installer stops before booting the tablet.

### What gets erased

| Partition | During installation |
| --- | --- |
| Android `userdata`, `metadata` | Erased; `userdata` shrinks to 16 GiB |
| Space after `userdata` | Repartitioned for macOS, plus Linux with dual boot |
| `boot_a` | Replaced by the macOS boot entry; with dual boot it first holds the RAM installer, and becomes the coexistence entry after Linux is installed |
| Stock bootloaders, firmware, Android system partitions, slot B, vbmeta, persist and calibration partitions | Untouched |

Before writing, the installer backs up the current partition table, the three current slot-A boot partitions (`boot_a`, `init_boot_a`, `vendor_boot_a`) and the stock Android versions of these three partitions to `--work/backup/` on the computer. These backups are the only basis for restoring Android; see [recovery](RECOVERY.en.md#where-the-backups-are). Slot B is not a recovery option.

### Where the tablet stops when something fails

On an error the installer stops and does not retry writes. The tablet ends up in one of these states:

| Progress | Where the tablet stops | How to get back |
| --- | --- | --- |
| Read-only preview, or before any write | RAM installer; returns to fastboot when the session ends, or once the host has sent no command for 900 seconds | Nothing changed. `fastboot reboot` returns to the previous system |
| `boot_a` holds the RAM installer, partition table not yet changed | Every restart enters the RAM installer, which then returns to fastboot | The partition table is unchanged. Flash the saved `boot_a` back to return to the previous system; see [recovery](RECOVERY.en.md#installation-stopped-midway) |
| Partition table written, erasing or flashing not finished | Same as above | Run `resume` with the same bundle and the same `--work`; see [resume after interruption](#resume-after-interruption) |
| Partition table not completely written | Same as above | `resume` refuses; follow [recovery](RECOVERY.en.md#installation-stopped-midway) |
| Dual boot: macOS written, Linux not yet installed | Same as above | Install Linux with the commands the installer printed at the end; see [dual boot](#5-linux-and-macos-dual-boot) |

## 1. Prepare the bundle

The bundle is built locally and contains Apple files and inputs from this tablet; it cannot be distributed. Prepare the inputs directory as [build inputs](BUILD.en.md#inputs) describes, put the tablet in bootloader fastboot connected to the computer, then run one command (`--layout macos` for macOS only, `--layout dual` for dual boot):

```sh
tools/build bundle --inputs /path/to/inputs --output /path/to/build --layout macos --serial DEVICE_SERIAL
```

The command first builds the Linux kernel and the RAM installation environment, then starts the tablet once to read its memory map without writing anything; the tablet returns to fastboot and is not touched again. The Data capacity follows from the layout and the system volume's real size. It ends by printing the installation command; the bundle is in `/path/to/build/bundle-macos` (or `bundle-dual`). With a memory map already in the inputs directory, `--serial` can be left out. The step-by-step commands are in [building](BUILD.en.md#step-by-step-developers).

Auto-brightness and auto-rotation use this tablet's sensor calibration pack, which the installer makes itself: in the read-only RAM environment it reads the sensor registry from the `persist` partition and the SoC identity, combines them with the bundled stock sensor configuration and writes the pack to the ESP. No Ubuntu and no manual step is needed. If they cannot be read, the installer warns and carries on without auto-brightness and auto-rotation; a later `update --execute` with the same bundle tries again. Keep `--work` outside the project checkout.

## 2. Read-only preview and backups

Start with the tablet in bootloader fastboot, not fastbootd. Run without the execution flag first:

```sh
python3 tools/install --serial DEVICE_SERIAL --bundle /path/to/bundle \
  --layout macos --work /path/to/private-install
```

The tool temporarily boots a RAM installer with `fastboot boot`, checks the model, project ID, device identity and GPT over USB serial, prints the current partitions, complete proposed layout and write commands, then returns to fastboot. By default it does not edit GPT, erase or flash partitions. One serial device is detected automatically; with multiple devices use `--port /dev/ttyACM0` on Linux or `/dev/cu.usbmodem…` on macOS. Selecting a port does not replace identity checks.

Execution requires `--erase-android`. **This repartitioning installation destroys Android, Linux and macOS user data.** Before any storage write, the installer saves and checks transfers of the current GPT, current slot-A triplet and original Android triplet in the host's `--work/backup/`. With existing Linux, the original triplet comes from the `erhai-switch` archive mounted with `ro,noload`; with a stock layout it defaults to the current triplet. If boot components were modified, or macOS alone was installed previously, supply `--android-backup /path/to/original-android` containing this device's original full `boot_a.img`, `init_boot_a.img` and `vendor_boot_a.img`. A modified boot image is not a stock backup.

Use a new `--work` directory for every installation; never overwrite an earlier backup. GPT and boot backups do not contain user files: back those up separately. A write failure stops the tool without retrying writes; retain the backup and follow [recovery](RECOVERY.en.md).

## 3. Partition layout and capacity

The installer accepts the documented 512 GB stock layout, Linux dual-boot layout and compatible three-system layout. Unknown starts, types, names or capacities are rejected. The RAM environment's distribution `sgdisk` edits GPT, preserving the first fourteen stock partitions and userdata's start, type, unique GUID and attributes. `userdata` becomes 16 GiB; subsequent allocations use 8 MiB alignment.

| `--layout` | Allocation after Android | Boot entry |
| --- | --- | --- |
| `macos` | 1 GiB ESP, root, then Data uses all remaining space | Direct macOS boot, no OS selector |
| `dual` | Linux followed by macOS; equal total shares within 8 MiB | Coexistence selector, Ubuntu by default and macOS on a one-time request |

Linux uses 60 GiB for `linux_rootfs` and the remainder for `linux_data`. `macos_root` is at least 48 GiB, so a later, larger system volume can be flashed in place without repartitioning and erasing Data; a longer full logical length of `root.img` is rounded up to alignment instead. Do not use the sparse file's allocated disk space. `macos_esp` must have the EFI System type; `macos_root` and `macos_data` must have the Apple APFS type.

Overlay capacity: with `N=ceil(logical_Data_bytes/4096)`, `macos_data` needs at least `4096*(1+ceil(N/32768)+N)` bytes. On the 512 GB layout with a 48 GiB root, macOS-only provides about 394.969 GiB for the Data partition. Dual boot allocates about 221.984 GiB each to Linux and macOS, including about 172.984 GiB for macOS Data. Packaging computes the largest whole-MiB Data capacity from the target layout and actual root length: 177130 MiB for dual boot and 404435 MiB for macOS only in this example. Query the capacity as described in BUILD, then build the Data seed and BOOT.BIN with that value; packaging rejects a mismatch. Each layout needs its own full-capacity payload. Existing filesystems are not grown automatically.

ESP, the complete root and the Data initialization block are written as Android sparse images using `fastboot -S 256M flash`. The Data seed is inside `BOOT.BIN`; **never flash APFS `data.img` or `scratch-data.img` to `macos_data`**. Installation initializes the overlay header; the driver subsequently expands the seed. Firmware/XNU storage rules remain unchanged; the destructive host installation workflow is a separate explicit operation.

## 4. macOS only

```sh
python3 tools/install --serial DEVICE_SERIAL --bundle /path/to/bundle \
  --layout macos --work /path/to/private-install --erase-android
```

After backup, the tool returns to fastboot, writes the RAM installer to `boot_a`, temporarily boots it again, reads it back, edits GPT, returns to fastboot, checks new capacities, erases `userdata` and `metadata`, writes the three macOS partitions, then writes the direct `boot_a` and reboots. It leaves `init_boot_a` and `vendor_boot_a` unchanged and installs no OS switching menu. Android system and firmware partitions remain; recovery uses the original host backup.

## 5. Linux and macOS dual boot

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

The Linux installer retains its own prerequisites: rooted Android, KernelSU switching components, adb and its build environment; prepare them as its documentation says. It installs and activates Linux and does nothing for macOS.

Once Linux is installed and the tablet has started Ubuntu once, return it to bootloader fastboot and write the coexistence entry with the bundle you installed from. The first command previews read-only, the second writes:

```sh
python3 tools/install update --serial DEVICE_SERIAL --bundle /path/to/bundle --work /path/to/private-coexist
python3 tools/install update --serial DEVICE_SERIAL --bundle /path/to/bundle --work /path/to/private-coexist --execute
```

The entry is written only when `boot_a` holds exactly the Ubuntu this bundle is built for: the same kernel, command line, OS version, `init_boot_a` and `vendor_boot_a`. Otherwise nothing is written and each difference is listed, for example an upgraded Ubuntu kernel or Android being active. The old `boot_a` is saved to `--work/update-backup/`, the new one is read back, and the tablet restarts into Ubuntu. Then, in Ubuntu, refresh the `erhai-switch` archive and install the "Restart to macOS" entry as [the coexistence entry](../boot/select/README.en.md#preserve-switching-between-android-ubuntu-and-macos) describes. The sealed image it asks for is the bundle's `boot-dual.img`: copy it and this repository's `tools/boot-update-switch-store.py` to the tablet and run the tool there. Without the refreshed archive, switching from Android back to Ubuntu restores the old entry.

### Resume after interruption

Before changing GPT, the installer backs up the complete old `boot_a` and replaces it with the RAM installer, which carries an AVB footer and fills the partition; the installer reads the whole partition back and checks its hash before the table changes. Erasing `boot_a` is not enough: this tablet's ABL refuses `fastboot boot` when `boot_a` lacks an AVB footer (`Load Error`), which would strand the installation. Any reset afterwards starts only the read-only RAM installer, never old Ubuntu on re-pointed partitions. If the host disconnects, the RAM session returns to fastboot 900 seconds after the last command; however slow a transfer is, the session does not end while the host is still sending commands.

After GPT has been fully written, resume from fastboot with the original bundle and work directory:

```sh
python3 tools/install resume --serial DEVICE_SERIAL --bundle /path/to/bundle \
  --work /path/to/private-install --erase-android
```

Omit the execution flag for read-only inspection. The tool reads live GPT, requires every geometry, type, name, unique GUID and attribute to match the saved plan, and runs GPT verification. It leaves GPT and backups unchanged and performs only erases/flashes not recorded as complete. An operation interrupted between completion and the host record is repeated; resume is only for an initial installation that has not entered use, never for daily-use Data volumes. An incomplete GPT write is rejected. If inspection still accepts the table, use the saved GPT recovery workflow ([restore Android](RECOVERY.en.md#restore-android)); otherwise write nothing more, keep the whole `--work` directory, and open an issue with the installer's complete output. Keep the complete work directory. Dual boot still finishes without writing the coexistence boot.

Normal installation and upgrades do not write slot B, vbmeta, xbl/abl/tz/hyp/aop/devcfg/uefi, persist, calibration, dtbo, recovery or misc.
