#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Build the pinned development USB transport and retain its readiness protocol."""
import os
from pathlib import Path
import shutil
import subprocess
import sys


def build(work):
    source = Path('/build/driver-inputs/native/tooling/native/pianousb-shell')
    stage = work / 'stage'
    shutil.rmtree(stage, ignore_errors=True)
    staged = stage / 'tooling/native/pianousb-shell/pianousb-shell.c'
    staged.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source / 'pianousb-shell.c', staged)
    patch = Path(__file__).resolve().parent / 'nonblocking-relay.patch'
    subprocess.run(['patch', '--batch', '--forward', '--fuzz=0', '-p1', '-d', stage, '-i', patch], check=True)
    code = staged.read_text()
    old = 'pianousb-shell: a new shell on the tablet (exit starts another)'
    if code.count(old) != 1:
        raise ValueError('Unexpected pinned USB shell banner')
    # The host can send commands once the child has its PTY. Keep the boot-arg gate.
    code = code.replace(old, r'ERHAI_USB_SHELL_READY\r\n' + old)
    adapted = work / 'pianousb-shell.c'
    adapted.write_text(code)
    obj = work / 'pianousb-shell.o'
    root = work / 'install'
    target = root / 'usr/local/libexec/pianousb-shell'
    target.parent.mkdir(parents=True, exist_ok=True)
    sdk, cc, ld, signer = (os.environ[k] for k in ('SDK', 'CC', 'LD', 'SIGNER'))
    subprocess.run([cc, '-target', 'arm64e-apple-macos14.0', '-isysroot', sdk,
                    '-O2', '-c', adapted, '-o', obj], check=True)
    subprocess.run([ld, '-arch', 'arm64e', '-platform_version', 'macos', '14.0', '26.1',
                    '-syslibroot', sdk, '-o', target, obj, '-lSystem'], check=True)
    subprocess.run([signer, 'sign', '--config-file', '/dev/null', '--binary-identifier',
                    'com.unixnu.pianousb-shell', target], check=True)
    target.chmod(0o755)
    launch = root / 'Library/LaunchDaemons/com.unixnu.pianousb-shell.plist'
    launch.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source / launch.name, launch)


if __name__ == '__main__':
    build(Path(sys.argv[1]))
