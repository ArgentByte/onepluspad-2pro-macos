#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Collect the stock inputs for this board from Ubuntu over SSH or a local full OTA."""
import argparse
import base64
import hashlib
import inspect
import json
import lzma
import os
from pathlib import Path
import re
import runpy
import shutil
import struct
import subprocess
import sys
import tempfile
import tomllib
import zipfile

PROJECT = Path(__file__).resolve().parents[1]
PINS = tomllib.loads((PROJECT / 'pins/firmware.lock.toml').read_text())


def firmware_hashes():
    source = PROJECT / 'drivers/soc/gpu/erhai/StockFirmware.h'
    records = re.findall(r'\{"([^"]+)",\s*\d+,\s*\{([^}]*)\}\}', source.read_text())
    if not records:
        raise ValueError(f'No firmware records in {source}')
    return {name: bytes(int(x, 0) for x in values.split(',')).hex() for name, values in records}


def read_device(wanted, need_uefi):
    # Executed on the tablet using only its Python standard library and system tools.
    import base64
    import hashlib
    import json
    from pathlib import Path
    import re
    import shutil
    import subprocess

    result = {}
    if need_uefi:
        sources = ('/proc/cmdline', '/proc/bootconfig', '/proc/device-tree/chosen/bootargs')
        suffixes = set()
        for path in map(Path, sources):
            if path.is_file():
                args = path.read_bytes().replace(b'\0', b' ')
                suffixes.update(re.findall(rb'(?:^|\s)androidboot\.slot_suffix\s*=\s*"?(_[ab])"?(?=\s|$)', args))
        if not suffixes:
            # This ABL can omit slot_suffix when booting Linux. Qualcomm GPT uses
            # bit 50 for the active slot and bit 55 for an unbootable slot.
            for suffix in (b'_a', b'_b'):
                label = '/dev/disk/by-partlabel/boot' + suffix.decode()
                query = subprocess.run(['lsblk', '-dnro', 'PARTFLAGS', label], text=True, stdout=subprocess.PIPE)
                flags = query.stdout.strip()
                if not flags:
                    flags = subprocess.check_output(['sudo', '-n', 'blkid', '-p', '-s', 'PART_ENTRY_FLAGS',
                                                     '-o', 'value', label], text=True).strip()
                value = int(flags, 0)
                if value & (1 << 50) and not value & (1 << 55):
                    suffixes.add(suffix)
        if len(suffixes) != 1:
            raise ValueError('Could not identify a unique active boot slot')
        partition = Path('/dev/disk/by-partlabel/uefi' + suffixes.pop().decode())
        if not partition.is_block_device():
            raise ValueError(f'Missing active UEFI block device: {partition}')
        try:
            data = partition.read_bytes()
        except PermissionError:
            data = subprocess.check_output(['sudo', '-n', 'cat', '--', str(partition)])
        result['uefi'] = base64.b64encode(data).decode()
    for name, digest in wanted.items():
        relative = [Path('sm8750/erhai') / name, Path(name), Path('sm8750') / name]
        for candidate in relative:
            plain = Path('/usr/lib/firmware/qcom') / candidate
            for path in (plain, Path(str(plain) + '.zst')):
                if not path.is_file():
                    continue
                if path.suffix == '.zst':
                    if not shutil.which('zstd'):
                        continue
                    decoded = subprocess.run(['zstd', '-dqc', '--', str(path)], stdout=subprocess.PIPE)
                    if decoded.returncode:
                        continue
                    data = decoded.stdout
                else:
                    data = path.read_bytes()
                if hashlib.sha256(data).hexdigest() == digest:
                    result[name] = base64.b64encode(data).decode()
                    break
            if name in result:
                break
    print(json.dumps(result))


def secpart(uefi):
    decoder = runpy.run_path(str(PROJECT / 'tools/fw-extract-stock-uefi.py'))
    board = PINS['erhai']
    fd = decoder['fd_from_elf'](uefi, board['base'], board['size'])
    context = {'files': []}
    decoder['parse_volume'](fd, 'fd', context)
    matches = [body for entry in context['files'] if decoder['ui_name'](entry) == 'SecParti.cfg'
               for kind, body in entry['sections'] if kind in ('RAW_FILE', 0x19)]
    if len(matches) != 1:
        raise ValueError('Expected one SecParti.cfg in the stock firmware volume')
    return matches[0]


def ota_extractor(inputs, temp):
    pin = tomllib.loads((PROJECT / 'pins/image-tools.lock.toml').read_text())['ota_extractor']
    installed = shutil.which('payload_dumper')
    if installed:
        with open(installed, 'rb') as stream:
            if hashlib.file_digest(stream, 'sha256').hexdigest() == pin['binary_sha256']:
                return installed
    archive = temp / pin['filename']
    stage = runpy.run_path(str(PROJECT / 'tools/build'))['stage_file']
    stage(pin, inputs, archive)
    with zipfile.ZipFile(archive) as zipped:
        member, = [n for n in zipped.namelist() if Path(n).name == 'payload_dumper']
        data = zipped.read(member)
    if hashlib.sha256(data).hexdigest() != pin['binary_sha256']:
        raise ValueError('Unexpected payload_dumper binary digest')
    binary = temp / 'payload_dumper'
    binary.write_bytes(data)
    binary.chmod(0o700)
    return binary


