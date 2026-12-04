#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Build, sign and stage native desktop utilities."""
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tarfile
import tomllib

PROJECT = Path(__file__).resolve().parents[2]
BINARIES = ('usr/local/bin/gop-shot', 'usr/local/bin/piano-torch', 'usr/local/bin/erhai-pen',
            'usr/local/bin/erhai-camera', 'Applications/ErhaiCamera.app/Contents/MacOS/ErhaiCamera',
            'usr/local/bin/erhai-bench', 'usr/local/libexec/pianousb-shell',
            'usr/local/libexec/erhai-osk')


def install_entries(directory):
    return [(p, 0o755 if p.relative_to(directory).as_posix() in BINARIES else 0o644)
            for p in sorted(directory.rglob('*')) if p.is_file()]


def _container_compile():
    work = Path('/build/utilities')
    root = work / 'install'
    (root / 'usr/local/bin').mkdir(parents=True, exist_ok=True)
    sdk = os.environ['MACOS_SDK']
    cc = '/usr/lib/llvm-21/bin/clang'
    ld = str(PROJECT / 'tools/build-support/darwin-ld')
    signer = '/build/graphics-tools/rcodesign'
    for name, folder, frameworks in [('gop-shot', 'gop-shot', ('CoreFoundation', 'CoreGraphics', 'ImageIO')),
                                     ('piano-torch', 'torch', ('CoreFoundation', 'IOKit')),
                                     ('erhai-pen', 'stylus', ('CoreFoundation', 'IOKit')),
                                     ('erhai-bench', 'bench', ('CoreFoundation', 'IOKit'))]:
        source = PROJECT / 'userland' / folder
        obj = work / (name + '.o')
        subprocess.run([cc, '-target', 'arm64e-apple-macos14.0', '-isysroot', sdk, '-std=c11',
                        '-D_DARWIN_C_SOURCE', '-O2', '-I', source, '-c', source / (name + '.c'), '-o', obj], check=True)
        binary = root / 'usr/local/bin' / name
        subprocess.run([ld, '-arch', 'arm64e', '-platform_version', 'macos', '14.0', '26.1',
                        '-syslibroot', sdk, '-o', binary, obj,
                        *(v for f in frameworks for v in ('-framework', f)), '-lSystem'], check=True)
        subprocess.run([signer, 'sign', '--config-file', '/dev/null', '--binary-identifier',
                        'com.unixnu.' + name, binary], check=True)
    subprocess.run([sys.executable, PROJECT / 'userland/camera/build.py', work], check=True,
                   env=dict(os.environ, SDK=sdk, CC=cc, LD=ld, SIGNER=signer))
    subprocess.run([sys.executable, PROJECT / 'userland/usb-shell/build.py', work], check=True,
                   env=dict(os.environ, SDK=sdk, CC=cc, LD=ld, SIGNER=signer))
    subprocess.run([sys.executable, PROJECT / 'userland/osk/build.py', work], check=True,
                   env=dict(os.environ, SDK=sdk, CC=cc, LD=ld, SIGNER=signer))


def artifacts(output, inputs, build):
    work = output / 'utilities'
    work.mkdir(exist_ok=True)
    native = output / 'driver-inputs/native'
    if not native.is_dir():
        native.parent.mkdir(exist_ok=True)
        lock = tomllib.loads((PROJECT / 'pins/kernel.lock.toml').read_text())
        pin = next(o for o in lock['origin'] if o['name'] == 'native')
        build['checkout']('native', pin, inputs, native)
    signer = output / 'graphics-tools/rcodesign'
    if not signer.is_file():
        signer.parent.mkdir(exist_ok=True)
        pin = build['PIN']['signer']
        archive = signer.parent / pin['filename']
        build['stage_file'](pin, inputs, archive)
        with tarfile.open(archive) as tar:
            member, = [m for m in tar.getmembers() if m.isfile() and Path(m.name).name == 'rcodesign']
            signer.write_bytes(tar.extractfile(member).read())
        signer.chmod(0o755)
    build['graphics_compile'](output, inputs, 'utilities.py')
    root = work / 'install'
    with tarfile.open(work / 'install.tar', 'w') as tar:
        for path, mode in install_entries(root):
            path.chmod(mode)
            info = tar.gettarinfo(path, arcname=path.relative_to(root).as_posix())
            info.uid = info.gid = 0
            info.uname, info.gname = 'root', 'wheel'
            with path.open('rb') as stream:
                tar.addfile(info, stream)
    return root


def trust(output, base_trustcache):
    tooling = output / 'driver-inputs/native/tooling/k27'
    sys.path[:0] = [str(tooling), str(PROJECT / 'image')]
    os.environ['PIANO_K27_TREE'] = str(output)
    stage = runpy.run_path(str(tooling / 'stage-soft-metal.py'))
    hashes = [stage['cdhash'](output / 'utilities/install' / name) for name in BINARIES]
    if any(not h or len(h) != 20 for h in hashes):
        raise ValueError('Missing utility CDHash')
    return stage['trust_bundle'](hashes, base_trustcache)


if __name__ == '__main__':
    _container_compile()
