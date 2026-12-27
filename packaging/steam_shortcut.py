#!/usr/bin/env python3
"""Add or update a Beatdown non-Steam shortcut in shortcuts.vdf.

The file is Steam's binary KeyValues format. Existing shortcuts are kept.
A backup is written before any change. Re-running is idempotent.
"""

from __future__ import annotations

import argparse
import os
import shutil
import struct
import sys
import time
import zlib
from pathlib import Path
from typing import Any

SHORTCUT_NAME = "Beatdown"


class VdfError(Exception):
    pass


def _read_cstr(data: bytes, pos: int) -> tuple[str, int]:
    end = data.find(b"\x00", pos)
    if end < 0:
        raise VdfError("unterminated string in shortcuts.vdf")
    return data[pos:end].decode("utf-8", "replace"), end + 1


def parse_map(data: bytes, pos: int = 0) -> tuple[dict[str, Any], int]:
    items: dict[str, Any] = {}
    while pos < len(data):
        kind = data[pos]
        pos += 1
        if kind == 0x08:
            return items, pos
        key, pos = _read_cstr(data, pos)
        if kind == 0x00:
            child, pos = parse_map(data, pos)
            items[key] = child
        elif kind == 0x01:
            value, pos = _read_cstr(data, pos)
            items[key] = value
        elif kind == 0x02:
            if pos + 4 > len(data):
                raise VdfError("truncated int32 in shortcuts.vdf")
            items[key] = struct.unpack_from("<i", data, pos)[0]
            pos += 4
        elif kind == 0x07:
            if pos + 8 > len(data):
                raise VdfError("truncated uint64 in shortcuts.vdf")
            items[key] = struct.unpack_from("<Q", data, pos)[0]
            pos += 8
        else:
            raise VdfError(f"unsupported shortcuts.vdf type {kind} for {key}")
    raise VdfError("shortcuts.vdf ended without a closing marker")


def dump_map(items: dict[str, Any]) -> bytes:
    out = bytearray()
    for key, value in items.items():
        key_b = key.encode("utf-8") + b"\x00"
        if isinstance(value, dict):
            out.append(0x00)
            out.extend(key_b)
            out.extend(dump_map(value))
        elif isinstance(value, str):
            out.append(0x01)
            out.extend(key_b)
            out.extend(value.encode("utf-8") + b"\x00")
        elif isinstance(value, int) and not isinstance(value, bool):
            if value < -2147483648 or value > 0xFFFFFFFF:
                out.append(0x07)
                out.extend(key_b)
                out.extend(struct.pack("<Q", value & 0xFFFFFFFFFFFFFFFF))
            elif value > 2147483647:
                out.append(0x02)
                out.extend(key_b)
                out.extend(struct.pack("<I", value & 0xFFFFFFFF))
            else:
                out.append(0x02)
                out.extend(key_b)
                out.extend(struct.pack("<i", value))
        else:
            raise VdfError(f"cannot write {key}")
    out.append(0x08)
    return bytes(out)


def load_shortcuts(path: Path) -> dict[str, Any]:
    if not path.is_file() or path.stat().st_size == 0:
        return {"shortcuts": {}}
    data = path.read_bytes()
    root, pos = parse_map(data, 0)
    if pos != len(data):
        # Some Steam files omit the final 0x08. Accept a complete root map.
        if pos < len(data) and data[pos:] == b"\x08":
            pass
        elif pos != len(data):
            raise VdfError("trailing bytes in shortcuts.vdf")
    if "shortcuts" not in root or not isinstance(root["shortcuts"], dict):
        raise VdfError("shortcuts.vdf has no shortcuts map")
    return root


def dump_shortcuts(root: dict[str, Any]) -> bytes:
    return dump_map(root)


def quote_path(path: str) -> str:
    if path.startswith('"') and path.endswith('"'):
        return path
    return f'"{path}"'


def unquote_path(path: str) -> str:
    if len(path) >= 2 and path[0] == '"' and path[-1] == '"':
        return path[1:-1]
    return path


def shortcut_appid(exe: str, name: str) -> int:
    crc = zlib.crc32((exe + name).encode("utf-8")) & 0xFFFFFFFF
    appid = crc | 0x80000000
    if appid >= 0x80000000:
        return appid - 0x100000000
    return appid


def is_beatdown(entry: dict[str, Any], exe: str) -> bool:
    name = str(entry.get("AppName", entry.get("appname", "")))
    got_exe = unquote_path(str(entry.get("Exe", entry.get("exe", ""))))
    if name == SHORTCUT_NAME:
        return True
    return os.path.basename(got_exe) in {"launch-beatdown.sh", "launch-beatdown-gamescope.sh"} and (
        os.path.basename(exe) in {"launch-beatdown.sh", "launch-beatdown-gamescope.sh"}
    )