def collect_ota(ota, missing, temp, inputs):
    if not ota.is_file():
        raise ValueError(f'Missing local full OTA: {ota}')
    with ota.open('rb') as stream:
        if hashlib.file_digest(stream, 'sha256').hexdigest() != PINS['stock']['sha256']:
            raise ValueError(f'Expected the pinned {PINS["stock"]["release"]} full OTA')
    partitions = []
    if 'SecParti.cfg' in missing:
        partitions.append('uefi')
    wifi = runpy.run_path(str(PROJECT / 'tools/wifi-stock.py'))
    wireless = {f['name'] for f in wifi['BOARD']} & missing
    gpu = missing - {'SecParti.cfg'} - wireless
    for part in ('modem', 'odm'):
        if wireless.intersection(wifi['PIN'][part]['files']):
            partitions.append(part)
    if gpu:
        partitions.append('vendor')
    images = temp / 'partitions'
    subprocess.run([ota_extractor(inputs, temp), '--images', ','.join(partitions), '--threads', '4',
                    '--out', images, ota.resolve()], check=True)
    data = {}
    if 'uefi' in partitions:
        data['SecParti.cfg'] = secpart((images / 'uefi.img').read_bytes())
    if gpu:
        vendor = temp / 'vendor'
        fsck = wifi['program']('fsck.erofs', 'erofs', inputs, temp)
        subprocess.run([fsck, '--no-preserve', f'--extract={vendor}', images / 'vendor.img'], check=True)
        for name in gpu:
            data[name] = (vendor / 'firmware' / name).read_bytes()
    if wireless:
        data.update(wifi['read_images'](inputs, images, temp, wireless))
    return data


def collect(inputs, host, ota):
    if inputs.resolve().is_relative_to(PROJECT):
        raise ValueError('Choose an inputs directory outside the source repository')
    pins = firmware_hashes()
    hashes = {**pins, 'SecParti.cfg': PINS['erhai']['secpart_sha256']}
    paths = {name: inputs / 'firmware' / name for name in pins}
    paths['SecParti.cfg'] = inputs / 'SecParti.cfg'
    if ota:
        board = tomllib.loads((PROJECT / 'boards/erhai/board.toml').read_text())
        for f in board['wifi']['firmware']:
            hashes[f['name']] = f['sha256']
            paths[f['name']] = inputs / 'firmware/WCN7860' / f['name']
    missing = {n for n, p in paths.items() if not p.is_file() or hashlib.sha256(p.read_bytes()).hexdigest() != hashes[n]}
    inputs.mkdir(parents=True, exist_ok=True)

    def install(blobs):
        for name, data in blobs.items():
            if name not in missing or hashlib.sha256(data).hexdigest() != hashes[name]:
                raise ValueError(f'Unexpected stock input or digest: {name}')
            dest = paths[name]
            if not dest.parent.resolve().is_relative_to(inputs.resolve()):
                raise ValueError(f'Use a writable directory inside --inputs for {dest.parent}')
            dest.parent.mkdir(parents=True, exist_ok=True)
            with tempfile.NamedTemporaryFile(dir=dest.parent, delete=False) as out:
                out.write(data)
            os.replace(out.name, dest)
            missing.remove(name)
            print(f'{name} verified')

    uefi = inputs / 'uefi.img'
    if 'SecParti.cfg' in missing and uefi.is_file():
        try:
            cfg = secpart(uefi.read_bytes())
        except (ValueError, lzma.LZMAError, struct.error):
            cfg = None
        if cfg and hashlib.sha256(cfg).hexdigest() == hashes['SecParti.cfg']:
            install({'SecParti.cfg': cfg})
    if host and missing:
        selected = {n: pins[n] for n in missing if n in pins}
        code = inspect.getsource(read_device) + f'\nread_device({selected!r}, {"SecParti.cfg" in missing!r})\n'
        try:
            raw = subprocess.check_output(['ssh', '-T', '--', host, 'python3 -B -'], input=code.encode())
            blobs = {n: base64.b64decode(b, validate=True) for n, b in json.loads(raw).items()}
            if 'uefi' in blobs:
                blobs['SecParti.cfg'] = secpart(blobs.pop('uefi'))
            install(blobs)
        except (OSError, ValueError, lzma.LZMAError, struct.error, subprocess.CalledProcessError) as error:
            if not ota:
                raise
            print(f'Tablet input unavailable ({error}); using the local OTA for the remaining files.', file=sys.stderr)
    if ota and missing:
        with tempfile.TemporaryDirectory(dir=inputs) as temp:
            install(collect_ota(ota, missing, Path(temp), inputs))
    if missing:
        raise ValueError('Matching inputs still required: ' + ', '.join(sorted(missing)) +
                         '. Supply the local C.34 full archive with --ota.')
    print(f'Stock inputs ready under {inputs}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--inputs', type=Path, required=True)
    parser.add_argument('--ssh', metavar='USER@TABLET', help='read the active UEFI and installed firmware from Ubuntu')
    parser.add_argument('--ota', type=Path, help='local C.34 full OTA zip, also usable to supplement --ssh')
    args = parser.parse_args()
    if not (args.ssh or args.ota):
        parser.error('supply --ssh or --ota')
    try:
        collect(args.inputs, args.ssh, args.ota)
    except (OSError, ValueError, lzma.LZMAError, struct.error, subprocess.CalledProcessError) as error:
        parser.exit(1, f'stock-inputs: {error}\n')
