#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
from pathlib import Path
import sys
import tomllib

panel = tomllib.loads(Path(sys.argv[1]).read_text())['display']['panel']
width, height = (int(v) for v in panel['active'])
width_mm, height_mm = (int(v) for v in panel['size_mm'])
lines = [
    '// SPDX-License-Identifier: BSD-2-Clause-Patent',
    '#pragma once',
    '#include <stdint.h>',
    'namespace erhaitouchboard {',
    f'constexpr int32_t panel_width = {width};',
    f'constexpr int32_t panel_height = {height};',
    f'constexpr int32_t panel_width_tenths_mm = {width_mm * 10};',
    f'constexpr int32_t panel_height_tenths_mm = {height_mm * 10};',
    '}',
    '',
]
Path(sys.argv[2]).write_text('\n'.join(lines))
