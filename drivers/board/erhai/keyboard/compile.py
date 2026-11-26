#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Compile the pogo serial transport and its physical HID clients."""
from pathlib import Path
import runpy
import tomllib

repo = Path('/project')
local = Path(__file__).resolve().parent
work = Path('/build/keyboard')
work.mkdir(exist_ok=True)
board = tomllib.loads((repo/'boards/erhai/board.toml').read_text())['keyboard']
lines = ['// SPDX-License-Identifier: BSD-2-Clause-Patent', '#pragma once', 'namespace erhaiboard {']
for key,value in board.items():
    lines.append(f'constexpr unsigned {key} = {value:#x}u;')
(work/'KeyboardBoard.h').write_text('\n'.join([*lines,'}','']))
drivers = runpy.run_path(str(repo/'tools/build-support/drivers.py'))
drivers['compile_driver']('ErhaiKeyboard', [local/'ErhaiKeyboard.cpp', local/'KeyboardUart.cpp', local/'QupDma.cpp', local/'ChargerService.cpp'],
                          [local, work, Path('/build/audio/source/package/PianoWifi'), drivers['INCLUDE']], descriptor=local/'ErhaiKeyboard.json')
