#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause-Patent
"""Generate and update EFI/UniXNU/unixnu.toml from installed operating systems."""
import argparse
from dataclasses import dataclass
from pathlib import Path
import sys
import tempfile
import tomllib
from typing import Sequence

REPO = Path(__file__).resolve().parents[2]
DEFAULT_BOARD_CONFIG = REPO / "boards/erhai/board.toml"
SCHEMA_VERSION = 1
# Default multi-OS menu countdown in seconds (UniXNU unixnu.toml specification).
DEFAULT_MULTI_TIMEOUT = 3
SYSTEM_ORDER = ("macos", "linux", "android")
UTILITY_ACTIONS = (
    ("reset", "Restart", "reset"),
    ("shutdown", "Power off", "shutdown"),
    ("fastboot", "Fastboot", "fastboot"),
)
LAYOUTS = {
    "macos": ("macos",),
    "android-macos": ("macos", "android"),
    "linux-macos": ("macos", "linux"),
    "android-linux-macos": ("macos", "linux", "android"),
}


@dataclass(frozen=True)
class MacosEntry:
    title: str = "macOS"
    path: str = "/EFI/DARWIN/BOOT.BIN"
    args: str | None = None


@dataclass(frozen=True)
class LinuxEntry:
    title: str = "Ubuntu"
    path: str = "/EFI/LINUX/vmlinuz"
    initrd: str | None = "/EFI/LINUX/initrd.img"
    dtb: str | None = "/EFI/LINUX/dtb"
    args: str | None = None


def _toml_quote(value: str, field: str) -> str:
    if not isinstance(value, str):
        raise ValueError(f"{field} must be a string")
    out = ['"']
    for ch in value:
        code = ord(ch)
        if code < 0x20 or code >= 0x7F:
            raise ValueError(f"{field} must be printable ASCII (got U+{code:04X})")
        if ch == "\\":
            out.append("\\\\")
        elif ch == '"':
            out.append('\\"')
        else:
            out.append(ch)
    out.append('"')
    return "".join(out)


def _require_volume_path(path: str, field: str) -> str:
    if not path or path[0] not in ("/", "\\"):
        raise ValueError(f"{field} must be a volume-absolute path starting with '/' or '\\'")
    return path


def _board_title(board_config: Path | None) -> str:
    path = board_config or DEFAULT_BOARD_CONFIG
    data = tomllib.loads(path.read_text(encoding="utf-8"))
    return data["adt"]["product"]["string"]["product-name"]


def _normalize_systems(systems: Sequence[str]) -> tuple[str, ...]:
    seen = set()
    ordered = []
    for item in systems:
        name = item.strip().lower()
        if name not in SYSTEM_ORDER:
            raise ValueError(f"Unknown operating system {item!r}; expected one of {', '.join(SYSTEM_ORDER)}")
        if name in seen:
            raise ValueError(f"Duplicate operating system {name!r}")
        seen.add(name)
        ordered.append(name)
    if not ordered:
        raise ValueError("At least one operating system must be installed")
    return tuple(s for s in SYSTEM_ORDER if s in seen)


