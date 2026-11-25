#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Stage RAM-based DarwinBoot into a fresh copy of the diagnostic firmware source."""
from pathlib import Path
import shutil
import subprocess
import sys

firmware, upstream = map(Path, sys.argv[1:])
repo = Path(__file__).resolve().parents[1]
board = firmware / "Platforms/OnePlus/erhaiPkg"
driver = board / "DarwinRam"
driver.mkdir()
# Origin: UniXNU/DarwinBoot, the arm64e MH_FILESET parser and EL1 handoff.
revision = "8544957e04bdc43e2aac9243764ac16979f15c42"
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
# Read from the same hardware DTS as the ADT, so both describe the same owned window.
import re
dts = (repo / "boards/erhai/erhai.dts").read_text()
cells = re.search(r'memory@[\da-f]+\s*\{[^}]*reg\s*=\s*<([^>]+)>', dts)[1]
hi, lo, shi, slo = (int(cell,0) for cell in cells.split())
row = '  {"XNU_RAM", %#xULL, %#xULL, AddMem, MEM_RES, SYS_MEM_CAP, Reserv, WRITE_BACK},\n' % ((hi<<32)+lo, (shi<<32)+slo)
memory.write_text(memory.read_text().replace("  // Other Memory Regions", row + "  // Other Memory Regions"))
sec = firmware / "Silicon/Qualcomm/PakalaPkg/Library/PlatformSecLib/PlatformSec.c"
sec.write_text(sec.read_text().replace("  if (!MapDiagnosticMailbox", '  checkpoint(box, "SEC enter\\n");\n  if (!MapDiagnosticMailbox'))
