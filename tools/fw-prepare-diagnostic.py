#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Export verified source objects into a fresh board firmware build directory."""
import argparse
from pathlib import Path
import re
import subprocess
import sys
import tarfile
import tempfile
import tomllib

ROOT = Path(__file__).resolve().parents[1]

def board_memory(config):
    """Render the hardware DTS and return the matching UEFI physical window."""
    template = (ROOT / "boards/erhai/erhai.dts").read_text()
    marker = "/* XNU_RAM_REG */"
    node = re.search(r'\bmemory@([\da-fA-F]+)\s*\{[^}]*?' + re.escape(marker), template)
    if node is None or template.count(marker) != 1:
        raise ValueError("Expected one XNU_RAM_REG marker in the board memory node")
    base = int(node[1], 16)
    size = int(str(config["payload"]["adt"]["owned_memory_size"]), 0)
    # Match the pinned DarwinBoot WindowSize.h accepted range and alignment.
    if not 0x10000000 <= size <= 0x200000000 or size % 0x200000:
        raise ValueError("owned_memory_size must be 256 MiB to 8 GiB in 2 MiB steps")
    reg = f"reg = <{base >> 32:#x} {base & 0xffffffff:#x} {size >> 32:#x} {size & 0xffffffff:#x}>;"
    return base, size, template.replace(marker, reg)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("uefi", "community", "secpart", "output"):
        parser.add_argument("--" + name, type=Path, required=True)
    args = parser.parse_args()
    pins = tomllib.loads((ROOT / "pins/firmware.lock.toml").read_text())
    board = pins["board_patch"]
    patch = subprocess.check_output(["git", "-C", args.community, "show", board["commit"] + ":" + board["path"]])
    args.output.mkdir(parents=True, exist_ok=False)
    for tree in pins["tree"]:
        path = tree["path"]
        destination = args.output / path
        destination.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryFile(dir=args.output) as archive:
            subprocess.run(["git", "-C", args.uefi / path, "archive", "--format=tar", tree["commit"]],
                           stdout=archive, check=True)
            archive.seek(0)
            with tarfile.open(fileobj=archive, mode="r:") as tar:
                tar.extractall(destination, filter="data")
    for directory, diff in [(args.output, patch)] + [
        (args.output / "Mu_Basecore", path.read_bytes()) for path in sorted(
            (args.output / "Resources/MuPatches").glob("*.patch"))]:
        subprocess.run(["patch", "--batch", "--forward", "--binary", "-s", "-p1"], cwd=directory, input=diff, check=True)
    subprocess.run([sys.executable, ROOT / "tools/fw-stage-profile.py", args.output, ROOT / "firmware/diagnostic",
                    args.secpart], check=True)

if __name__ == "__main__":
    main()
