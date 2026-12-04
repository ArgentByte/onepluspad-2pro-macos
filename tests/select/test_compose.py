#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Offline: compose an entry from a synthetic released set, restore its Linux Image, keep a composed rollback set
and refuse what may not become an entry, with STAGING untouched."""
import hashlib
import json
from pathlib import Path
import runpy
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

REPO = Path(__file__).resolve().parents[2]
TOOL = REPO / 'boot/select/compose-coexist'
AVBTOOL = REPO / 'tools/build-support/avbtool.py'
C = runpy.run_path(str(TOOL))
PAGE = 4096
BOARD = dict(kernel_load=0x80000000, initrd_top=0x90000000, dtb_window=1 << 20, splash_base=0xfc800000,
             splash_size=0x2b00000, boot_bytes=4 << 20)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def pad(data):
    return data + bytes(-len(data) % PAGE)


def linux_image(text=b'linux'):
    image = bytearray(PAGE)
    struct.pack_into('<IIQQ', image, 0, 0xd503201f, 0x14000000 | (64 - 4) // 4, 0, 2 * PAGE)
    image[56:60] = b'ARMd'
    image[64:64 + len(text)] = text
    return bytes(image)


def fdt(*children):
    # / { reserved-memory { #address-cells = <2>; #size-cells = <2>; ranges; CHILDREN }; };
    # Each child is (name, {property: value}).
    strings = bytearray()

    def prop(name, value):
        key = name.encode() + b'\0'
        if key not in strings:
            strings.extend(key)
        return struct.pack('>III', 3, len(value), strings.index(key)) + pad4(value)

    struct_block = struct.pack('>I', 1) + bytes(4) + struct.pack('>I', 1) + pad4(b'reserved-memory\0')
    struct_block += prop('#address-cells', struct.pack('>I', 2)) + prop('#size-cells', struct.pack('>I', 2))
    struct_block += prop('ranges', b'')
    for name, properties in children:
        struct_block += struct.pack('>I', 1) + pad4(name.encode() + b'\0')
        struct_block += b''.join(prop(key, value) for key, value in properties.items()) + struct.pack('>I', 2)
    struct_block += struct.pack('>III', 2, 2, 9)
    strings = bytes(strings)
    off_struct = 40 + 16
    header = struct.pack('>10I', 0xd00dfeed, off_struct + len(struct_block) + len(strings), off_struct,
                         off_struct + len(struct_block), 40, 17, 16, 0, len(strings), len(struct_block))
    return header + bytes(16) + struct_block + strings


def pad4(data):
    return data + bytes(-len(data) % 4)


def released_set(staging, flag=True):
    """A released Ubuntu set as erhai-switch-install-ubuntu-images stages it, with the kernel manifest."""
    staging.mkdir()
    linux, vendor_ramdisk, generic, dtb = linux_image(), b'vendor-ramdisk', b'generic-ramdisk', fdt()
    boot = bytearray(PAGE)
    struct.pack_into('<8sIIII', boot, 0, b'ANDROID!', len(linux), 0, 0x1e0001a7, 1584)
    struct.pack_into('<I', boot, 40, 4)
    boot[44:56] = b'rdinit=/init'
    (staging / 'boot.img').write_bytes(bytes(boot) + pad(linux))
    subprocess.run([sys.executable, AVBTOOL, 'add_hash_footer', '--image', staging / 'boot.img', '--partition_name', 'boot',
                    '--partition_size', str(1 << 20), '--algorithm', 'NONE', '--rollback_index', '3'], check=True)
    init = bytearray(PAGE)
    struct.pack_into('<8sIIII', init, 0, b'ANDROID!', 0, len(generic), 0, 1584)
    struct.pack_into('<I', init, 40, 4)
    (staging / 'init_boot.img').write_bytes(bytes(init) + pad(generic))
    vendor = bytearray(PAGE)
    struct.pack_into('<8sIIIII', vendor, 0, b'VNDRBOOT', 4, PAGE, 0x8000, 0x1000000, len(vendor_ramdisk))
    vendor[28:40] = b'erhai.root=x'
    struct.pack_into('<I', vendor, 2076, 0x100)
    struct.pack_into('<IIQIIII', vendor, 2096, 2128, len(dtb), 0x1f00000, 108, 1, 108, 0)
    (staging / 'vendor_boot.img').write_bytes(bytes(vendor) + pad(vendor_ramdisk) + pad(dtb))
    images = {name: sha((staging / f'{name}.img').read_bytes()) for name in ('boot', 'init_boot', 'vendor_boot')}
    (staging / 'SHA256SUMS').write_text(''.join(f'{d}  {n}.img\n' for n, d in images.items()))
    kernel = dict(kernel_release='7.4.0-fixture', cmdline='rdinit=/init erhai.root=x', images_sha256=images,
                  inputs_sha256={'Image': sha(linux), 'initramfs.cpio.gz': sha(vendor_ramdisk),
                                 'init_boot-ramdisk.cpio.gz': sha(generic), 'sm8750-erhai.dtb': sha(dtb)})
    if flag:
        kernel['abl_display_handover'] = True
    (staging / 'kernel.json').write_text(json.dumps(kernel))
    return linux, vendor_ramdisk + generic, dtb


def snapshot(staging):
    return {path.name: path.read_bytes() for path in sorted(staging.iterdir())}


class Compose(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        selector = b'\x1f\x20\x03\xd5' * 2 + b'ERHSEL01' + struct.pack('<QQQII', 64, 0, 0, 0, 0)
        self.entry = self.root / 'macos-entry.bin'
        C['write_entry'](self.entry, selector, b'bootshim', BOARD)

    def compose(self, staging, entry=None):
        return subprocess.run([sys.executable, TOOL, staging, self.root, '--entry', entry or self.entry,
                               '--avbtool', AVBTOOL], capture_output=True, text=True)

    def test_round_trip_and_refusals(self):
        released = self.root / 'released'
        linux, ramdisk, dtb = released_set(released)
        before = snapshot(released)
        # Without an installed entry file the set stays plain Ubuntu.
        self.assertEqual(self.compose(released, self.root / 'none').returncode, 0)
        self.assertEqual(snapshot(released), before)

        composed = self.root / 'composed'
        shutil.copytree(released, composed)
        self.assertEqual(self.compose(composed).returncode, 0)
        boot = (composed / 'boot.img').read_bytes()
        self.assertEqual(len(boot), BOARD['boot_bytes'])
        self.assertIn(f'{sha(boot)}  boot.img', (composed / 'SHA256SUMS').read_text().splitlines())
        parts = C['read_v2'](boot)
        self.assertTrue(parts['compressed'])
        self.assertEqual(C['split_kernel'](parts['kernel']), linux)
        self.assertEqual((parts['ramdisk'], parts['cmdline'], parts['version']), (ramdisk, b'rdinit=/init erhai.root=x', 0x1e0001a7))
        self.assertEqual(parts['dtb'], C['splash_dtb'](dtb, BOARD['splash_base'], BOARD['splash_size']))
        self.assertIn(b'splash_region\0', parts['dtb'])
        avb = runpy.run_path(str(AVBTOOL))
        header = avb['Avb']()._parse_image(avb['ImageHandler'](str(composed / 'boot.img'), read_only=True))[1]
        self.assertEqual(header.rollback_index, 3)
        again = self.root / 'again'
        shutil.copytree(released, again)
        self.compose(again)
        self.assertEqual((again / 'boot.img').read_bytes(), boot)

        # A rollback to the archived entry keeps it, also when an older composer stored its kernel uncompressed.
        kept = snapshot(composed)
        result = self.compose(composed)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(snapshot(composed), kept)
        older = self.root / 'older'
        shutil.copytree(composed, older)
        C['seal'](C['write_v2'](parts['kernel'], ramdisk, parts['dtb'], parts['cmdline'], parts['version'],
                                parts['addresses']), BOARD['boot_bytes'], 3, 0, AVBTOOL, older / 'boot.img')
        kept = snapshot(older)
        result = self.compose(older)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(snapshot(older), kept)

        # Refused, with STAGING untouched: a kernel without the handover flag, released or already composed, and an
        # entry composed from another Linux Image.
        for staging in (released, composed):
            kernel = json.loads((staging / 'kernel.json').read_text())
            del kernel['abl_display_handover']
            (staging / 'kernel.json').write_text(json.dumps(kernel))
            before = snapshot(staging)
            result = self.compose(staging)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('does not keep the voltages', result.stderr)
            self.assertEqual(snapshot(staging), before)
        foreign = self.root / 'foreign'
        shutil.copytree(again, foreign)
        kernel = json.loads((foreign / 'kernel.json').read_text())
        kernel['inputs_sha256']['Image'] = sha(linux_image(b'other'))
        (foreign / 'kernel.json').write_text(json.dumps(kernel))
        before = snapshot(foreign)
        result = self.compose(foreign)
        self.assertIn('neither the released boot', result.stderr)
        self.assertEqual(snapshot(foreign), before)

    def test_splash_reservation(self):
        """The bootloader finds /reserved-memory/splash_region; the range is reserved once."""
        base, size = BOARD['splash_base'], BOARD['splash_size']
        reg = struct.pack('>QQ', base, size)
        label = b'cont_splash_region\0'
        dt = runpy.run_path(str(REPO / 'tools/erhai-memory.py'))['nodes']
        cases = [
            (fdt(), {'label': label, 'reg': reg}),
            (fdt(('splash@fc800000', {'reg': reg, 'no-map': b''})), {'label': label, 'reg': reg, 'no-map': b''}),
            (fdt(('splash_region', {'reg': reg})), {'label': label, 'reg': reg}),
        ]
        for source, expected in cases:
            out = C['splash_dtb'](source, base, size)
            props = dt(out)[0]
            self.assertEqual([path for path in props if path.startswith('/reserved-memory/')], ['/reserved-memory/splash_region'])
            self.assertEqual(props['/reserved-memory/splash_region'], expected)
            self.assertEqual(C['splash_dtb'](out, base, size), out)
        for source in (fdt(('splash_region', {'reg': struct.pack('>QQ', base, size // 2)})),
                       fdt(('other@fd000000', {'reg': struct.pack('>QQ', base + size // 2, size)})),
                       fdt(('splash@fc800000', {'reg': reg}), ('other@fc800000', {'reg': reg}))):
            with self.assertRaisesRegex(ValueError, 'another way'):
                C['splash_dtb'](source, base, size)


if __name__ == '__main__':
    unittest.main()
