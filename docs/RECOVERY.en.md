<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Recovery

[中文](RECOVERY.md)

This page covers how to get back when something goes wrong. First see where the tablet has stopped, then follow the matching section. Almost every recovery uses the backups saved on the computer during installation, so read [where the backups are](#where-the-backups-are) first.

| Symptom | Section |
| --- | --- |
| The tablet stops in fastboot, or restarts by itself without reaching the desktop | [The tablet does not boot](#the-tablet-does-not-boot) |
| Installation stopped midway | [Installation stopped midway](#installation-stopped-midway) |
| Dual boot, you want to get back to Ubuntu | [Back to Ubuntu with dual boot](#back-to-ubuntu-with-dual-boot) |
| You want to return to stock Android | [Restore Android](#restore-android) |

## Where the backups are

During installation and upgrades, the installer stores its backups on the computer in the directory given by `--work`:

| Location | Contents | When it is used |
| --- | --- | --- |
| `backup/gpt.bin`, `backup/table.txt`, `backup/backup.json` | The partition table from before installation and its record | Restoring the partition table when restoring Android |
| `backup/current/` | `boot_a.img`, `init_boot_a.img`, `vendor_boot_a.img` of slot A from before installation | Returning to the previous system while the partition table is still unchanged |
| `backup/android/` | The stock Android versions of these three boot partitions | Restoring Android; booting Android before installing Linux with dual boot |
| `install-state.json` | How far the installation got | Resuming an interrupted installation |
| `update-backup/` | `BOOT.BIN`, `VERSION` and any replaced `boot_a` from before an upgrade | Comparing and rolling back after a problem with an upgrade |

Keep the entire `--work` directory of every installation and upgrade, and the matching bundle (recovery uses its RAM installer `installer.img`). Use a new `--work` for every installation and never overwrite old backups. These backups hold only the partition table and boot partitions, **not your files**.

## The tablet does not boot

**Entering fastboot**: use the same method you used to enter fastboot when unlocking the bootloader; with Ubuntu installed you can also run `sudo reboot bootloader` in Ubuntu. If the tablet does not respond at all, hold the power key to force a restart.

**macOS does not reach the desktop**: the boot guard checks 180 seconds after power-on whether the desktop has started, and restarts the tablet if not. With dual boot the restart returns to Ubuntu. With macOS only, the restart starts macOS again; if it keeps failing to reach the desktop, enter fastboot and continue below.

With the tablet in fastboot you can:

- **A problem right after an upgrade**: run `update` once with the old bundle to go back to the old version; see [rolling back an upgrade](UPGRADE.en.md#rolling-back).
- **Look at the tablet's current state first**: the command below is read-only; it starts the RAM installer, checks the model, prints the current partition table and returns to fastboot without writing.

  ```sh
  python3 tools/install inspect --serial DEVICE_SERIAL \
    --installer-image /path/to/bundle/installer.img
  ```

- **Return to stock Android**: see [restore Android](#restore-android). This erases data.
- **Install again**: follow [installation](INSTALL.en.md) from the start with a new `--work`. This erases data.

## Installation stopped midway

On an error the installer stops and does not retry writes. Depending on where it stopped:

- **The partition table has not changed yet**: the previous system is still there; only `boot_a` now holds the RAM installer, so every restart enters it and returns to fastboot. Flash the saved `boot_a` back to return to the previous system:

  ```sh
  fastboot -s DEVICE_SERIAL flash boot_a /path/to/private-install/backup/current/boot_a.img
  fastboot -s DEVICE_SERIAL reboot
  ```

  If you are not sure whether the partition table has changed, run the read-only command above first: it prints the current partition table.

- **The partition table has been written, but erasing or flashing did not finish**: run `resume` with the same bundle and the same `--work`; see [resume after interruption](INSTALL.en.md#resume-after-interruption).
- **The partition table was not completely written**: `resume` refuses. If the current table still passes inspection, restore the saved table with [restore Android](#restore-android) below; otherwise write nothing more, keep the whole `--work` directory, and open an issue with the installer's complete output.

## Restore Android

Returns the tablet to the partition table from before installation and stock Android. **This erases `userdata` and `metadata`.**

With the tablet in fastboot, omit the execution flag to inspect recovery, then run:

```sh
python3 tools/install restore-android --serial DEVICE_SERIAL \
  --installer-image /path/to/installer.img --backup /path/to/private-install/backup \
  --erase-android
```

The tool checks the backup's device, disk and protected partitions, returns to fastboot to write the RAM installer to `boot_a`, temporarily boots it to restore GPT, then uses fastboot to erase `userdata` and `metadata` and restore the original slot-A triplet with `boot_a` last before booting Android. It restores **the partition table saved before installation**; a backup from a dual- or three-system layout retains those partitions. It cannot recover erased Android files or previous Linux/macOS filesystems. Complete Android setup again and retain the unlocked bootloader and host backup.

Triplet recovery is the only operation that writes `init_boot_a` and `vendor_boot_a`.

## Back to Ubuntu with dual boot

- **From macOS to Ubuntu**: just restart normally. The coexistence entry boots Ubuntu by default; “Restart to macOS” applies only to the next boot.
- **macOS does not start**: the boot guard restarts the tablet into Ubuntu; see [the tablet does not boot](#the-tablet-does-not-boot).
- **Ubuntu can no longer start macOS**: upgrading Ubuntu's kernel package `erhai-kernel` replaces the coexistence entry. Installing the “Restart to macOS” menu holds it at its current version; do not release the hold. To change the kernel, first rebuild the coexistence entry for the new kernel; see the [coexistence entry](../boot/select/README.en.md#preserve-switching-between-android-ubuntu-and-macos).
- **From Android to Ubuntu**: use the Linux project's `erhai-switch to-ubuntu`. After installing the coexistence entry, update its Ubuntu archive as described in the [coexistence entry](../boot/select/README.en.md#preserve-switching-between-android-ubuntu-and-macos); otherwise switching back restores the old entry without macOS.
- **Dual-boot installation half done** (macOS written, Linux not yet installed): `boot_a` holds the RAM installer and a restart returns to fastboot. Install Linux with the commands the installer printed; see [dual boot](INSTALL.en.md#5-linux-and-macos-dual-boot).
