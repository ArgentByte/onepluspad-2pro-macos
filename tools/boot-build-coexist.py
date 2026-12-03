#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Build the macOS entry file: the boot selector, the BootShim of an ESP-loader image and the board
values boot/select/compose-coexist needs. The tablet composes the coexistence entry from it and the
Ubuntu kernel it has installed."""
import argparse
import os
from pathlib import Path
import runpy
import subprocess
import tempfile
import tomllib

REPO = Path(__file__).resolve().parents[1]
COMPOSER = runpy.run_path(str(REPO / 'boot/select/compose-coexist'))
need, u32, u64, PAGE = COMPOSER['need'], COMPOSER['u32'], COMPOSER['u64'], COMPOSER['PAGE']


def native_build():
    work = Path('/work')
    source = REPO / 'boot/select'
    config = tomllib.loads((REPO / 'boards/erhai/board.toml').read_text())['boot']['selector']
    defines = [f'-DPMSG_BASE={config["pmsg_base"]:#x}ULL', f'-DPMSG_SIZE={config["pmsg_size"]}']
    for name in ('Entry.S', 'Request.c'):
        subprocess.run(['clang', '--target=aarch64-none-elf', '-O2', '-ffreestanding', '-fno-builtin',
                        '-fno-stack-protector', '-fno-unwind-tables', '-fno-asynchronous-unwind-tables',
                        '-mgeneral-regs-only', '-mstrict-align', '-Wall', '-Wextra', '-Werror', *defines,
                        '-c', source / name, '-o', work / (name + '.o')], check=True)
    elf = work / 'selector.elf'
    subprocess.run(['ld.lld', '--no-undefined', '-T', source / 'Selector.ld', work / 'Entry.S.o', work / 'Request.c.o',
                    '-o', elf], check=True)
    subprocess.run(['llvm-objcopy', '-O', 'binary', elf, work / 'selector.bin'], check=True)


def macos_shim(path):
    with path.open('rb') as f:
        header = f.read(PAGE)
        need(header[:8] == b'ANDROID!' and u32(header, 40) == 2 and u32(header, 36) == PAGE,
             'Expected an Android v2 Erhai UEFI boot image')
        need(u32(header, 16) == 0 and u32(header, 24) == 0, 'UEFI payload must be entirely in the kernel field')
        kernel = f.read(u32(header, 8))
    need(len(kernel) == u32(header, 8) and kernel[56:60] == b'ARMd' and u64(kernel, 16) == len(kernel),
         'Unexpected embedded BootShim header')
    return kernel


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--macos-image', type=Path, required=True, help='ESP-loader v2 image (boot-esp-persistent.img)')
    p.add_argument('--output', type=Path, required=True, help='macOS entry file to write')
    args = p.parse_args()
    output = args.output.resolve()
    need(not output.is_relative_to(REPO), 'Build outside the source repository')
    output.parent.mkdir(parents=True, exist_ok=True)
    build = runpy.run_path(str(REPO / 'tools/build'))
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        work = Path(tmp)
        image = build['container_image'](None, work)
        subprocess.run(['docker', 'run', '--rm', '--network', 'none', '--platform', 'linux/amd64',
                        '--memory', '14g', '--memory-swap', '20g', '--cpus', str(min(8, os.cpu_count() or 1)),
                        '--user', f'{os.getuid()}:{os.getgid()}', '-v', f'{work}:/work', '-v', f'{REPO}:/project:ro',
                        '-w', '/work', '-e', 'HOME=/work', '-e', 'PYTHONDONTWRITEBYTECODE=1',
                        '-e', 'PATH=/usr/lib/llvm-21/bin:/usr/bin:/bin', image, 'python3', '-c',
                        'import runpy;runpy.run_path("/project/tools/boot-build-coexist.py")["native_build"]()'],
                       check=True)
        candidate = work / 'entry'
        COMPOSER['write_entry'](candidate, (work / 'selector.bin').read_bytes(), macos_shim(args.macos_image),
                                build['boot_board']())
        candidate.replace(output)
    print(output)


if __name__ == '__main__':
    main()
