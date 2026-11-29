#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause-Patent
set -eu
src=/private/var/ngpu/install/NativeAdrenoMetal.bundle
dst=/Library/GPUBundles/NativeAdrenoMetal.bundle
if [ -d "$src" ] && [ ! -f "$dst/Contents/MacOS/NativeAdrenoMetal" ]; then
    /usr/bin/ditto "$src" "$dst"
fi
exec /bin/sh /opt/erhai/libexec/erhai-state.sh --watch --start-gpu </dev/null >/dev/console 2>&1
