#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Compile the native desktop Metal frontend, plugin objects and Rust bridge from source."""
import json
import os
from pathlib import Path
import subprocess

PROJECT = Path('/project')
GFX = Path('/build/metal')
BUILDER = GFX / 'builder'
METAL = BUILDER / 'sources/UniXNU/drivers/NativeMetal'
NATIVE = GFX / 'native'
SDK = BUILDER / 'toolchains/sdks/MacOSX26.1.sdk'


def run(*args, **kwargs):
    subprocess.run([str(a) for a in args], check=True, **kwargs)


def main():
    for base, name in ((METAL, 'metal-native-display'), (METAL, 'metal-cache-argument'),
                       (METAL, 'metal-optional-shader-cache'), (METAL, 'metal-encode-thread-handshake'),
                       (METAL, 'metal-compiler-arguments'), (METAL, 'metal-function-reflection'),
                       (METAL, 'metal-browser-gpu-family'), (BUILDER, 'metal-device-startup')):
        run('patch', '--batch', '--fuzz=0', '-p1', '-d', base, '-i', PROJECT / f'userland/metal/patches/{name}.patch')
    for name, src in [('plugin', BUILDER / 'overlay/metal/NativeAdrenoMetalPlugin.mm'),
                      ('frontend', METAL / 'NativeBridgeMetalFrontend.mm'),
                      ('reporter', NATIVE / 'tooling/metal/turnip-a830/abort_reporter.mm')]:
        run('/usr/lib/llvm-21/bin/clang++', '-target', 'arm64e-apple-macos14.0', '-isysroot', SDK,
            '-fobjc-arc', '-O2', '-std=c++17', '-Wno-deprecated-declarations', '-c', '-x', 'objective-c++',
            '-I', METAL, src, '-o', GFX / (name + '.o'))

    lock = json.loads((BUILDER / 'configs/env.lock.json').read_text())
    rust = lock['host']['rust']['toolchain']
    os.environ.update(CARGO_HOME=str(GFX / 'cargo'), RUSTUP_HOME=str(GFX / 'rustup'),
                      MACOS_RUST_TOOLCHAIN=rust, CARGO_BUILD_JOBS=os.environ.get('JOBS', '8'))
    os.environ['PATH'] = str(GFX / 'cargo/bin') + ':' + os.environ['PATH']
    if not (GFX / 'cargo/bin/rustup').is_file():
        run('/usr/local/bin/rustup-init', '-y', '--no-modify-path', '--profile', 'minimal',
            '--default-toolchain', rust, '--component', 'rust-src')
    run('rustup', 'component', 'list', '--toolchain', rust, '--installed')
    run('python3', BUILDER / 'scripts/build-metal-bridge-macos.py')


if __name__ == '__main__':
    main()
