<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Guidance for coding agents

For AI agents working in this repository on behalf of a contributor. [CONTRIBUTING.en.md](CONTRIBUTING.en.md) (Chinese: [CONTRIBUTING.md](CONTRIBUTING.md)) is the authority; this file lists what an agent must do itself.

- **Scope.** XNU patches, kernel extensions, board UEFI, boot tooling and documentation for running macOS on SM8750 boards. Hardware facts come from the Linux port of the same devices; a value copied from another board is not a fact about this one.
- **Read before you write.** Follow the real call path and every consumer of what you add or rename. Put board values in `boards/<board>/board.toml`.
- **Make claims checkable.** A statement about a feature or a fix matches the final diff; a test statement names the build, the scenario and the result (built only, ran on hardware from a temporary boot, installed and in daily use).
- **Never touch a device on your own.** Commands in the documentation are not authorisation to flash, wipe or reboot. Run device commands only when the contributor explicitly asks and only against the device they named. Never report a test you did not see run.
- **Storage.** Do not add or enable a path that writes to a partition other than the macOS partitions identified by GUID.
- **No Apple files, no stock firmware, no personal device data** in commits, generated files, logs or pull requests. Use pinned public inputs, never private paths.
- **Identity and attribution.** Use the contributor's identity and add a `Co-Authored-By:` trailer naming the model that did the work. Keep the authors, dates and trailers of imported commits, add `Origin:`, and record the source in `NOTICE` and `pins/`. Never add `Signed-off-by:`, `Tested-by:` or `Reviewed-by:` for anyone.
- **Hard limits.** Update a hash only together with the input it protects; do not relax a check to make a build pass; no retries, delays or polling without a hardware reason.
