#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause-Patent
set -eu
src=/private/var/ngpu/install/NativeAdrenoMetal.bundle
dst=/Library/GPUBundles/NativeAdrenoMetal.bundle
/usr/bin/ditto "$src" "$dst"
exec /bin/sh /Library/Scripts/erhai-state.sh --watch --start-gpu </dev/null >/dev/console 2>&1
