#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Exercise real host framing against a PTY and a command-recording executable."""
import base64
import contextlib
import io
import json
import os
from pathlib import Path
import pty
import shlex
import subprocess
import sys
import tempfile
import threading
import unittest

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / 'tools/installer'))
from transport import Fastboot, Serial


class TransportTest(unittest.TestCase):
    def test_serial_roundtrip_and_exit_status(self):
        master, slave = pty.openpty()
        with tempfile.TemporaryDirectory(dir=REPO / 'out') as directory:
            root = Path(directory)
            source = root / 'input.bin'
            source.write_bytes(bytes(range(256)) * 800)
            upload = root / 'upload.bin'
            output = root / 'output.bin'
            # The actual target server is POSIX shell; run it through bash so the
            # host checks framing, terminal echo and exit propagation unchanged.
            process = subprocess.Popen(['bash', str(REPO / 'boot/installer/server')],
                                       stdin=master, stdout=master, stderr=master,
                                       start_new_session=True)
            try:
                with contextlib.redirect_stdout(io.StringIO()):
                    serial = Serial(os.ttyname(slave))
                    self.assertEqual(serial.run("printf 'first\\nsecond\\n'"), 'first\nsecond')
                    serial.upload(source, str(upload))
                    serial.download(str(upload), output)
                    self.assertEqual(source.read_bytes(), output.read_bytes())
                    with self.assertRaises(RuntimeError):
                        serial.run('exit 7')
                    serial.close()
            finally:
                process.terminate()
                process.wait(timeout=5)
                os.close(master)
                os.close(slave)

    def test_fastboot_executable_records_exact_argv(self):
        with tempfile.TemporaryDirectory(dir=REPO / 'out') as directory:
            root = Path(directory)
            fake = root / 'fake-fastboot'
            log = root / 'commands.jsonl'
            fake.write_text('#!' + sys.executable + '\nimport sys,json\n'
                            'with open(' + repr(str(log)) + ', "a") as out: out.write(json.dumps(sys.argv[1:])+"\\n")\n'
                            'print("(bootloader) current-slot: a\\nOKAY")\n')
            fake.chmod(0o755)
            fb = Fastboot('FIXTURE', str(fake))
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(fb.variable('current-slot'), 'a')
                fb.flash('macos_root', root / 'root image.sparse')
            commands = [json.loads(line) for line in log.read_text().splitlines()]
            self.assertEqual(commands, [['-s', 'FIXTURE', 'getvar', 'current-slot'],
                              ['-s', 'FIXTURE', '-S', '256M', 'flash', 'macos_root', str(root / 'root image.sparse')]])


if __name__ == '__main__':
    unittest.main()
