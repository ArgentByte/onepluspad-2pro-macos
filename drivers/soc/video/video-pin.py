#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Generate the VPU reservation and firmware pin from the board description."""
from pathlib import Path
import json
import sys
import tomllib

board = tomllib.loads(Path(sys.argv[1]).read_text())["video"]
digest = bytes.fromhex(board["firmware_sha256"])
if len(digest) != 32:
    raise ValueError("Expected a SHA-256 digest")
octets = ", ".join(f"0x{byte:02x}" for byte in digest)
Path(sys.argv[2]).write_text(f"""// SPDX-License-Identifier: BSD-2-Clause-Patent
#pragma once
#include <stdint.h>
#define ERHAI_VIDEO_DIGEST {octets}
#define ERHAI_VIDEO_PIN_PATH {json.dumps(board["firmware_path"])}
namespace pianovideo {{
constexpr const char *kFirmwarePinPath = ERHAI_VIDEO_PIN_PATH;
constexpr const char *kFirmwareName = {json.dumps(board["firmware_name"])};
constexpr uint32_t kFirmwareBytes = {board["firmware_size"]};
constexpr uint8_t kFirmwareSha256[32] = {{ERHAI_VIDEO_DIGEST}};
constexpr uint64_t kCarveout = {board["carveout_base"]:#x};
constexpr uint64_t kCarveoutBytes = {board["carveout_size"]:#x};
}}
""")
