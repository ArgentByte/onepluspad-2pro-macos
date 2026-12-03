#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Package and AVB-seal a direct macOS ESP loader, with no Linux selector, to fill boot_a."""
import argparse
from pathlib import Path
import runpy
import tempfile

REPO = Path(__file__).resolve().parents[1]


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--inputs', type=Path, required=True)
    p.add_argument('--macos-image', type=Path, required=True, help='Production ESP-loader v2 image')
    p.add_argument('--output', type=Path, required=True, help='New directory for sealed boot.img')
    args = p.parse_args()
    build = runpy.run_path(str(REPO / 'tools/build'))
    composer = runpy.run_path(str(REPO / 'boot/select/compose-coexist'))
    need = composer['need']
    output = args.output.resolve()
    output.mkdir(parents=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as scratch:
        # The OS version and load addresses of the released Linux boot header.
        linux = build['linux_release'](args.inputs.resolve(), Path(scratch))
    # Keep the source ESP loader's ABL splash handoff DTB.
    source = composer['read_v2'](args.macos_image.read_bytes())
    need(source and not source['ramdisk'] and source['dtb'], 'Expected an ESP-loader v2 image with a DTB')
    kernel = runpy.run_path(str(REPO / 'tools/boot-build-coexist.py'))['macos_shim'](args.macos_image)
    payload = composer['write_v2'](kernel, b'', source['dtb'], b'', linux['version'], linux['addresses'])
    composer['seal'](payload, build['boot_board']()['boot_bytes'], 0, 0, REPO / 'tools/build-support/avbtool.py',
                     output / 'boot.img')
    print(output / 'boot.img')


if __name__ == '__main__':
    main()
