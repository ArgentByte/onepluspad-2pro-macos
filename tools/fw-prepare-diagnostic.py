#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Export verified source objects into a fresh board firmware build directory."""
import argparse
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile
import tomllib

ROOT = Path(__file__).resolve().parents[1]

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
