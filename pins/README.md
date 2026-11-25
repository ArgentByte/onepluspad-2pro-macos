<!-- SPDX-License-Identifier: BSD-2-Clause-Patent -->
# Pinned inputs

Every external input of a build is recorded here: its URL, the exact revision
and a SHA-256. A build uses nothing that is not pinned.

| File | Contents |
| --- | --- |
| `kernel.lock.toml` | Apple XNU source revision and the origin of every imported patch |
| `linux-build.lock.toml` and `linux-toolchain-debs.sha256` | Ubuntu coexistence kernel source, release configuration digest, toolchain inputs and build identities |
| `firmware.lock.toml` | UEFI upstreams the board firmware is built from |
| `apple.lock.toml` | Apple restore image members fetched from Apple's servers at build time |

Apple files are downloaded by the builder from Apple's own servers. They are
never stored in this repository.