def generate_unixnu_toml(
    systems: Sequence[str],
    *,
    default: str | None = None,
    timeout: int | None = None,
    title: str | None = None,
    board_config: Path | None = None,
    macos: MacosEntry | None = None,
    linux: LinuxEntry | None = None,
) -> str:
    """Render unixnu.toml for the given set of installed operating systems."""
    installed = _normalize_systems(systems)
    chosen_default = installed[0] if default is None else default.strip().lower()
    if chosen_default not in installed:
        raise ValueError(f"Default system {default!r} is not among installed systems {installed}")

    if timeout is None:
        chosen_timeout = 0 if len(installed) == 1 else DEFAULT_MULTI_TIMEOUT
    else:
        if isinstance(timeout, bool) or not isinstance(timeout, int) or timeout < -1:
            raise ValueError("timeout must be an integer >= -1")
        chosen_timeout = timeout

    ui_title = title if title is not None else _board_title(board_config)
    macos_spec = macos or MacosEntry()
    linux_spec = linux or LinuxEntry()

    lines = [
        "# SPDX-License-Identifier: BSD-2-Clause-Patent",
        f"version = {SCHEMA_VERSION}",
        "",
        "[boot]",
        f"default = {_toml_quote(chosen_default, 'default')}",
        f"timeout = {chosen_timeout}",
        "connect_all = true",
        "",
        "[ui]",
        f"title = {_toml_quote(ui_title, 'ui.title')}",
        'console = "graphics"',
        'layout = "auto"',
    ]

    for system in installed:
        lines.append("")
        lines.append("[[entry]]")
        if system == "macos":
            lines.append('id = "macos"')
            lines.append(f"title = {_toml_quote(macos_spec.title, 'macos.title')}")
            lines.append('type = "xnu"')
            lines.append(f"path = {_toml_quote(_require_volume_path(macos_spec.path, 'macos.path'), 'macos.path')}")
            if macos_spec.args is not None:
                lines.append(f"args = {_toml_quote(macos_spec.args, 'macos.args')}")
        elif system == "linux":
            lines.append('id = "linux"')
            lines.append(f"title = {_toml_quote(linux_spec.title, 'linux.title')}")
            lines.append('type = "linux"')
            lines.append(f"path = {_toml_quote(_require_volume_path(linux_spec.path, 'linux.path'), 'linux.path')}")
            if linux_spec.initrd is not None:
                lines.append(
                    f"initrd = {_toml_quote(_require_volume_path(linux_spec.initrd, 'linux.initrd'), 'linux.initrd')}"
                )
            if linux_spec.dtb is not None:
                dtb_val = linux_spec.dtb if linux_spec.dtb == "firmware" else _require_volume_path(linux_spec.dtb, "linux.dtb")
                lines.append(f"dtb = {_toml_quote(dtb_val, 'linux.dtb')}")
            if linux_spec.args is not None:
                lines.append(f"args = {_toml_quote(linux_spec.args, 'linux.args')}")
        elif system == "android":
            lines.append('id = "android"')
            lines.append('title = "Android"')
            lines.append('type = "action"')
            lines.append('action = "android"')

    for entry_id, entry_title, action in UTILITY_ACTIONS:
        lines.extend([
            "",
            "[[entry]]",
            f"id = {_toml_quote(entry_id, 'entry.id')}",
            f"title = {_toml_quote(entry_title, 'entry.title')}",
            'type = "action"',
            f"action = {_toml_quote(action, 'entry.action')}",
        ])

    rendered = "\n".join(lines) + "\n"
    tomllib.loads(rendered)
    return rendered


def parse_unixnu_toml(text: str) -> dict:
    """Parse unixnu.toml and return its boot settings and installed OS entries."""
    doc = tomllib.loads(text)
    if doc.get("version") != SCHEMA_VERSION:
        raise ValueError(f"Unsupported unixnu.toml schema version: {doc.get('version')!r}")
    boot = doc.get("boot") or {}
    entries = doc.get("entry") or []
    systems = tuple(e["id"] for e in entries if e.get("id") in SYSTEM_ORDER and e.get("enabled", True))
    if not systems:
        raise ValueError("unixnu.toml contains no operating system entries")
    default = boot.get("default", systems[0])
    if default not in systems:
        raise ValueError(f"Default entry {default!r} is not an installed operating system ({systems})")
    return {
        "version": SCHEMA_VERSION,
        "default": default,
        "timeout": int(boot.get("timeout", DEFAULT_MULTI_TIMEOUT)),
        "title": (doc.get("ui") or {}).get("title", "UniXNU"),
        "systems": systems,
        "entries": entries,
    }


