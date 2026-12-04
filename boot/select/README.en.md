<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# One-time Ubuntu and macOS selection

[中文](README.md)

In dual boot, `boot_a` holds the coexistence entry: the released Ubuntu kernel with its original initramfs and command line, followed by the pmsg selector and the Erhai BootShim. It boots Ubuntu by default. When the existing pmsg ring holds a valid one-time macOS request, the selector clears and reads back the request region before entering the BootShim and board UEFI. Invalid or conflicting records and an unsuccessful clear all select Ubuntu.

Ubuntu on the tablet composes the entry. The host builds only the macOS half, the entry file; whenever the Ubuntu kernel package installs a kernel, the composer builds the entry from that kernel and the entry file, and `erhai-switch` writes it to the switch archive and `boot_a`. `erhai-switch` remains the only writer of `boot_a`. Ubuntu kernel v1.0.1 or later is required: its kernel manifest has `"abl_display_handover": true`, meaning the kernel keeps the voltages the bootloader left on the display rails. The entry keeps the bootloader's display, and a kernel without this property resets in it.

## Entry file

Build it from the project root, from the production ESP-loader image:

```sh
tools/build desktop --inputs /path/to/inputs --output /path/to/build \
  --esp --persistent-data --reset-after 0
python3 tools/boot-build-coexist.py \
  --macos-image /path/to/build/boot-esp-persistent.img --output /path/to/macos-entry.bin
```

The entry file holds the selector, the ESP loader's BootShim and the board values composition needs: the bootloader's load window, the splash framebuffer and the `boot_a` capacity. The selector is compiled once: its offset in the Linux Image, the distance to the BootShim, the original first Linux branch and the Image length are in its `ERHSEL01` parameter block, which the composer fills in. The original Linux Image can be restored from any composed entry. In a dual-boot installation from a bundle, the entry file is the bundle's `macos-entry.bin`.

## Composition

`compose-coexist` is an `erhai-switch-install-ubuntu-images` hook. It runs before a new Ubuntu image set enters the archive, with the staging and source directories as arguments. It needs only the Python standard library and the bundled Android avbtool, so it runs on the tablet and on a build host.

- No entry file installed: nothing is done.
- The staged `boot.img` is the kernel package's released boot: the kernel manifest must have the property above. The composer checks the Linux Image, both ramdisks, the device tree and the command line against the manifest; gives the bootloader the splash framebuffer at `/reserved-memory/splash_region` in the device tree, renaming the node that already reserves it (`splash@fc800000` since v1.0.0) or adding one, so the range is reserved once; places the selector and BootShim behind the Image, checks the load window against the uncompressed length, compresses the kernel with gzip (the bootloader inflates it at the load address) and writes an Android v2 image within the capacity; seals it with an AVB hash footer to the size of `boot_a` (algorithm NONE, rollback metadata from the released boot, a salt derived from the payload, so the same inputs give byte-identical images); and replaces `boot.img` and its line in `SHA256SUMS`.
- The staged `boot.img` is already an entry composed with the same kernel (a rollback from `ubuntu.prev`): it is kept as it is.
- Anything else is refused with a non-zero exit and an unchanged staging directory; `erhai-switch-install-ubuntu-images` then stops, and the archive and `boot_a` stay as they were.

When composition is refused during a kernel upgrade, `erhai-kernel` stays half-configured and apt shows the composer's reason; the tablet keeps booting the previous kernel and entry.

On a build host, a released kernel package shows the result: copy the three images and `SHA256SUMS` from the package's `/usr/lib/erhai/boot/<release>/` to a directory, `meta.json` as `kernel.json` in it, then run

```sh
python3 boot/select/compose-coexist /path/to/staging /path/to/release \
  --entry /path/to/macos-entry.bin --avbtool tools/build-support/avbtool.py
```

## Installing on the tablet

Copy the repository you built from and the entry file to the tablet, then run, in the tablet's Ubuntu, from the repository root:

```sh
sudo boot/select/launcher/install /path/to/macos-entry.bin
```

It adds **Restart into macOS** to the application menu, installs the composer, avbtool and the entry file in `/usr/lib/erhai/coexist/`, places the hook in `/usr/lib/erhai/switch/ubuntu-set.d/`, releases the hold earlier versions set on `erhai-kernel`, and runs, for the kernel Ubuntu boots next, the command the kernel package runs at installation, `erhai-switch-install-ubuntu-images /usr/lib/erhai/boot/<release>`, so the entry is composed and written to the archive and `boot_a` the same way. When that kernel lacks the property above, this step is skipped, the current entry stays, and the entry is composed when the Ubuntu kernel is upgraded. After a new entry file, or a release that changes the composer (the changelog says so), run the command again.

`sudo boot/select/launcher/install --uninstall` removes the menu entry, the hook and `/usr/lib/erhai/coexist/`, then runs the same command, which returns the archive and `boot_a` to plain Ubuntu. To stage the files in an Ubuntu root filesystem, use `make -C boot/select/launcher DESTDIR=/path/to/rootfs ENTRY=/path/to/macos-entry.bin install`, which skips the last step.

## Ubuntu application menu

An active local desktop user can choose **Restart into macOS**. Save your work before clicking as this immediately requests a reboot. Polkit grants this specific action and the helper accepts zero arguments. It runs `tools/reboot-macos`, which reads the ring size from the live DT, writes once to `/dev/pmsg0` and requests a normal reboot. The boot after the next reset again defaults to Ubuntu.

On a Linux build host, `python3 boot/select/check-request.py` checks the actual C decoder against ring phases, bit flips and one-time consumption.
