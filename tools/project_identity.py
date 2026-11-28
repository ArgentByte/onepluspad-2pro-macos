# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Project version and attribution shared by the boot and image builders."""
from datetime import datetime, timezone
import os
from pathlib import Path
import shutil
import subprocess
import tomllib

ROOT = Path(__file__).resolve().parents[1]
NAME = 'onepluspad-2pro-macos'
URL = 'https://github.com/yzddmr6/' + NAME


def version():
    return (ROOT / 'VERSION').read_text().strip()


def revision():
    return subprocess.check_output(['git', '-C', ROOT, 'rev-parse', '--short=12', 'HEAD'], text=True).strip()


def firmware():
    kernel = tomllib.loads((ROOT / 'pins/kernel-build.lock.toml').read_text())
    uefi = tomllib.loads((ROOT / 'pins/firmware.lock.toml').read_text())
    loader = f"DarwinBoot {kernel['darwinboot']['commit'][:12]} / UEFI {uefi['tree'][0]['commit'][:12]}"
    values = {'system-firmware-version': f'{NAME} {version()} ({revision()})',
              'firmware-version': loader}
    if any(len(v.encode()) >= 128 for v in values.values()):
        raise ValueError('Firmware identity exceeds the XNU 128-byte buffer')
    return values


def bundle(info, descriptor):
    # An explicit empty string denotes an original project component.
    authors = descriptor['copyright']
    if not isinstance(authors, str):
        raise ValueError('Bundle copyright must be a string')
    info['CFBundleVersion'] = info['CFBundleShortVersionString'] = version()
    prefix = f'{authors}; ' if authors else ''
    info['NSHumanReadableCopyright'] = prefix + 'Copyright © 2026 yzddmr6 · github.com/yzddmr6/' + NAME
    return info


def kext_entries(entries, descriptors):
    for entry in entries:
        identifier = entry.get('CFBundleIdentifier')
        if identifier in descriptors:
            bundle(entry, descriptors[identifier])
            if 'OSBundleCompatibleVersion' in entry:
                entry['OSBundleCompatibleVersion'] = version()
        for dependency in entry.get('OSBundleLibraries', {}):
            if dependency in descriptors:
                entry['OSBundleLibraries'][dependency] = version()


def stage(directory):
    target = directory / 'Library/Application Support' / NAME
    target.mkdir(parents=True, exist_ok=True)
    date = datetime.fromtimestamp(int(os.environ['SOURCE_DATE_EPOCH']), timezone.utc) if 'SOURCE_DATE_EPOCH' in os.environ else datetime.now(timezone.utc)
    (target / 'VERSION').write_text(f'{version()}\ncommit={revision()}\nbuilt={date.isoformat()}\n')
    shutil.copyfile(ROOT / 'NOTICE', target / 'NOTICE')
    shutil.copyfile(ROOT / 'LICENSE', target / 'LICENSE')
    for source in (ROOT / 'LICENSES').glob('*.txt'):
        (target / 'LICENSES').mkdir(exist_ok=True)
        shutil.copyfile(source, target / 'LICENSES' / source.name)
    # Preserve the full component notices and original license texts as well.
    for source in sorted((ROOT / 'drivers').rglob('*')):
        if source.is_file() and source.name in ('LICENSE', 'NOTICE', 'NOTICE.md'):
            dest = target / 'components' / source.relative_to(ROOT)
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(source, dest)
    shutil.copyfile(ROOT / 'docs/SYSTEM-IDENTITY.md', target / 'README')
    shutil.copyfile(ROOT / 'docs/SYSTEM-IDENTITY.en.md', target / 'README.en')
    return target
