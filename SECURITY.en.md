<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Security

[中文](SECURITY.md)

This development port uses a custom kernel and drivers and does not provide the security guarantees of stock Apple hardware. Do not store sensitive data on it.

- An unlocked bootloader is required. The combined image defaults to AVB NONE; signing with a local key does not establish Apple's hardware chain of trust.
- The [board configuration](boards/erhai/board.toml) uses development boot policy (`lp-sip0=2`, `lp-sip1=1`), disables Apple CTRR and supplies a placeholder boot manifest hash. Full SIP, sealed boot and Apple secure boot protection cannot be claimed.
- Kernel collections and trust caches are assembled locally to admit project drivers and graphics components. Ad-hoc signed arm64 programs are supported. Retaining AMFI parameters neither restores the stock trust chain nor means every AMFI check is disabled.
- The default desktop recipe enables automatic login; the random password is stored in `desktop/account.txt` in the build output. Set account policy through a private recipe before deployment and protect build outputs.
- FileVault is unsupported. Read-only system volumes and dedicated-partition write rules prevent accidental writes; they do not encrypt data at rest. USB debugging and kernel logs expose system information; connect only trusted hosts.

## Reporting

Report vulnerabilities in project code through this repository's private vulnerability reporting on GitHub (Security → Report a vulnerability). Do not post exploit details, credentials or private device data in public issues. No response deadline is promised.

Include the affected source commit, a minimal reproducer and impact, removing account, calibration and key material. Coordinate disclosure after a fix is available.
