<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Frequently asked questions

[中文](FAQ.md)

## What are the default account and password

The account is `erhai` with the password `yzddmr6`, and it is an administrator. Setup Assistant is skipped at first boot and the account logs in to the desktop automatically.

Please change this password in System Settings → Users & Groups after installation. You can also supply your own account settings at build time with `--recipe /path/to/private.toml`; see [building](BUILD.en.md#complete-desktop-build). The build output contains account data; keep it on your own computer.

## How to collect logs

When you open an issue, include the version, the installation method (macOS only or dual boot), the steps to reproduce and the relevant logs:

- **Version**: run `ioreg -p IODeviceTree -n chosen -r -l` in Terminal and copy the `system-firmware-version` line, or attach the contents of `/Library/Application Support/onepluspad-2pro-macos/VERSION`.
- **System log**: soon after the problem, run `log show --last 10m --style compact > ~/Desktop/system-log.txt` and attach the file.
- **App crashes**: crash reports are in `/Library/Logs/DiagnosticReports` and `~/Library/Logs/DiagnosticReports`.
- **Kernel log**: `sudo dmesg > ~/Desktop/kernel-log.txt`.
- **Installation or upgrade errors**: attach the complete terminal output of `tools/install`. Do not attach the backup files in `--work`.

Remove personal information such as serial numbers, Wi‑Fi network names and account names before attaching. Do not report security problems in public issues; see [security](../SECURITY.en.md).

## Why the App Store, iCloud and Apple Account do not work

Apple Account, iCloud, the App Store and FileVault all depend on a Mac's security chip and Apple's secure boot. This tablet has no Apple security chip, and its kernel is compiled by this project; see [security](../SECURITY.en.md). None of them work.

Online system updates do not work either: the system is assembled on your computer from a fixed macOS version. Once this project supports a newer macOS version, changing versions needs a new installation; [upgrading](UPGRADE.en.md) only updates this project's own components.

You can install apps by downloading their arm64 versions from the developers' websites, including apps with only an ad-hoc signature. x86 apps do not run.

## Why video and the aerial lock screen use so much power

Hardware video decoding still has problems and is off by default, so video is decoded in software by the CPU and uses more power than on native macOS.

The aerial lock-screen wallpaper is a 4K HEVC video, also decoded in software. To save power, choose a still picture as the wallpaper in System Settings and do not pick an aerial screen saver.

## Which settings differ from native macOS

Only what had to change:

| Setting | Here | Why |
| --- | --- | --- |
| Setup Assistant, Keyboard Setup Assistant | Skipped | So the tablet is usable straight after installation |
| Language, input sources | Simplified Chinese, with Pinyin – Simplified added (ABC stays selected) | Setup Assistant, where you would pick a language, is skipped, so Chinese is the default; change it in System Settings → General → Language & Region and Keyboard → Text Input |
| Automatic login as `erhai`, administrator | On | Same as above |
| SecureToken for the account | Not enabled | The tablet has no Apple security chip; with it enabled the password cannot be changed |
| Lock delay | One extra system profile setting | Without a security chip the system locks the moment the screen turns off; with this setting, locking follows the native delay |
| Background services watchdogd, PerfPowerServices, audiomxd, AppSSODaemon, cryptexd, apsd, msrpc.* | Off | The hardware or services they need are not on this tablet; left on they only keep failing |
| Hardware video decoding | Off | Still has problems; see the previous section |

The wallpaper, screen saver, password on wake and Spotlight are the same as on native macOS. Security differences are described in [security](../SECURITY.en.md).

## Can it be installed on other SM8750 devices

No. The installer only accepts the 512 GB partition layout of the OnePlus Pad 2 Pro (OPD2413), and it checks the model and project ID and refuses anything else. Do not run it on other devices.

The code keeps the chip's common parts separate from each board's parts. Porting to another SM8750 device means writing that board's parameters and drivers; see [architecture](ARCHITECTURE.en.md) and [contributing](../CONTRIBUTING.en.md).
