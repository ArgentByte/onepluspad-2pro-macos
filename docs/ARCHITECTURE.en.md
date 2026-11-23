<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Architecture

[中文](ARCHITECTURE.md)

```
stock XBL / TZ / Gunyah → ABL (unlocked, unmodified)
  → board UEFI (firmware/)
  → DarwinBoot: loads the kernel collection and generates the device tree from board parameters (boot/, boards/)
  → XNU at EL1 with 4 KiB pages (kernel/)
  → kernel extensions (drivers/)
  → macOS userland (userland/, image/)
```

- **Gunyah stays at EL2.** EL2 is not available on these devices, so Apple's own 16 KiB kernel cannot run; the kernel is built from the published XNU source instead.
- **SoC and board are separate.** `drivers/soc/` serves every SM8750 board; board differences appear only in `boards/<board>/board.toml` and `drivers/board/<board>/`.
- **Hardware facts come from the Linux port.** Addresses, timings and power sequences follow the mainline Linux drivers and device trees of the same devices.
