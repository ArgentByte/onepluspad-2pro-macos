#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Stage the native GPU and account files, then build the configured desktop volumes."""
import hashlib
import json
import os
from pathlib import Path
import plistlib
import re
import runpy
import struct
import sys
import tomllib

DEFAULT_USER = 'erhai'
DEFAULT_PASSWORD = 'yzddmr6'

PROJECT = Path(__file__).resolve().parents[2]
SUPPORT = PROJECT / 'tools/build-support'
BUNDLE = 'NativeAdrenoMetal.bundle'


def save_private(path, text):
    with open(path, 'x', opener=lambda name, flags: os.open(name, flags, 0o600)) as stream:
        stream.write(text)


def firmware_entries():
    specs = PROJECT / 'drivers/soc/gpu/erhai/StockFirmware.h'
    records = re.findall(r'\{"([^"]+)",\s*(\d+),\s*\{([^}]*)\}\}', specs.read_text())
    if not records:
        raise ValueError(f'No GPU firmware entries in {specs}')
    for name, length, values in records:
        src = PROJECT / 'firmware/vendor/erhai/Adreno830' / name
        digest = bytes(int(v, 0) for v in values.split(','))
        if src.stat().st_size != int(length) or hashlib.sha256(src.read_bytes()).digest() != digest:
            raise ValueError(f'GPU firmware differs from the board pin: {src}')
        yield src, 'System/Library/Firmware/Adreno830/' + name


def desktop_recipe(output, recipe, work):
    graphics = output / 'graphics'
    bundle = graphics / BUNDLE
    options = tomllib.loads(recipe.read_text()) if recipe else {}
    settings = options.get('settings', {})
    if not recipe:
        # The published default account: users log in automatically and change the password later.
        settings = dict(user=DEFAULT_USER, password=DEFAULT_PASSWORD, auto_login=True, accessibility_keyboard=True, skip_setup=True)

    files = []
    def add(source, target, volume='Data', mode=0o644):
        files.append(dict(source=str(source), path=target, volume=volume, mode=mode))

    identity = runpy.run_path(str(PROJECT / 'tools/project_identity.py'))
    identity_root = work / 'identity'
    for file in sorted(identity['stage'](identity_root).rglob('*')):
        if file.is_file():
            add(file, str(file.relative_to(identity_root)))

    wifi = output / 'wifi/install'
    entries = runpy.run_path(str(SUPPORT / 'wifi.py'))['install_entries'](wifi)
    for file, mode in entries:
        add(file, str(file.relative_to(wifi)), mode=mode)
    bt = output / 'bluetooth/install'
    bt_entries = runpy.run_path(str(SUPPORT / 'bluetooth.py'))['install_entries'](bt)
    for file, mode in bt_entries:
        add(file, str(file.relative_to(bt)), mode=mode)
    rot = output / 'rotate/install'
    rot_entries = runpy.run_path(str(SUPPORT / 'rotate.py'))['install_entries'](rot)
    for file, mode in rot_entries:
        add(file, str(file.relative_to(rot)), mode=mode)
    utilities = output / 'utilities/install'
    for file, mode in runpy.run_path(str(SUPPORT / 'utilities.py'))['install_entries'](utilities):
        add(file, str(file.relative_to(utilities)), mode=mode)
    for src, target in firmware_entries():
        add(src, target, 'SystemOS')
    for src in sorted(path for path in bundle.rglob('*') if path.is_file()):
        target = Path('Library/GPUBundles') / BUNDLE / src.relative_to(bundle)
        add(src, str(target), mode=src.stat().st_mode & 0o777)
    for name in ('adreno-firmware', 'erhai-metal-probe'):
        add(graphics / name, 'Library/PrivilegedHelperTools/' + name, mode=0o755)
    add(PROJECT / 'userland/firmware-loader/org.unixnu.adreno-firmware.plist',
        'Library/LaunchDaemons/org.unixnu.adreno-firmware.plist')
    add(PROJECT / 'image/desktop-rc.sh', 'private/etc/rc.server', mode=0o755)
    add(PROJECT / 'image/bringup/erhai-state.sh', 'Library/Scripts/erhai-state.sh', mode=0o755)

    for item in options.get('file', []):
        files.append(dict(item, source=str((recipe.parent / item['source']).resolve())))
    lines = ['[settings]']
    lines.extend(f'{json.dumps(k)} = {json.dumps(v, ensure_ascii=False)}' for k, v in settings.items())
    for item in files:
        lines.append('\n[[file]]')
        lines.extend(f'{json.dumps(k)} = {json.dumps(v, ensure_ascii=False)}' for k, v in item.items())
    combined = work / 'desktop.toml'
    tmp = work / 'desktop.toml.tmp'
    tmp.unlink(missing_ok=True)
    save_private(tmp, '\n'.join(lines) + '\n')
    tmp.replace(combined)
    return combined


