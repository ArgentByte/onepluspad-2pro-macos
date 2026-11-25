#!/bin/bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
set -euo pipefail
export ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-
export KBUILD_BUILD_USER=yzddmr6 KBUILD_BUILD_HOST=onepluspad-2pro-mainline KBUILD_BUILD_VERSION=1-yzddmr6
# ccache canonicalizes source paths relative to the object directory. This
# directory layout also preserves the __FILE__ spelling in the release Image.
src=/build/worktrees/kernel-release
obj=/build/kernel-release/erhai
export CCACHE_BASEDIR=/build CCACHE_DIR="$obj/.ccache"
export KCFLAGS="-ffile-prefix-map=$src=/linux -ffile-prefix-map=$obj=/kbuild"
export KAFLAGS="-Wa,--debug-prefix-map=$src=/linux -Wa,--debug-prefix-map=$obj=/kbuild"
export KRUSTFLAGS="--remap-path-prefix=$src=/linux --remap-path-prefix=$RUST_LIB_SRC=/rustc/4d91de4e48198da2e33413efdcd9cd2cc0c46688/library"
echo "$GCC_SHA256  $(command -v aarch64-linux-gnu-gcc)" | sha256sum -c -
args=(-C "$src" "O=$obj" 'CC=ccache aarch64-linux-gnu-gcc' "LOCALVERSION=$LOCALVERSION")
make "${args[@]}" olddefconfig
echo "$CONFIG_SHA256  $obj/.config" | sha256sum -c -
make "${args[@]}" -j8 Image
test "$(cat "$obj/include/config/kernel.release")" = "$KERNELRELEASE_EXPECTED"
echo "$SYMVERS_SHA256  $obj/vmlinux.symvers" | sha256sum -c -
