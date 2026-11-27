#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Apply the board PDO setter extension to the pinned battery codec."""
from pathlib import Path
import sys

def prepare(destination):
    source = Path(__file__).resolve().parent / 'protocol/BatteryBattmgr.c'
    old = 'property == PbmPropOplusChargeEnable &&'
    text = source.read_text()
    if text.count(old) != 1:
        raise ValueError('Battery vendor-property allowlist changed')
    destination = Path(destination)
    destination.write_text(text.replace(old, '(property == PbmPropOplusChargeEnable || property == 25) &&'))
    return destination

if __name__ == '__main__':
    prepare(sys.argv[1])
