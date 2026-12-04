#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Stage the Qualcomm audio processor and the board playback transport."""
import hashlib
import json
import runpy
import shutil
import subprocess
import sys
import tempfile
import tomllib
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[2]
AUDIO = PROJECT / 'drivers/soc/audio'
ADSP = PROJECT / 'drivers/soc/adsp'
CAPTURE = PROJECT / 'drivers/soc/audio-input'
LOCK = PROJECT / 'pins/audio.lock.toml'
PATCHES = [ADSP/'erhai-adsp.patch', AUDIO/'erhai-audioreach.patch']
KERNEL_BUILD_KEYS = ('builder', 'container', 'cltools', 'kdk', 'sdk', 'mac_sdk',
                     'display_reference', 'desktop_collection', 'mac17j_segments')


def compiler_inputs():
    # Every native kext compiles against the XNU kernel ABI/recipes, the pinned native glue,
    # the macOS/iOS SDK headers, the display reference ABI, and shared driver headers.
    pin = tomllib.loads((PROJECT / 'pins/kernel-build.lock.toml').read_text())
    meta = {k: pin[k] for k in KERNEL_BUILD_KEYS}
    digest = hashlib.sha256(json.dumps(meta, sort_keys=True).encode())
    root = PROJECT / 'kernel/patches/xnu-12377.121.6'
    paths = [
        PROJECT / 'pins/kernel.lock.toml',
        PROJECT / 'tools/build-support/kernel.py',
        PROJECT / 'tools/build-support/kdk-headers.py',
        PROJECT / 'tools/build-support/openstep_parser-2.0.3-py3-none-any.whl',
        PROJECT / 'tools/xnu-tree',
        PROJECT / 'tools/build-support/drivers.py',
        *sorted((PROJECT / 'drivers/common/smmu').glob('*.h')),
        PROJECT / 'drivers/common/network/include',
        root / 'series',
        *sorted(root.rglob('*.patch')),
    ]
    pc = runpy.run_path(str(PROJECT / 'tools/build-support/product_cache.py'))
    pc['hash_paths'](digest, PROJECT, paths)
    return digest.digest()


def version():
    board = tomllib.loads((PROJECT/'boards/erhai/board.toml').read_text())
    digest = hashlib.sha256(repr((board['audio'], board['adsp'])).encode())
    digest.update(compiler_inputs())
    files = [LOCK, Path(__file__), PROJECT/'firmware/vendor/erhai/audio/aw88261_acf.bin']
    for folder in (AUDIO, ADSP, CAPTURE, PROJECT/'drivers/soc/audio-output'):
        files.extend(sorted(p for p in folder.rglob('*') if p.is_file() and p.suffix in ('.cpp', '.c', '.h', '.py', '.json', '.patch', '.toml')))
    for path in files:
        digest.update(path.read_bytes())
    return digest.hexdigest()


def stage(output, inputs, checkout):
    pin = tomllib.loads(LOCK.read_text())['source']
    wifi_pin = tomllib.loads((PROJECT/'pins/wifi.lock.toml').read_text())['source']
    shared = pin == wifi_pin
    tree = output / ('wifi-upstream' if shared else 'audio-upstream')
    checkout('wifi' if shared else 'audio', pin, inputs, tree)
    work = output / 'audio'
    work.mkdir(exist_ok=True)
    dest = work/'source'
    with tempfile.TemporaryDirectory(dir=work) as temp:
        root = Path(temp)/'source'
        root.mkdir()
        paths = ['package/PianoPower','package/PianoAudio','package/include',
                 'package/PianoWifi/WifiSmmuWindow.h','package/PianoWifi/WifiHw.h']
        with subprocess.Popen(['git','-C',tree,'archive',pin['commit'],*paths],stdout=subprocess.PIPE) as git:
            subprocess.run(['tar','-xf','-','-C',root],stdin=git.stdout,check=True)
            if git.wait():
                raise RuntimeError('Cannot export pinned audio driver sources')
        for patch in PATCHES:
            subprocess.run(['patch','--batch','--fuzz=0','-p1','-i',patch],cwd=root,check=True)
        if dest.exists():
            shutil.rmtree(dest)
        root.rename(dest)