def next_index(shortcuts: dict[str, Any]) -> str:
    used = []
    for key in shortcuts:
        try:
            used.append(int(key))
        except ValueError:
            continue
    n = 0
    while n in used:
        n += 1
    return str(n)


def make_entry(exe: str, start_dir: str, launch: str) -> dict[str, Any]:
    quoted_exe = quote_path(exe)
    return {
        "appid": shortcut_appid(quoted_exe, SHORTCUT_NAME),
        "AppName": SHORTCUT_NAME,
        "Exe": quoted_exe,
        "StartDir": quote_path(start_dir),
        "icon": "",
        "ShortcutPath": "",
        "LaunchOptions": launch,
        "IsHidden": 0,
        "AllowDesktopConfig": 1,
        "AllowOverlay": 1,
        "OpenVR": 0,
        "Devkit": 0,
        "DevkitGameID": "",
        "DevkitOverrideAppID": 0,
        "LastPlayTime": 0,
        "FlatpakAppID": "",
        "tags": {},
    }


def upsert(root: dict[str, Any], exe: str, start_dir: str, launch: str) -> str:
    shortcuts = root.setdefault("shortcuts", {})
    if not isinstance(shortcuts, dict):
        raise VdfError("shortcuts is not a map")
    found = None
    for key, entry in shortcuts.items():
        if isinstance(entry, dict) and is_beatdown(entry, exe):
            found = key
            break
    entry = make_entry(exe, start_dir, launch)
    if found is None:
        key = next_index(shortcuts)
        shortcuts[key] = entry
        return f"added shortcut {key}"
    old = shortcuts[found]
    keep_play = old.get("LastPlayTime", 0) if isinstance(old, dict) else 0
    entry["LastPlayTime"] = keep_play
    if old == entry:
        return f"shortcut {found} already up to date"
    shortcuts[found] = entry
    return f"updated shortcut {found}"


def backup(path: Path) -> Path | None:
    if not path.is_file():
        return None
    stamp = time.strftime("%Y%m%d%H%M%S")
    dest = path.with_name(path.name + f".bak.{stamp}")
    shutil.copy2(path, dest)
    simple = path.with_name(path.name + ".bak")
    shutil.copy2(path, simple)
    return dest


def steam_userdata_dirs(home: Path) -> list[Path]:
    candidates = [
        home / ".steam/steam/userdata",
        home / ".local/share/Steam/userdata",
        home / ".var/app/com.valvesoftware.Steam/.local/share/Steam/userdata",
        home / ".var/app/com.valvesoftware.Steam/.steam/steam/userdata",
    ]
    found: list[Path] = []
    seen: set[Path] = set()
    for root in candidates:
        if not root.is_dir():
            continue
        for child in sorted(root.iterdir()):
            if child.is_dir() and child.name.isdigit() and child.name != "0":
                resolved = child.resolve()
                if resolved not in seen:
                    seen.add(resolved)
                    found.append(child)
    return found


def install_one(vdf: Path, exe: str, start_dir: str, launch: str) -> str:
    vdf.parent.mkdir(parents=True, exist_ok=True)
    root = load_shortcuts(vdf)
    before = dump_shortcuts(root) if vdf.is_file() else b""
    message = upsert(root, exe, start_dir, launch)
    after = dump_shortcuts(root)
    if vdf.is_file() and before == after:
        return message
    if vdf.is_file():
        backup(vdf)
    tmp = vdf.with_name(vdf.name + ".tmp")
    tmp.write_bytes(after)
    tmp.replace(vdf)
    return message


def main(argv: list[str]) -> int:
    parser = argparse.ArgumentParser(description="Register Beatdown as a Steam non-Steam shortcut")
    parser.add_argument("--exe", required=True, help="absolute path to launch-beatdown.sh")
    parser.add_argument("--start-dir", required=True, help="bundle directory")
    parser.add_argument("--launch-options", default="", help="Steam launch options")
    parser.add_argument("--vdf", action="append", default=[], help="shortcuts.vdf path (repeatable)")
    parser.add_argument("--home", default="", help="home directory used to find Steam userdata")
    args = parser.parse_args(argv)

    exe = str(Path(args.exe).resolve())
    start_dir = str(Path(args.start_dir).resolve())
    targets = [Path(p) for p in args.vdf]
    if not targets:
        home = Path(args.home or os.environ.get("HOME") or "")
        if not home:
            print("HOME is unset, so Steam userdata cannot be found", file=sys.stderr)
            return 1
        users = steam_userdata_dirs(home)
        if not users:
            print("no Steam userdata folder found. Open Steam once, then re-run.", file=sys.stderr)
            return 1
        targets = [user / "config" / "shortcuts.vdf" for user in users]

    status = 0
    for vdf in targets:
        try:
            print(f"{vdf}: {install_one(vdf, exe, start_dir, args.launch_options)}")
        except (OSError, VdfError) as exc:
            print(f"{vdf}: {exc}", file=sys.stderr)
            status = 1
    return status


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
