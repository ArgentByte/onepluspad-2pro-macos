#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Stage RAM-based DarwinBoot into a fresh copy of the diagnostic firmware source."""
import argparse
from pathlib import Path
import runpy
import shutil
import subprocess
import tomllib

repo = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("firmware", type=Path)
parser.add_argument("upstream", type=Path)
parser.add_argument("--board-config", type=Path, default=repo / "boards/erhai/board.toml")
parser.add_argument("--memory-map", type=Path, required=True)
args = parser.parse_args()
firmware, upstream = args.firmware, args.upstream
board_memory = runpy.run_path(str(repo / "tools/fw-prepare-diagnostic.py"))["board_memory"]
mem = runpy.run_path(str(repo / 'tools/erhai-memory.py'))
layout = mem['load'](args.memory_map)
base, size, _ = board_memory(tomllib.loads(args.board_config.read_text()), layout)
board = firmware / "Platforms/OnePlus/erhaiPkg"
driver = board / "DarwinRam"
driver.mkdir()
# Origin: UniXNU/DarwinBoot, the arm64e MH_FILESET parser and EL1 handoff.
revision = tomllib.loads((repo / "pins/kernel-build.lock.toml").read_text())["darwinboot"]["commit"]
def source(name):
    return subprocess.check_output(["git", "-C", upstream, "show", revision + ":DarwinBootPkg/Driver/" + name])
for name in ("Entry.S", "BootArgs.h", "WindowSize.h"):
    (driver / name).write_bytes(source(name))
c = source("DarwinBoot.c").decode()
def part(a, b):
    return c[c.index(a):c.index(b)]
readers = (part("#define WINDOW_SIZE", "STATIC EFI_HANDLE") + part("STATIC UINT32 U32", "STATIC\nEFI_STATUS\nReadBootVideo") +
           part("STATIC\nEFI_STATUS\nParseKernelHeader", "STATIC\nBOOLEAN\nValidTrustCaches") +
           part("STATIC\nEFI_STATUS\nGetMap", "// End of the run"))
# Capability bits of the collection and its kernel member can differ.
readers = readers.replace("(U32 (Data + Header + 8) != U32 (Data + 8))",
                          "(((U32 (Data + Header + 8) ^ U32 (Data + 8)) & 0x00ffffff) != 0)")
readers = readers.replace('!DarwinWindowSizeValid (*WindowSize)', '*WindowSize != MAIN_SPAN')
(driver / "DarwinReaders.inc").write_text("// SPDX-License-Identifier: BSD-2-Clause-Patent\n" + readers)
for name in ("DarwinRam.c", "DarwinRam.inf", "Handoff.h"):
    shutil.copyfile(repo / "boot/darwin" / name, driver / name)
shutil.copyfile(repo / "firmware/diagnostic/Checkpoint.h", driver / "Checkpoint.h")
mods = ["MdeModulePkg/Universal/PCD/Dxe/Pcd.inf", "MdeModulePkg/Core/RuntimeDxe/RuntimeDxe.inf",
        "ArmPkg/Drivers/CpuDxe/CpuDxe.inf", "ArmPkg/Drivers/ArmGicDxe/ArmGicDxe.inf",
        "ArmPkg/Drivers/TimerDxe/TimerDxe.inf", "erhaiPkg/DarwinRam/DarwinRam.inf"]
old = "erhaiPkg/Diagnostic/Banner.inf"
dsc = board / "erhai.dsc"
dsc.write_text(dsc.read_text().replace(old, "\n  ".join(mods)))
fdf = board / "erhai.fdf"
s = fdf.read_text().replace("  APRIORI DXE {\n    INF " + old + "\n  }", "  APRIORI DXE {\n" +
                             "".join("    INF " + m + "\n" for m in mods[:-1]) + "  }")
fdf.write_text(s.replace("  INF " + old, "\n".join("  INF " + m for m in mods)))
memory = board / "Library/MemoryMapLib/MemoryMapLib.c"
mapped, eligible = mem['fd_map'](layout, memory.read_text())
memory.write_text(mapped)
(driver / 'ErhaiMemory.h').write_text(mem['c_header'](layout, eligible))
shutil.copyfile(repo / 'boot/darwin/MemoryHandoff.inc', driver / 'MemoryHandoff.inc')
sec = firmware / "Silicon/Qualcomm/PakalaPkg/Library/PlatformSecLib/PlatformSec.c"
sec.write_text(sec.read_text().replace("  if (!MapDiagnosticMailbox", '  checkpoint(box, "SEC enter\\n");\n  if (!MapDiagnosticMailbox'))
