#!/bin/bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
set -eu
export WORKSPACE=$PWD EDK_TOOLS_PATH=$PWD/Mu_Basecore/BaseTools
export PACKAGES_PATH=$PWD/Platforms/OnePlus:$PWD/Mu_Basecore:$PWD/Common/Mu:$PWD/Common/Mu_OEM_Sample:$PWD/Silicon/Qualcomm:$PWD/Silicon/Silicium
export PYTHON_COMMAND=python3 SOURCE_DATE_EPOCH=1790000000
export PATH=$EDK_TOOLS_PATH/Source/C/bin:$EDK_TOOLS_PATH/BinWrappers/PosixLike:$PATH
make -j6 -C "$EDK_TOOLS_PATH/Source/C" GenFw GenFv GenSec GenFfs LzmaCompress GenCrc32 VfrCompile
mkdir -p Conf
for f in tools_def build_rule target; do cp "$EDK_TOOLS_PATH/Conf/$f.template" "Conf/$f.txt"; done
read -r base size blocks < <(python3 - <<'PYTHON'
import tomllib
from pathlib import Path
config = tomllib.loads(Path("Resources/Configs/erhai.toml").read_text())["uefi_fd"]
print(hex(config["base"]), hex(config["size"]), hex(config["size"] // 4096))
PYTHON
)
build -p erhaiPkg/erhai.dsc -a AARCH64 -b DEBUG -t CLANGPDB -n 6 -D FD_BASE="$base" -D FD_SIZE="$size" -D FD_BLOCKS="$blocks" -D ENABLE_SECUREBOOT=0 -D MEMORY_PROTECTION=TRUE -D SHIP_MODE=FALSE -y $WORKSPACE/build-report.txt
