<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Changelog

[中文](CHANGELOG.md)

## 0.3.0

2026-12-05

Major release: the cover's trackpad goes through the native trackpad driver, the stock charger starts fast charging soon after it is plugged in, and the on-screen keyboard works on the lock screen and in the login window.

- **Keyboard cover**: the trackpad is now handled by the system's native trackpad driver: scrolling with momentum, smooth zoom and three- and four-finger gestures that follow the fingers, adjustable in System Settings → Trackpad. The driver used to turn contacts into mouse motion and scroll-wheel steps (PR #16, by EnglandLobster).
- **Charging**: fast charging starts soon after the stock SUPERVOOC charger is plugged in. It used to charge at about 10 W for about a minute first: the adapter's first ask at the end of the handshake came before we were ready and was declined, and the pause before it asked again was taken for a lost connection, so the handshake restarted four times before falling back. As in the vendor driver, a declined ask now stops the frame timeout.
- **Camera**: the front and rear cameras no longer swap red and blue (red objects looked blue). Both sensors read out in BGGR order when not flipped; they were treated as RGGB (#9, PR #11, by bigshezhang).
- **System**: updating from an earlier version no longer resets a computer name the user changed (#10, PR #12, by bigshezhang).
- **Build**: extracting the Apple SDK on Linux no longer writes placeholder bytes for files hard-linked across directories in the archive; thousands of headers were damaged and `gop-shot` failed to compile (PR #14, by wuyi-levard).
- **Touch**: the on-screen keyboard (Accessibility Keyboard) now shows after login, on the lock screen and at the login window, so text and passwords can be entered without a physical keyboard. Only its switch had been turned on: the entry that selects which panel to show was missing, so its process ran and no keyboard appeared, and the login window had it off. On an installed tablet, turn Accessibility Keyboard off and on once in System Settings → Accessibility → Keyboard; for the login window as well, select it in the accessibility options of System Settings → Lock Screen.

## 0.2.2

2026-12-04

A fix release: with dual boot, the Ubuntu kernel upgrades to v1.0.2 again.

- **Dual boot**: Ubuntu kernels from v1.0.2 install again. The v1.0.2 kernel grew by about 15 MiB, the composed entry outgrew the 96 MiB of `boot_a`, and `erhai-kernel` 1.0.2 was left unconfigured; Ubuntu failed safely as designed, with `boot_a` and the switch archive untouched (OnePlus Linux issue #38). The entry now carries the kernel gzip-compressed and the bootloader inflates it, leaving about 42 MiB with v1.0.2. The composer lives in Ubuntu and does not update through APT: on a tablet with dual boot, run `sudo boot/select/launcher/install /usr/lib/erhai/coexist/macos-entry.bin` once more in Ubuntu from this release's repository (the entry file is unchanged, so the installed one will do), then `sudo dpkg --configure -a` to finish the stuck kernel package. When you update macOS with `tools/install update`, the installer points to this step too.

## 0.2.1

2026-12-04

A fix release: System Settings and other apps no longer quit while scrolling smoothly, a regression in 0.2.0.

- **System**: fixed a regression in 0.2.0: System Settings and other apps quit while scrolling smoothly. 0.2.0 removed the work-interval privilege that every process had been given, while open-source XNU checks that privilege on every work interval it creates; work intervals now follow the macOS rules, so an app's CA_CLIENT interval and grouped audio or default intervals need no privilege, and every other type still does (PR #7, by EnglandLobster).
- **System**: a work interval releases its thread group when it is freed. These thread groups were never released before, so every app left at least one behind (PR #7).

## 0.2.0

2026-12-04

A major release for charging. The stock SUPERVOOC charger charges directly through the two charge pumps, PD and QC chargers are raised to 9 V, and the system manages charging by the cell temperature. It also fixes external USB devices, library loading in third-party apps and the off-colour lock screen, and supports the Apple Magic Mouse.

- **Display**: fixed the lock screen flickering after wake with some frames in red/blue-swapped colours, and the off-colour patches left on the desktop. Turnip read linear BGRA framebuffers back from GPU tile memory without resetting the channel order.
- **USB-C**: fixed the controller's interrupt never arriving in host mode. Apple's xHCI driver unregisters and registers its interrupt again within one session, and every enable after that was refused, so no event was handled and external devices could not enumerate. A host session now uses the controller's hardware interrupt (#1).
- **Apps**: fixed ad-hoc signed apps failing to load their own or third-party libraries, frameworks and plug-ins (Electron, Python extensions, Node.js native modules), and programs with the `com.apple.security.cs.disable-library-validation` entitlement failing the same way (#4). The kernel configuration kept the iOS code-signing options, which force library validation on every process; the code-signing and security options now match macOS.
- **Charging**: charging is now one model: a path is chosen by the kind of charger, a path that fails falls back to the next one, and the system decides when the battery is full, when to recharge, and the charge voltage and current for the cell temperature.
  - The stock SUPERVOOC charger now charges directly through the tablet's two charge pumps; USB PD chargers with PPS charge through the pumps too, at the current the charger grants, up to 5 A; QC chargers are raised to 9 V.
  - USB PD chargers actually stayed at 5 V: the charger firmware reports a PD charger sitting at 5 V as a computer's USB port, so the driver never asked for 9 V (#2). The source is now identified from the adapter type property and the Type-C contract.
  - New cell supervision: charging stops when the battery is full and resumes when the voltage falls back; the charge voltage follows temperature bands, the charge current is limited when cold, and charging stops on cell over-voltage. None of this was done before; only the firmware's defaults applied.
  - A charge the firmware's own charge timer ended is started again automatically.
  - While a charger is connected (other than a computer's USB port) and the battery is not full, the system does not sleep.
  - The 80% limit of the `erhai-charge-limit=80` boot argument applies to every power source.
- **Dual boot**: Ubuntu on the tablet now composes the coexistence entry, and composes it again with the new kernel at every Ubuntu kernel upgrade; `erhai-kernel` is no longer held at its current version. Ubuntu kernel v1.0.1 or later is required.
  - The bundle carries the macOS entry file `macos-entry.bin`; one command in the tablet's Ubuntu installs the entry and the "Restart to macOS" menu item, and releases the hold earlier versions set.
  - With dual boot, `install update` updates only the ESP and no longer writes `boot_a`; when the macOS half of the entry in `boot_a` differs from the new bundle's, it ends by asking to reinstall the entry in Ubuntu with the new entry file.
- **Build**: no Linux kernel is compiled. The RAM installer uses the kernel of the OnePlus Ubuntu v1.0.1 release, and the macOS boot images take their ABL device tree from the same release.
- **Bluetooth**: a paired Apple Magic Mouse works. The kernel collection did not keep its driver `AppleBluetoothMultitouch`, so the mouse connected but produced no input (PR #5, by linux0922).
- **Build**: a rebuild reuses the system volume's file inventory, checks each Apple input file once and no longer redoes unchanged steps.
- **Contributing**: a contribution standard and the self-check script `tools/pr-check`; continuous integration runs the same checks on pull requests.

## 0.1.2

2026-12-02

A fix release: the clock without a network, NVRAM settings kept across restarts, the Wi‑Fi country code from the region and a larger scan list, each tablet's own identity and name, TRIM on the Data volume, and absorbed upstream fixes.

- **Graphics**: four Metal frontend improvements from lenzhang's 8 Pro project: WindowServer's encoding thread runs at its compositor thread's priority with fewer wake-ups; Chrome and other browsers get GPU WebGL and WebGPU; kernels Core Image compiles at run time get their function reflection and keep the caller's compiler arguments.
- **Installation**: one bundle installs on several tablets. The hardware UUID (from which the Bluetooth address follows) and the Wi‑Fi address are no longer fixed at build time: the installer generates them at random for each tablet, writes them to the ESP, and they go into the device tree at startup. Tablets installed from one bundle used to share these values, and every tablet had the same Wi‑Fi address. An installed tablet gets its identity at the next upgrade; its hardware UUID and Bluetooth and Wi‑Fi addresses change then, and Bluetooth devices have to be paired again.
- **Security**: the kernel's random seed at startup differs on every boot. It used to be generated at build time and was the same on every boot of a boot payload.
- **Clock**: a startup without a network no longer starts in 1970. When the system sets the time, the offset goes into the power management chip's real-time clock (where Linux keeps it too), and the next startup, of macOS or Linux, begins from that time. While the real-time clock has no offset yet, the later of the build time and the last time before shutdown is the starting point, on every startup.
- **Settings**: settings macOS writes to NVRAM while it runs survive a restart. The tablet has no NVRAM storage, and they used to be lost. Variables the system writes again at every startup (the display brightness, for example) are not kept this way.
- **Wi‑Fi**: the country code follows the system region (CN for Simplified Chinese) instead of the firmware's default, US, and a change of country the system asks for reaches the firmware. The scan list holds up to 128 networks instead of 32; when it is full the strongest stay, and the network in use always stays.
- **Network**: each tablet has its own computer name, "OnePlus Pad 2 Pro (XXXX)", and local host name, with XXXX from its Wi‑Fi address. All tablets used to have the same name on the network.
- **Storage**: Data blocks APFS frees are unmapped (TRIM) on the UFS device, only within macOS's Data partition; not enabled when the storage device does not support it, and the boot argument `data-store-unmap=0` turns it off.
- **Memory**: with hardware video decoding off (the default), 256 MiB of memory is no longer taken at startup.
- **Restart and shutdown**: a restart or shutdown stuck for more than 120 seconds is completed by the system itself, without a long press of the power key.
- **Wi‑Fi**: a quick off and on no longer loses the off acknowledgement; the join helper accepts receipts only for the current association and tries once more when the join at startup did not succeed (upstream fixes).
- **Lid**: opening the keyboard cover tells the system first, so the tablet no longer goes back to sleep right after it is opened (upstream fix).
- **Thermal**: an invalid temperature sample is read again and taken the way Linux takes it; 5–9 % of the samples used to miss a sensor, and a sensor that stayed invalid counted as cool.
- **USB debugging**: the device controller recovers by itself with a soft reset when it wedges, and reconnects to the computer (upstream fix).
- **Installation**: when upgrading an installed tablet, the installer can write a second file to the ESP in the same session (for example the tablet's identity); the RAM installer lacked `mountpoint`, so the ESP stayed mounted and the second mount failed.
- **Build**: rebuilding on an existing output now recompiles the Metal plugin, Turnip and the graphics bundle when their inputs change. They used to be reused whenever the old files were present, so 0.1.1 built on a 0.1.0 output kept the old Turnip and missed the 0.1.1 GPU memory cache budget fix. If you built that way, run `tools/build bundle` once more with the current version; builds in a fresh output are not affected.
- **Build**: the few files and the XNU patches taken from community sources (Droid-VM, veil, lenzhang, UniXNU, DarwinBoot, Project-SunUEFI, UniXNU-erhai) ship with the repository instead of being downloaded one by one; their origins and licences are listed in `NOTICE`. The build products are unchanged.
- **Build**: the optional path that re-extracted stock firmware from a full OTA package is gone; the stock files ship with the repository.
- **Build**: the RAM installer is now the same on every build.
- **Documentation**: the home page and the FAQ state which tablets are supported: 512 GB storage with 12 GB or 16 GB of memory.

## 0.1.1

2026-12-01

A fix release for the problems found in daily use on the night 0.1.0 was published.

- **Touch**: the touchscreen did not respond after a fresh installation. The touch firmware was never part of the build; it is now bundled and installed.
- **Graphics**: the screen flickered with many apps open, and apps such as Freeform and Weather crashed. The GPU driver now uses upstream's paged GPU memory, so the mapping table and the number of connections no longer hit fixed limits; under the same load, refused GPU connections went from 9 processes per run to none. Chrome recognises the GPU.
- **Chrome and other third-party apps**: they crashed with a pointer authentication failure when throwing an exception. arm64 apps now run with all user pointer authentication keys off, as on Apple hardware.
- **System Settings**: panes that need an administrator to unlock them (Date & Time, for example) rejected the correct password. Credential checks now run in Apple's AppleCredentialManager in its software mode.
- **System services**: usermanagerd crashed at boot. The persistent Data volume is no longer marked as ephemeral storage.
- **Storage**: the disks report as internal solid-state drives.
- **Defaults**: a fresh installation presets the time zone from the system language (Shanghai for Simplified Chinese) and no longer downloads macOS updates it cannot install.
- **Build and upgrade**: `tools/build bundle --development` opens the USB debug channel (off by default); `tools/install update` can be run repeatedly with the same work directory; changing a kernel patch no longer requires a fresh build directory.

## 0.1.0 (preview)

2026-11-30

The first preview that can be installed and used day to day. Some features are still in development, and it is not yet recommended as your main system; read the [disclaimer](README.en.md#disclaimer) before use.

### What it can do

- **Installation**: install with one command on a computer, macOS alone or as a dual-boot setup with Linux. Before writing, the installer backs up the partition table and boot partitions to the computer, so Android can be restored if something goes wrong.
- **Upgrades**: only the boot payload is replaced; the system volume and your files and settings in Data stay untouched.
- **System**: macOS 27.3 developer beta, booting straight to the desktop in Simplified Chinese by default, with Pinyin input. The system files are downloaded from Apple's servers at build time.
- **Performance**: all eight CPU cores on, single-threaded about 104% and multi-threaded about 98% of Linux on the same tablet; Adreno 830 hardware graphics acceleration, 120 Hz screen.
- **Touch and input**: touchscreen, active pen (pressure, tilt), keyboard cover (keyboard, touchpad and gestures), USB keyboards and mice.
- **Display**: auto-brightness, auto-rotation, screen off when the keyboard cover closes.
- **Connectivity**: Wi‑Fi, Bluetooth, USB-C peripherals.
- **Sound**: six speakers, two microphones.
- **Power**: battery level, USB PD 9 V fast charging, sleep and wake.
- **Cameras**: front and rear photos (dedicated app), torch.

### Known issues

- Hardware video decoding is off by default; video and the aerial lock-screen wallpaper are decoded in software and use a lot of power.
- External displays do not work yet.
- Bluetooth peripherals cannot be paired yet.
- The original 67 W fast charging and deep standby are not supported yet.
- Apple Account, iCloud, the App Store, online system updates, FileVault and x86 apps are not available.
- The installer supports only the 512 GB model.
- With dual boot, Ubuntu's kernel package is held at its current version.

Details for each item are in the [status on the front page](README.en.md).