def modules(data):
    count, = struct.unpack_from('<I', data)
    starts = struct.unpack_from(f'<{count}I', data, 4)
    return [data[first:last] for first, last in zip(starts, (*starts[1:], len(data)))]


def graphics_modules(output, work):
    source = output / 'metal/native/tooling/k27/stage-soft-metal.py'
    sys.dont_write_bytecode = True
    sys.path[:0] = [str(source.parent), str(PROJECT / 'image')]
    os.environ['PIANO_K27_TREE'] = str(output / 'metal/builder')
    stage = runpy.run_path(str(source))
    graphics = output / 'graphics'
    gpu = graphics / BUNDLE / 'Contents/MacOS'
    apple = (work / 'apple.trustcache').read_bytes()
    result = apple
    for directory, names in [(graphics, ['adreno-firmware', 'erhai-metal-probe']),
                             (gpu, ['NativeAdrenoMetal', 'libvulkan_freedreno.dylib'])]:
        hashes = [stage['cdhash'](directory / name) for name in names]
        if not all(hashes) or len(set(hashes)) != len(names):
            raise ValueError(f'Invalid signed binaries: {names}')
        result = stage['trust_bundle'](hashes, result)
    layers = modules(result)
    if len(layers) != 5 or layers[2:] != modules(apple):
        raise ValueError('Unexpected desktop trust cache layout')
    wifi = runpy.run_path(str(SUPPORT / 'wifi.py'))
    combined = wifi['trust'](output, result)
    if modules(combined)[1:] != layers:
        raise ValueError('Wi-Fi trust cache changed an existing desktop module')
    bt = runpy.run_path(str(SUPPORT / 'bluetooth.py'))
    combined_bt = bt['trust'](output, combined)
    if modules(combined_bt)[1:] != modules(combined):
        raise ValueError('Bluetooth trust cache changed an existing desktop module')
    rot = runpy.run_path(str(SUPPORT / 'rotate.py'))
    combined_rot = rot['trust'](output, combined_bt)
    if modules(combined_rot)[1:] != modules(combined_bt):
        raise ValueError('Rotation trust cache changed an existing desktop module')
    utilities = runpy.run_path(str(SUPPORT / 'utilities.py'))
    (work / 'graphics.trustcache').write_bytes(utilities['trust'](output, combined_rot))


def _recipe_volume_digests(profile_path):
    cfg = tomllib.loads(profile_path.read_text())
    hashes = {}
    for vol in ('Data', 'SystemOS'):
        h = hashlib.sha256()
        if vol == 'Data':
            h.update(json.dumps(cfg.get('settings', {}), sort_keys=True).encode() + b'\0')
            h.update((PROJECT / 'image/seed_settings.py').read_bytes())
        for item in sorted((f for f in cfg.get('file', []) if f['volume'] == vol), key=lambda x: x['path']):
            h.update(item['path'].encode() + b'\0' + str(item.get('mode', 0o644)).encode() + b'\0')
            h.update(hashlib.file_digest(Path(item['source']).open('rb'), 'sha256').digest())
        hashes[vol] = h.hexdigest()
    return hashes


def build(output, inputs, recipe, size):
    directory = output / 'desktop'
    directory.mkdir(exist_ok=True)
    profile = desktop_recipe(output, recipe, directory)
    digests = _recipe_volume_digests(profile)
    work = directory / 'volumes'
    data_stamp = directory / 'data-recipe.sha256'
    sys_stamp = directory / 'systemos-recipe.sha256'
    if work.is_dir():
        if not data_stamp.is_file() or data_stamp.read_text() != digests['Data']:
            for stale in ('data.img', 'scratch-data.img'):
                (work / stale).unlink(missing_ok=True)
        if not sys_stamp.is_file() or sys_stamp.read_text() != digests['SystemOS']:
            for stale in ('systemos.img', 'root.img', 'root.json'):
                (work / stale).unlink(missing_ok=True)
    volumes = runpy.run_path(str(SUPPORT / 'volumes.py'))
    volumes['build'](directory, inputs, profile, size)
    data_stamp.write_text(digests['Data'])
    sys_stamp.write_text(digests['SystemOS'])
    graphics_modules(output, work)
    return work
