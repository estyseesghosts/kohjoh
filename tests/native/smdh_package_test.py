#!/usr/bin/env python3
"""Host check of kohjoh's release SMDH naming, icons and icon encoding.

Runs the real tools/game/hgss_package.py and tools/game/hgss_target.py. When
smdhtool is available (devkitPro on PATH or the devkitARM container), it also
builds both SMDHs and parses them with verify_3dsx_smdh.parse_smdh. If the
tool is absent the generation step reports NOT RUN rather than a false pass.

Run from the repository root: python3 tests/native/smdh_package_test.py
"""

from __future__ import annotations

import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "game"))
import hgss_package  # noqa: E402
import hgss_target  # noqa: E402
from verify_3dsx_smdh import parse_smdh  # noqa: E402

CONTAINER = "docker.io/devkitpro/devkitarm:latest"
EXPECT = {
    "heartgold": ("Kohjoh Gold", "Pokemon HeartGold for Nintendo 3DS"),
    "soulsilver": ("Kohjoh Silver", "Pokemon SoulSilver for Nintendo 3DS"),
}


def png_size(path: Path) -> tuple[int, int]:
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"{path}: not a PNG")
    return struct.unpack_from(">II", data, 16)


def check_names_and_icons() -> None:
    for key, (short, long) in EXPECT.items():
        options = hgss_target.BuildOptions(game=hgss_target.GAMES[key],
                                           sanitize=False, defines=())
        got = hgss_package.smdh_names(options)
        assert got == (short, long, "kohjoh"), got
        tagged = hgss_package.smdh_names(options, "abc1234-dirty-a0diag")
        assert tagged[0] == short, tagged
        assert tagged[1].startswith(long + " (abc1234-dirty-a0diag)"), tagged
        assert tagged[2] == "kohjoh", tagged
        assert len(tagged[0]) < 64 and len(tagged[2]) < 64
        assert len(tagged[1]) < 128
        icon, small = hgss_package.release_icons(options)
        assert png_size(icon) == (48, 48), icon
        assert png_size(small) == (24, 24), small
        print(f"PASS {key}: names and 48x48/24x24 icons")


def smdhtool_container(scratch: Path, name: str, long: str, publisher: str,
                       icon: Path, small: Path, out: Path) -> bool:
    if shutil.which("podman") is None:
        return False
    work = scratch / "work"
    work.mkdir(exist_ok=True)
    for src in (icon, small):
        (work / src.name).write_bytes(src.read_bytes())
    cmd = ["podman", "run", "--rm", "--security-opt", "label=disable",
           "-v", f"{work}:/work", "-w", "/work", CONTAINER, "bash", "-lc",
           ". /opt/devkitpro/devkitarm.sh && "
           f"smdhtool --create '{name}' '{long}' '{publisher}' "
           f"{icon.name} out.smdh {small.name}"]
    proc = subprocess.run(cmd, capture_output=True, text=True)
    if proc.returncode != 0 or not (work / "out.smdh").is_file():
        raise RuntimeError(f"smdhtool in container failed: {proc.stderr or proc.stdout}")
    out.write_bytes((work / "out.smdh").read_bytes())
    return True


def smdhtool_local(name: str, long: str, publisher: str,
                   icon: Path, small: Path, out: Path) -> bool:
    tool = hgss_package.hgss_toolchain.devkit_tool("tools", "bin", "smdhtool")
    if not tool.is_file():
        return False
    proc = subprocess.run([str(tool), "--create", name, long, publisher,
                           str(icon), str(out), str(small)],
                          capture_output=True, text=True)
    if proc.returncode != 0 or not out.is_file():
        raise RuntimeError(f"smdhtool failed: {proc.stderr or proc.stdout}")
    return True


def check_smdh_encoding() -> None:
    scratch = Path.home() / "scratch"
    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="kohjoh-k4-smdh-", dir=scratch) as tmp:
        tmp_path = Path(tmp)
        available = False
        for key, (short, long) in EXPECT.items():
            options = hgss_target.BuildOptions(game=hgss_target.GAMES[key],
                                               sanitize=False, defines=())
            icon, small = hgss_package.release_icons(options)
            out = tmp_path / f"{key}.smdh"
            made = smdhtool_local(short, long, "kohjoh", icon, small, out)
            if not made:
                made = smdhtool_container(tmp_path, short, long, "kohjoh", icon, small, out)
            if not made:
                continue
            available = True
            smdh = parse_smdh(out.read_bytes())
            assert smdh["short"] == short, smdh["short"]
            assert smdh["long"] == long, smdh["long"]
            assert smdh["publisher"] == "kohjoh", smdh["publisher"]
            words = struct.unpack("<2304H", smdh["icon"])
            assert len(set(words)) >= 8, "icon is blank"
            print(f"PASS {key}: SMDH titles, publisher and 48x48 RGB565 icon")
        if not available:
            print("NOT RUN smdhtool generation (tooling absent)")


def main() -> None:
    check_names_and_icons()
    check_smdh_encoding()
    print("smdh_package_test: PASS")


if __name__ == "__main__":
    main()