def set_default_system(text: str, system_id: str, *, timeout: int | None = None) -> str:
    """Update [boot].default (and optionally [boot].timeout) in an existing unixnu.toml."""
    parsed = parse_unixnu_toml(text)
    target = system_id.strip().lower()
    if target not in parsed["systems"]:
        raise ValueError(f"Operating system {system_id!r} is not installed (available: {', '.join(parsed['systems'])})")
    if timeout is not None and (isinstance(timeout, bool) or not isinstance(timeout, int) or timeout < -1):
        raise ValueError("timeout must be an integer >= -1")

    macos_spec = None
    linux_spec = None
    for entry in parsed["entries"]:
        eid = entry.get("id")
        if eid == "macos":
            macos_spec = MacosEntry(
                title=entry.get("title", "macOS"),
                path=entry["path"],
                args=entry.get("args"),
            )
        elif eid == "linux":
            linux_spec = LinuxEntry(
                title=entry.get("title", "Ubuntu"),
                path=entry["path"],
                initrd=entry.get("initrd"),
                dtb=entry.get("dtb"),
                args=entry.get("args"),
            )

    return generate_unixnu_toml(
        parsed["systems"],
        default=target,
        timeout=parsed["timeout"] if timeout is None else timeout,
        title=parsed["title"],
        macos=macos_spec,
        linux=linux_spec,
    )


def _write_atomic(path: Path, content: str) -> None:
    path = path.resolve()
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile("w", encoding="utf-8", dir=path.parent, delete=False) as tmp:
        tmp.write(content)
        tmp_path = Path(tmp.name)
    tmp_path.replace(path)


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="cmd", required=True)

    gen = sub.add_parser("generate", help="generate unixnu.toml for installed systems or an installer layout")
    group = gen.add_mutually_exclusive_group(required=True)
    group.add_argument("--layout", choices=tuple(LAYOUTS), help="named installer layout")
    group.add_argument("--systems", help="comma-separated list of installed OS IDs (macos,linux,android)")
    gen.add_argument("--default", help="default OS ID")
    gen.add_argument("--timeout", type=int, help="menu timeout in seconds (0 = boot immediately)")
    gen.add_argument("--title", help="override UI header title")
    gen.add_argument("--board-config", type=Path, default=DEFAULT_BOARD_CONFIG)
    gen.add_argument("--macos-path", default="/EFI/DARWIN/BOOT.BIN")
    gen.add_argument("--macos-args")
    gen.add_argument("--linux-title", default="Ubuntu")
    gen.add_argument("--linux-path", default="/EFI/LINUX/vmlinuz")
    gen.add_argument("--linux-initrd", default="/EFI/LINUX/initrd.img")
    gen.add_argument("--linux-dtb", default="/EFI/LINUX/dtb")
    gen.add_argument("--linux-args")
    gen.add_argument("-o", "--output", type=Path, help="output file (stdout if omitted)")

    lst = sub.add_parser("list", help="list installed systems and default from unixnu.toml")
    lst.add_argument("config", type=Path)

    sdef = sub.add_parser("default", help="update the persistent default OS in unixnu.toml")
    sdef.add_argument("config", type=Path)
    sdef.add_argument("system", help="installed OS ID (macos, linux, android)")
    sdef.add_argument("--timeout", type=int, help="optional timeout override")

    args = parser.parse_args(argv)
    if args.cmd == "generate":
        systems = LAYOUTS[args.layout] if args.layout else [s for s in args.systems.split(",") if s.strip()]
        text = generate_unixnu_toml(
            systems,
            default=args.default,
            timeout=args.timeout,
            title=args.title,
            board_config=args.board_config,
            macos=MacosEntry(path=args.macos_path, args=args.macos_args),
            linux=LinuxEntry(
                title=args.linux_title,
                path=args.linux_path,
                initrd=args.linux_initrd or None,
                dtb=args.linux_dtb or None,
                args=args.linux_args,
            ),
        )
        if args.output:
            _write_atomic(args.output, text)
        else:
            sys.stdout.write(text)
        return 0

    if args.cmd == "list":
        info = parse_unixnu_toml(args.config.read_text(encoding="utf-8"))
        for sys_id in info["systems"]:
            mark = "*" if sys_id == info["default"] else " "
            print(f"{mark} {sys_id}")
        print(f"timeout={info['timeout']}")
        return 0

    if args.cmd == "default":
        updated = set_default_system(
            args.config.read_text(encoding="utf-8"),
            args.system,
            timeout=args.timeout,
        )
        _write_atomic(args.config, updated)
        return 0

    return 1


if __name__ == "__main__":
    raise SystemExit(main())
