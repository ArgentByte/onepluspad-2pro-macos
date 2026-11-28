#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Package and AVB-seal a direct macOS ESP loader, with no Linux selector."""
import argparse
from pathlib import Path
import runpy
import struct
import subprocess
import sys
import tempfile

REPO = Path(__file__).resolve().parents[1]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--inputs', type=Path, required=True)
    p.add_argument('--macos-image', type=Path, required=True, help='Production ESP-loader v2 image')
    p.add_argument('--output', type=Path, required=True, help='New directory for sealed boot.img')
    args = p.parse_args()
    build = runpy.run_path(str(REPO / 'tools/build'))
    coexist = runpy.run_path(str(REPO / 'tools/boot-build-coexist.py'))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=args.output.parent) as scratch:
        work = Path(scratch)
        pin = build['PIN']['linux_boot']
        build['stage_file'](pin, args.inputs, work / pin['filename'])
        _, _, _, _, version, addresses, capacity = coexist['linux_inputs'](work / pin['filename'], work)
        source = args.macos_image.read_bytes()
        kernel = coexist['macos_shim'](args.macos_image)
        # Keep the source ESP loader's ABL splash handoff DTB, not the Linux DTB.
        dt_size = struct.unpack_from('<I', source, 1648)[0]
        start = 4096 + coexist['align'](len(kernel))
        dtb = source[start:start + dt_size]
        coexist['need'](len(dtb) == dt_size and dt_size > 0, 'Missing ESP loader DTB')
        image = work / 'direct.img'
        coexist['write_v2'](image, kernel, b'', dtb, b'', version, addresses, capacity)
        subprocess.run([sys.executable, REPO / 'tools/boot-seal-coexist.py', '--direct-macos',
                        '--image', image, '--inputs', args.inputs, '--output', args.output], check=True)


if __name__ == '__main__':
    main()
