<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Upgrading

[中文](UPGRADE.md)

To move an installed system to a new version, use `tools/install update`. It replaces only the boot payload: it does not erase Android, write the system volume or Data, or change the partition table, so your files and settings stay.

## What an upgrade replaces

| Content | During an upgrade |
| --- | --- |
| `BOOT.BIN` and `VERSION` on the ESP | Replaced by the new version: the kernel, the drivers and the project's own components are all in `BOOT.BIN` |
| `boot_a` | Written only when the new bundle's boot image differs from the one on the tablet |
| Other firmware and calibration files on the ESP | Kept |
| System volume (`macos_root`), Data (your files and settings), Android, partition table | Untouched |

The project's own components (graphics plugin, Wi‑Fi and Bluetooth services, camera app, command-line tools, peripheral firmware) live in a read-only project image inside `BOOT.BIN` and are replaced together with the kernel; the Data volume holds only your data and settings. The project's programs live under `/opt/erhai`; the commands in `/usr/local/bin` and the app in the Applications folder are links to them, checked automatically at each boot. Directories such as `/Applications`, `/usr/local/bin` and `/Library/LaunchDaemons` stay writable as usual. When upgrading from an earlier version, project files that the old version left in those directories are moved to `/private/var/db/erhai-relocated/` at the first boot, not deleted. `project_sha256` in `VERSION` identifies the image, and `update` shows its value before and after.

## When it applies

- The programs on the new bundle's system volume and its Data capacity must match the installed ones. The installer checks the system volume's code identity (the code-signing hashes of all its programs), its build inputs (the Apple system images, the files on the volume and the scripts that assemble it) and the Data length in `VERSION`, not the image bytes: after a fresh clone or a rebuild in another build directory, `update` still upgrades in place, without reinstalling or erasing data. If they differ it refuses and writes nothing; changing the system volume or the Data capacity is not an upgrade and needs a new [installation](INSTALL.en.md).
- If the installed ESP has no recognizable `VERSION`, it refuses rather than guess compatibility.
- With dual boot, the installer updates `boot_a` only when it holds the coexistence entry for this bundle's Ubuntu kernel. If Ubuntu's kernel has been upgraded, or Android is currently switched in, it stops and writes nothing; switch back to Ubuntu first, or use a bundle built for the current kernel.

## Steps

1. Build the new version's bundle as in [installation](INSTALL.en.md#1-prepare-the-bundle), with the same layout and Data capacity as the installed system.
2. Put the tablet into fastboot; see [recovery](RECOVERY.en.md#the-tablet-does-not-boot).
3. Preview first, then execute:

   ```sh
   python3 tools/install update --serial DEVICE_SERIAL --bundle /path/to/new-bundle \
     --work /path/to/private-update
   python3 tools/install update --serial DEVICE_SERIAL --bundle /path/to/new-bundle \
     --work /path/to/private-update --execute
   ```

   Both commands first show the installed version and the new version. The first only previews; the second executes. **update does not erase Android, does not write the system volume or Data, and does not change the partition table.** The older spelling `--erase-android` works here the same as `--execute`. If the ESP has no sensor calibration pack, update reads the sensors again and adds it.

4. When it finishes, the tablet restarts into the new version.

During execution, the installer first backs up the old `BOOT.BIN`, `VERSION` and any `boot_a` it replaces to `--work/update-backup/`, transfers the new files into the RAM installer and checks them, then over USB serial writes `.NEW` files on the ESP, syncs, renames them and unmounts. Fastboot writes `boot_a` only when the full image hash has changed.

## Rolling back

Keep the old bundle and `--work/update-backup/`. If the new version has problems, run `update` again with the old bundle to put the old `BOOT.BIN` back.

## Checking the version

- In Terminal, run `ioreg -p IODeviceTree -n chosen -r -l` and look at `system-firmware-version` (project version and commit).
- `uname -v` shows the kernel's project version.
- `/Library/Application Support/onepluspad-2pro-macos/VERSION` records the project version, commit and build date.

See [system version and licenses](SYSTEM-IDENTITY.en.md).
