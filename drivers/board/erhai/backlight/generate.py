#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Join the panel's factory luminance calibration to its KTZ8868 register codes."""
import hashlib
from pathlib import Path
import re
import sys
import tomllib
import xml.etree.ElementTree as ET
from decimal import Decimal

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]


def generate(board_path, destination):
    pins = tomllib.loads((ROOT / 'pins/backlight.lock.toml').read_text())
    board = tomllib.loads(board_path.read_text())['display']['backlight']

    def stock(section):
        pin = pins[section]
        data = (HERE / 'vendor' / Path(pin['member']).name).read_bytes()
        if hashlib.sha256(data).hexdigest() != pin['sha256']:
            raise ValueError(f'Mismatched panel input: {pin["member"]}')
        return data

    table = ET.fromstring(stock('panel')).find('brightness_table')
    body = re.search(rb'backlight_map\s*\[[^\]]*\]\s*=\s*\{([^}]*)\}', stock('register_map'), re.S)
    codes = [int(x) for x in re.findall(rb'\d+', body[1])]
    rows = []
    high = 0
    for i, line in enumerate(table.findall('level')):
        level, dbv, nits, _ = (Decimal(v.strip()) for v in line.text.split(','))
        if level != i or dbv != i:
            raise ValueError('Unexpected panel calibration index')
        # Small reversals in the factory samples should not dim a rising slider.
        high = max(high, int(round(nits * 65536)))
        rows.append(f'{{{high}u, {codes[i]}}}')
    if len(rows) != 2048 or len(codes) != len(rows) or codes != sorted(codes) or codes[-1] != 2047:
        raise ValueError('Unexpected KTZ8868 calibration dimensions')
    pins = ', '.join('{%d, %d}' % tuple(pair) for pair in board['i2c_pins'])
    sinks = sum(1 << bit for bit in board['led_sources'])
    lines = ['// Generated from the Erhai board and stock display calibration.',
             '#include <stdint.h>', f'constexpr uint64_t kTlmm = {board["tlmm"]:#x}ULL;',
             f'constexpr unsigned kPins[2][2] = {{{pins}}};',
             f'constexpr uint8_t kAddress = {board["address"]:#x}, kSinks = {sinks:#x};',
             f'constexpr unsigned kMinLevel = {int(table.attrib["min"])}, kLastLevel = {len(rows)-1};',
             f'constexpr unsigned kBootLevel = {board["default_level"]};',
             'struct CalPoint { uint32_t nits; uint16_t code; };',
             'constexpr CalPoint kPanel[] = {']
    lines.extend('    ' + ', '.join(rows[i:i + 6]) + ',' for i in range(0, len(rows), 6))
    destination.write_text('\n'.join([*lines, '};', '']))


if __name__ == '__main__':
    generate(Path(sys.argv[1]), Path(sys.argv[2]))
