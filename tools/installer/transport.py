# SPDX-License-Identifier: BSD-2-Clause-Patent
"""POSIX USB ACM transport; Python standard library only, Linux and macOS."""
import base64
import glob
import grp
import os
from pathlib import Path
import select
import shlex
import subprocess
import sys
import termios
import time
import tty


RULE = '70-onepluspad-2pro-macos-installer.rules'
RULE_DIRS = ('/etc/udev/rules.d', '/usr/lib/udev/rules.d', '/lib/udev/rules.d')
RULE_HELP = (f'  sudo install -m 644 tools/installer/{RULE} /etc/udev/rules.d/\n'
             '  sudo udevadm control --reload')
ACCESS_HELP = 'This user cannot open the installer USB serial port. Install the udev rule once, then retry:\n' + RULE_HELP
MODEM_HELP = ('ModemManager is running and would type AT commands into the installer shell. Install the current\n'
              'udev rule, which keeps it away from the tablet, then retry:\n' + RULE_HELP)


def quote(value):
    return shlex.quote(str(value))


def preflight():
    """Stop before booting the tablet when the serial port would be refused or disturbed on Linux."""
    if sys.platform != 'linux':
        return
    rules = [Path(d, RULE) for d in RULE_DIRS if Path(d, RULE).exists()]
    if modem_manager_running():
        if not any('ID_MM_DEVICE_IGNORE' in r.read_text() for r in rules):
            raise PermissionError(MODEM_HELP)
    if os.geteuid() == 0 or rules:
        return
    try:
        dialout = grp.getgrnam('dialout').gr_gid
    except KeyError:
        return
    if dialout not in os.getgroups():
        raise PermissionError(ACCESS_HELP)


def modem_manager_running():
    """True when a ModemManager process exists (it probes every new ACM port)."""
    for status in Path('/proc').glob('[0-9]*/comm'):
        try:
            if status.read_text().strip() == 'ModemManager':
                return True
        except OSError:
            continue
    return False


class Serial:
    def __init__(self, path=None, timeout=120):
        deadline = time.monotonic() + timeout
        while True:
            paths = [path] if path else glob.glob('/dev/ttyACM*') + glob.glob('/dev/cu.usbmodem*')
            paths = [p for p in paths if Path(p).exists()]
            if len(paths) > 1:
                raise ValueError('Multiple serial devices; select one with --port')
            if paths:
                break
            if time.monotonic() >= deadline:
                raise TimeoutError('Installer USB serial did not appear')
            time.sleep(1)
        try:
            self.fd = os.open(paths[0], os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        except PermissionError:
            raise PermissionError(ACCESS_HELP) from None
        tty.setraw(self.fd)
        settings = termios.tcgetattr(self.fd)
        settings[4] = settings[5] = termios.B115200
        termios.tcsetattr(self.fd, termios.TCSANOW, settings)
        self.buffer = b''
        self.sequence = 0

    def close(self):
        os.close(self.fd)

    def write(self, data, deadline):
        while data:
            if not select.select([], [self.fd], [], max(0, deadline - time.monotonic()))[1]:
                raise TimeoutError('Serial write timed out')
            n = os.write(self.fd, data)
            data = data[n:]

    def line(self, deadline):
        while b'\n' not in self.buffer:
            if not select.select([self.fd], [], [], max(0, deadline - time.monotonic()))[0]:
                raise TimeoutError('Serial response timed out')
            chunk = os.read(self.fd, 65536)
            if not chunk:
                raise ConnectionError('Installer serial disconnected')
            self.buffer += chunk
        line, self.buffer = self.buffer.split(b'\n', 1)
        return line.rstrip(b'\r')

    def run(self, command, timeout=180, label=None):
        self.sequence += 1
        token = f'I{self.sequence}'
        print('SERIAL ' + (label or command), flush=True)
        deadline = time.monotonic() + timeout
        self.write((token + ' ' + command + '\n').encode(), deadline)
        output = bytearray()
        started = False
        while True:
            line = self.line(deadline)
            if line == f'BEGIN {token}'.encode():
                started = True
                continue
            if not started:
                continue
            if line.startswith(f'END {token} '.encode()):
                if int(line.split()[-1]):
                    raise RuntimeError(output.decode(errors='replace'))
                return output.decode().strip()
            output += line + b'\n'

    def download(self, remote, local):
        encoded = self.run(f'base64 {quote(remote)}', timeout=600)
        with Path(local).open('xb') as stream:
            stream.write(base64.b64decode(encoded))
            stream.flush()
            os.fsync(stream.fileno())

    def upload(self, local, remote):
        self.run(f': > {quote(remote)}')
        with Path(local).open('rb') as stream:
            while chunk := stream.read(48 * 1024):
                data = base64.b64encode(chunk).decode()
                # Keep logs readable: the command is still printed without binary data.
                self._upload_chunk(data, remote)

    def _upload_chunk(self, data, remote):
        self.run(f"printf %s {quote(data)} | base64 -d >> {quote(remote)}",
                 label=f"upload {len(data) * 3 // 4} bytes -> {remote}")

    def reboot_bootloader(self):
        # ACK before reboot; do not require a reply over a disappearing USB link.
        self.run('sync; (sleep 1; reboot-bootloader) >/dev/null 2>&1 &')


class Fastboot:
    def __init__(self, serial, executable='fastboot'):
        self.base = [executable, '-s', serial]

    def run(self, *args):
        command = [*self.base, *map(str, args)]
        print('HOST ' + shlex.join(command), flush=True)
        result = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                text=True, timeout=1800 if 'flash' in args else 120)
        # Print before raising: the bootloader's reason for a refusal is only in this output.
        print(result.stdout.strip(), flush=True)
        result.check_returncode()
        return result.stdout

    def variable(self, name):
        import re
        out = self.run('getvar', name)
        match = re.search(r'(?:^|\s)' + re.escape(name) + r':\s*(\S+)', out)
        if not match:
            raise RuntimeError('Missing fastboot variable ' + name)
        return match[1]

    def flash(self, name, path):
        self.run('-S', '256M', 'flash', name, path)
