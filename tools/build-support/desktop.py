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
import secrets
import struct
import sys
import tomllib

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
        credentials = work / 'account.txt'
        if not credentials.exists():
            save_private(credentials, 'erhai\n' + secrets.token_urlsafe(24) + '\n')
        user, password = credentials.read_text().splitlines()
        settings = dict(user=user, password=password, auto_login=True, accessibility_keyboard=True, skip_setup=True)

    files = []
    def add(source, target, volume='Data', mode=0o644):
        files.append(dict(source=str(source), path=target, volume=volume, mode=mode))

    audio = runpy.run_path(str(SUPPORT / 'audio.py'))['artifacts'](output)
    for src in sorted((audio / 'Library/Firmware/ErhaiAudio').iterdir()):
        add(src, str(src.relative_to(audio)))
    wifi = output / 'wifi/install'
    entries = runpy.run_path(str(SUPPORT / 'wifi.py'))['install_entries'](wifi)
    for file, mode in entries:
        add(file, str(file.relative_to(wifi)), mode=mode)
    for src, target in firmware_entries():
        add(src, target, 'SystemOS')
    for src in sorted(path for path in bundle.rglob('*') if path.is_file()):
        target = Path('private/var/ngpu/install') / BUNDLE / src.relative_to(bundle)
        add(src, str(target), mode=src.stat().st_mode & 0o777)
    for name in ('adreno-firmware', 'erhai-metal-probe'):
        add(graphics / name, 'Library/PrivilegedHelperTools/' + name, mode=0o755)
    add(SUPPORT / 'desktop-rc.sh', 'private/etc/rc.server', mode=0o755)
    add(PROJECT / 'image/bringup/erhai-state.sh', 'Library/Scripts/erhai-state.sh', mode=0o755)
    if user := settings.get('user'):
        agent = work / 'org.erhai.desktop.plist'
        agent.write_bytes(plistlib.dumps(dict(Label='org.erhai.desktop', RunAtLoad=True,
              LimitLoadToSessionType='Aqua', ProgramArguments=['/usr/bin/open', '/Users/' + user])))
        add(agent, 'Library/LaunchAgents/' + agent.name)

    for item in options.get('file', []):
        files.append(dict(item, source=str((recipe.parent / item['source']).resolve())))
    lines = ['[settings]']
    lines.extend(f'{json.dumps(k)} = {json.dumps(v, ensure_ascii=False)}' for k, v in settings.items())
    for item in files:
        lines.append('\n[[file]]')
        lines.extend(f'{json.dumps(k)} = {json.dumps(v, ensure_ascii=False)}' for k, v in item.items())
    combined = work / 'desktop.toml'
    save_private(combined, '\n'.join(lines) + '\n')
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
    (work / 'graphics.trustcache').write_bytes(combined)


def build(output, inputs, recipe, size):
    directory = output / 'desktop'
    directory.mkdir(exist_ok=True)
    profile = directory / 'desktop.toml'
    if not profile.exists():
        profile = desktop_recipe(output, recipe, directory)
    volumes = runpy.run_path(str(SUPPORT / 'volumes.py'))
    volumes['build'](directory, inputs, profile, size)
    work = directory / 'volumes'
    graphics_modules(output, work)
    return work
