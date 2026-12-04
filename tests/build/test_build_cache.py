#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Host tests for pinned input verification, toolchain checks and build caching."""
import hashlib
import io
from pathlib import Path
import runpy
import shutil
import subprocess
import tarfile
import tempfile
import unittest

REPO = Path(__file__).resolve().parents[2]


def cloned_repo(base, copy_dirs):
    """Create a lightweight repository copy where only copy_dirs are real copies and siblings are symlinks."""
    dest = Path(base) / 'repo'
    dest.mkdir()
    copy_set = set(copy_dirs)
    for entry in REPO.iterdir():
        if entry.name == '.git':
            continue
        target = dest / entry.name
        if entry.name in copy_set:
            if entry.is_dir():
                shutil.copytree(entry, target, ignore=shutil.ignore_patterns('__pycache__', '*.pyc'))
            else:
                shutil.copyfile(entry, target)
        else:
            target.symlink_to(entry, target_is_directory=entry.is_dir())
    return dest


class InputVerificationTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)

    def test_kernel_toolchain_change_disallows_incremental_build(self):
        repo = cloned_repo(self.root, ['tools', 'pins', 'kernel'])
        build_mod = runpy.run_path(str(repo / 'tools/build'))
        out = self.root / 'out'
        builder = out / 'builder'
        (builder / 'toolchains/linux').mkdir(parents=True)
        (builder / 'out/k27/xnu/.git').mkdir(parents=True)
        mach = builder / 'out/x12377/build/xnu/native-obj/DEVELOPMENT_ARM64_BCM2837/mach.development.bcm2837.unstripped.noctf'
        mach.parent.mkdir(parents=True)
        mach.write_bytes(b'mach')
        # Without toolchain stamp -> not eligible for incremental build.
        self.assertFalse(build_mod['has_local_kernel_tree'](out))
        tc_stamp = builder / 'out/k27/kernel.toolchain.sha256'
        tc_stamp.write_text(build_mod['kernel_toolchain_version']())
        self.assertTrue(build_mod['has_local_kernel_tree'](out))
        # Bumping [kdk] changes kernel_toolchain_version() -> forces fresh build instead of incremental.
        build_mod['PIN']['kdk']['sha256'] = '0' * 64
        self.assertFalse(build_mod['has_local_kernel_tree'](out))

    def test_ensure_mac_sdk_and_rcodesign_restage_on_pin_change(self):
        build_mod = runpy.run_path(str(REPO / 'tools/build'))
        inputs = self.root / 'inputs'
        out = self.root / 'out'
        inputs.mkdir()
        out.mkdir()

        # 1. ensure_mac_sdk restages when settings_sha256 changes even if directory name stays the same.
        sdk_in = inputs / 'MacOSX26.1.sdk'
        sdk_in.mkdir()
        (sdk_in / 'SDKSettings.json').write_bytes(b'v1')
        (sdk_in / 'marker.txt').write_text('v1')
        build_mod['PIN']['mac_sdk'] = {
            'directory': 'MacOSX26.1.sdk',
            'settings_sha256': hashlib.sha256(b'v1').hexdigest(),
        }
        staged_sdk = build_mod['ensure_mac_sdk'](out, inputs)
        self.assertEqual((staged_sdk / 'marker.txt').read_text(), 'v1')
        (sdk_in / 'SDKSettings.json').write_bytes(b'v2')
        (sdk_in / 'marker.txt').write_text('v2')
        build_mod['PIN']['mac_sdk']['settings_sha256'] = hashlib.sha256(b'v2').hexdigest()
        staged_sdk2 = build_mod['ensure_mac_sdk'](out, inputs)
        self.assertEqual((staged_sdk2 / 'marker.txt').read_text(), 'v2')

        # 2. ensure_rcodesign restages when signer pin sha256 changes.
        def make_tar(filename, body):
            path = inputs / filename
            with tarfile.open(path, 'w:gz') as tar:
                info = tarfile.TarInfo('apple-codesign/rcodesign')
                info.size = len(body)
                info.mode = 0o755
                tar.addfile(info, io.BytesIO(body))
            return hashlib.sha256(path.read_bytes()).hexdigest()

        sha1 = make_tar('signer-v1.tar.gz', b'rcodesign-v1')
        build_mod['PIN']['signer'] = {'filename': 'signer-v1.tar.gz', 'sha256': sha1, 'url': 'file:///unused'}
        tool = build_mod['ensure_rcodesign'](out, inputs)
        self.assertEqual(tool.read_bytes(), b'rcodesign-v1')

        sha2 = make_tar('signer-v2.tar.gz', b'rcodesign-v2')
        build_mod['PIN']['signer'] = {'filename': 'signer-v2.tar.gz', 'sha256': sha2, 'url': 'file:///unused'}
        tool2 = build_mod['ensure_rcodesign'](out, inputs)
        self.assertEqual(tool2.read_bytes(), b'rcodesign-v2')

    def test_ensure_native_checkout_checks_head_when_git_exists(self):
        build_mod = runpy.run_path(str(REPO / 'tools/build'))
        out = self.root / 'out'
        native = out / 'driver-inputs/native'
        native.mkdir(parents=True)
        subprocess.run(['git', 'init', '-q', native], check=True)
        (native / 'a.txt').write_text('wrong-commit')
        subprocess.run(['git', '-C', native, 'add', 'a.txt'], check=True)
        subprocess.run(['git', '-C', native, '-c', 'user.name=t', '-c', 'user.email=t@t',
                        'commit', '-q', '-m', 'wrong'], check=True)
        with self.assertRaises(SystemExit) as ctx:
            build_mod['ensure_native_checkout'](out, self.root / 'inputs')
        self.assertIn('expected', str(ctx.exception))


if __name__ == '__main__':
    unittest.main()
