# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Input identity of the system volume (root.img): what decides its content besides the Mach-O code its
inventory covers. The desktop build rebuilds root.img when the identity changes and records it beside the
image; the install bundle carries the recorded value, and an update requires the installed one."""
import ast
import hashlib
import json
from pathlib import Path
import tomllib

REPO = Path(__file__).resolve().parents[1]
STAMP = 'root-inputs.json'


def identity(systemos_recipe):
    """The pinned Apple images root.img is assembled from, the SystemOS recipe digest (its files, such as the GPU
    firmware), the scripts that lay it out (mount points, the sbin/mount and sbin/fsck wrappers, the archive
    options and the container manifest), and the pinned APFS tools, their patches and the guest that runs them."""
    build = tomllib.loads((REPO / 'pins/kernel-build.lock.toml').read_text())['desktop_collection']['build']
    apple = {m['component']: m.get('plain_sha256', m['sha256'])
             for m in tomllib.loads((REPO / 'pins/apple.lock.toml').read_text())['member']
             if m['source'] == build and m['component'] in ('OS', 'Cryptex1,SystemOS', 'Cryptex1,AppOS')}
    if len(apple) != 3:
        raise ValueError(f'pins/apple.lock.toml lacks a system image of {build}')
    tools = tomllib.loads((REPO / 'pins/image-tools.lock.toml').read_text())
    files = ['image/assemble_root.py', 'image/system-template.sh', 'image/system-cryptex.sh']
    files += ['image/' + patch for name in ('apfsprogs', 'linux-apfs-rw') for patch in tools[name].get('patches', [])]
    # Of build_volumes.py only what the system volume takes (its UUID and the archive options): the rest of that file
    # builds the Data seed and the project image, and a change there must not make an upgrade demand a new root.
    layout = {node.targets[0].id: ast.literal_eval(node.value)
              for node in ast.parse((REPO / 'image/build_volumes.py').read_text()).body
              if isinstance(node, ast.Assign) and len(node.targets) == 1 and isinstance(node.targets[0], ast.Name)
              and node.targets[0].id in ('UUID', 'ARCHIVE_OPTIONS')}
    record = dict(apple=apple, systemos_recipe=systemos_recipe, layout=[layout['UUID']['SystemOS'], layout['ARCHIVE_OPTIONS']],
                  tools={name: tools[name]['commit'] for name in ('apfsprogs', 'linux-apfs-rw')},
                  guest=[tools['guest']['release'], *(deb['sha256'] for deb in tools['guest']['debs'])],
                  files={name: hashlib.sha256((REPO / name).read_bytes()).hexdigest() for name in files})
    return hashlib.sha256(json.dumps(record, sort_keys=True, separators=(',', ':')).encode()).hexdigest()


def record(volumes, value):
    """Record the identity of the root.img in this volume directory, with the image's digest from root.json."""
    root = json.loads((volumes / 'root.json').read_text())['image_sha256']
    (volumes / STAMP).write_text(json.dumps(dict(root_inputs_sha256=value, root_sha256=root), sort_keys=True) + '\n')


def recorded(path):
    """The recorded identity and image digest, or None when nothing is recorded."""
    return json.loads(Path(path).read_text()) if Path(path).is_file() else None
