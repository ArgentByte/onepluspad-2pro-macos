#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Extract the manifest-listed Erhai WCN7860 firmware files from the pinned full OTA."""
import argparse
import hashlib
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import tempfile
import tomllib

ROOT = Path(__file__).resolve().parents[1]
PIN = tomllib.loads((ROOT / 'pins/wifi.lock.toml').read_text())
BOARD = tomllib.loads((ROOT / 'boards/erhai/board.toml').read_text())['wifi']['firmware']
BASE = runpy.run_path(str(ROOT / 'tools/build'))
STOCK = runpy.run_path(str(ROOT / 'tools/stock-inputs.py'))


def program(name, package, inputs, work):
    installed = shutil.which(name)
    if installed:
        return installed
    binary = work / 'tools/usr/bin' / name
    if binary.is_file():
        return binary
    pin = PIN[package]
    deb = work / pin['filename']
    BASE['stage_file'](pin, inputs, deb)
    subprocess.run(['dpkg-deb', '-x', deb, work / 'tools'], check=True)
    return binary


def read_images(inputs, images, work, wanted):
    blobs = {}
    modem = wanted.intersection(PIN['modem']['files'])
    if modem:
        mcopy = program('mcopy', 'mtools', inputs, work)
        for name in sorted(modem):
            member = f'::/{PIN["modem"]["directory"]}/{name}'
            subprocess.run([mcopy, '-i', images / 'modem.img', member, work / name], check=True)
            blobs[name] = (work / name).read_bytes()
    odm = wanted.intersection(PIN['odm']['files'])
    if odm:
        fsck = program('fsck.erofs', 'erofs', inputs, work)
        subprocess.run([fsck, '--no-preserve', f'--extract={work / "odm"}', images / 'odm.img'], check=True)
        for name in odm:
            blobs[name] = (work / 'odm' / PIN['odm']['directory'] / name).read_bytes()
    return blobs


def extract(inputs, ota=None):
    dest = inputs / 'firmware/WCN7860'
    missing = {f['name']: f['sha256'] for f in BOARD if not (dest / f['name']).is_file()
               or BASE['digest'](dest / f['name']) != f['sha256']}
    if not missing:
        return dest
    stock = STOCK['PINS']['stock']
    ota = ota or inputs / (stock['release'] + '.zip')
    if not ota.is_file():
        raise ValueError(f'Supply the matching {stock["release"]} OTA at {ota}, or all verified files from the board manifest in {dest}')
    if not dest.resolve().is_relative_to(inputs.resolve()):
        raise ValueError(f'Choose a writable input directory for {dest}')
    dest.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=dest.parent) as scratch:
        work = Path(scratch)
        blobs = STOCK['collect_ota'](ota, set(missing), work, inputs)
        if set(blobs) != set(missing) or any(hashlib.sha256(data).hexdigest() != missing[name]
                                              for name, data in blobs.items()):
            raise ValueError('Wi-Fi firmware differs from the board manifest')
        for name, data in blobs.items():
            tmp = work / ('checked-' + name)
            tmp.write_bytes(data)
            os.replace(tmp, dest / name)
    return dest


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--inputs', type=Path, required=True)
    cli.add_argument('--ota', type=Path)
    args = cli.parse_args()
    if args.inputs.resolve().is_relative_to(ROOT):
        cli.error('Choose an input directory outside the project')
    print(extract(args.inputs.resolve(), args.ota))
