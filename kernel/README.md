<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Kernel

macOS runs on XNU. This directory holds the changes that let XNU boot on
Snapdragon 8 Elite (SM8750) boards, as a patch series on top of the XNU
source Apple publishes. Device drivers are separate kernel extensions and
live in [`../drivers`](../drivers).

## Layout

```
patches/<xnu version>/
  series        the order in which patches apply
  baseline/     generic changes for non-Apple arm64 hardware with 4 KiB pages
  sm8750/       SoC support
  local/        changes that first appeared in this project
config/         kernel configuration fragments
```

Imported patches keep their original author, date and message, and carry an
`Origin:` line naming the repository and commit they came from. The pinned
XNU revision and those origins are recorded in
[`../pins/kernel.lock.toml`](../pins/kernel.lock.toml).

## Working on the kernel

`tools/xnu-tree sync <dir>` creates a Git checkout of the pinned XNU revision
with one commit per patch. Make changes there, commit them, then
`tools/xnu-tree export <dir>` writes the commits back as the patch series.
The series in this directory is the authority; the checkout is disposable.

The patches are derived from XNU and are licensed under APSL-2.0.
