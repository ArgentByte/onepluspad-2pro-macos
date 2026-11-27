#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Generate the board-specific USB host survey data."""
import argparse
import json
from pathlib import Path
import tomllib


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("board", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    usb = tomllib.loads(args.board.read_text())["usb"]
    mux = usb["host"]
    rows = [f"    {{0x{register:02x}, 0x{value:02x}}}," for register, value in usb["repeater"]["tuning"]]
    args.output.write_text("\n".join([
        "// SPDX-License-Identifier: BSD-2-Clause-Patent",
        "#pragma once",
        "#include <stdint.h>",
        "namespace erhaiusb {",
        f"constexpr char muxName[] = {json.dumps(mux['sbu_mux'])};",
        f"constexpr unsigned muxBus = {mux['sbu_i2c_bus']};",
        f"constexpr unsigned muxAddress = {mux['sbu_i2c_address']:#x};",
        "constexpr struct { uint8_t reg, value; } repeater[] = {",
        *rows, "};", "}", "",
    ]))


if __name__ == "__main__":
    main()
