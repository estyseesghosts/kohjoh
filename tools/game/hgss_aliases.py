"""The decomp's .alias-map.json stage, adapted to GCC's sections."""

from __future__ import annotations

import json
import os
from pathlib import Path
import re
import shutil
import sys

import hgss_nitro as nitro
import hgss_toolchain

ALIAS_MAP_SUFFIX = ".alias-map.json"

# cpp_runtime.c defines these two destructors itself. The decomp's maps alias
# them to the C destroy routines at offset 0, which is the same operation, but
# the map also pins MWCC's function size (80/160 bytes) and GCC's code for the
# destroy routines is larger, so object_aliases.py's owner check rejects the
# entry. Skip exactly these aliases; every other map entry still runs.
PORT_PROVIDED_ALIASES = frozenset({"_ZN5BytesD1Ev", "_ZN5DequeD1Ev"})


def alias_map_path(src: Path) -> Path:
    """The `.alias-map.json` beside a source (`foo.c` -> `foo.alias-map.json`).

    The decomp's common.mk runs tools/object_aliases.py after compiling any
    source whose sibling map exists. The maps add labels inside one BSS object
    (the five gPokewalkerIr* aliases) and interior FUNC entry points (the lobby
    destructors, which MWCC emits but GCC does not). This is a build stage, not
    missing code: do not hand-write those symbols.
    """
    return src.with_suffix(ALIAS_MAP_SUFFIX)


def object_alias_command(root: Path, obj: Path, alias_map: Path) -> list[str]:
    """The decomp's object_aliases.py invocation for one compiled object.

    The script lives in the --root checkout (it is part of the decompilation,
    not this repo) and rewrites `obj` in place, verifying each owner size and
    every alias offset against the ELF symbol table.
    """
    return [sys.executable, str(root / "tools" / "object_aliases.py"),
            str(obj), str(alias_map)]


def alias_tool_dir(out: Path) -> Path:
    """Private directory holding the aliasing tools' expected names."""
    return out / "gen" / "alias-tools"


def alias_tool_environment(out: Path, tools: dict[str, str]) -> dict[str, str]:
    """An environment whose PATH resolves arm-none-eabi-{objcopy,readelf}.

    object_aliases.py looks those two names up on PATH, and it needs the
    object's own tools: arm-none-eabi-objcopy cannot read an x86 ELF (it
    rejects the format), while the host objcopy/readelf read both. Create
    symlinks under the names the script asks for, pointing at this target's
    objcopy and readelf, and prepend them to PATH. Called once before the
    compile pools start, so the symlinks are never rewritten concurrently.
    """
    directory = alias_tool_dir(out)
    directory.mkdir(parents=True, exist_ok=True)
    for name, tool in (("arm-none-eabi-objcopy", tools["objcopy"]),
                       ("arm-none-eabi-readelf", tools["readelf"])):
        link = directory / name
        target = shutil.which(tool) or tool
        if link.is_symlink() or link.exists():
            link.unlink()
        nitro.create_link(link, target)
    env = dict(os.environ)
    env["PATH"] = str(directory) + os.pathsep + env.get("PATH", "")
    return env


def load_alias_configs(alias_map: Path) -> list[dict]:
    """The map's owner/alias configs (a map is one object or a JSON list)."""
    loaded = json.loads(alias_map.read_text(encoding="utf-8"))
    return list(loaded) if isinstance(loaded, list) else [loaded]


def defined_symbol_size(nm: str, obj: Path, name: str) -> int | None:
    """The ELF size of one global defined symbol, or None if absent."""
    proc = hgss_toolchain.run([nm, "-S", "-g", "--defined-only", str(obj)])
    for line in proc.stdout.splitlines():
        parts = line.split()
        if len(parts) == 4 and parts[3] == name:
            try:
                return int(parts[1], 16)
            except ValueError:
                return None
    return None


READELF_SYMBOL_RE = re.compile(
    r"\s*\d+:\s+([0-9a-fA-F]+)\s+(\d+)\s+(\S+)\s+(\S+)\s+\S+\s+(\S+)\s+(\S+)$")
READELF_SECTION_RE = re.compile(r"\s*\[\s*(\d+)\]\s+(\S+)")


def symbol_section(readelf: str, obj: Path, name: str
                   ) -> tuple[str, int, int] | None:
    """(section name, section-relative offset, size) of one defined symbol.

    The harness compiles with -ffunction-sections/-fdata-sections, so a symbol
    the decomp's map expect in plain `.text`/`.bss` actually lives in
    `.text.<name>`/`.bss.<name>` at offset 0. The alias map has to be
    translated to that layout before object_aliases.py can add labels inside
    the owner (see prepared_alias_map).
    """
    sections = {}
    for line in hgss_toolchain.run(
            [readelf, "-SW", str(obj)]).stdout.splitlines():
        match = READELF_SECTION_RE.match(line)
        if match:
            sections[match.group(1)] = match.group(2)
    for line in hgss_toolchain.run(
            [readelf, "-sW", str(obj)]).stdout.splitlines():
        match = READELF_SYMBOL_RE.match(line)
        if not match:
            continue
        value, size, symbol_type, binding, ndx, symbol = match.groups()
        if symbol != name:
            continue
        if not ndx.isdigit():
            return None
        section = sections.get(ndx)
        if section is None:
            return None
        return section, int(value, 16), int(size)
    return None


def prepared_alias_map(obj: Path, alias_map: Path, out: Path,
                       nm: str, readelf: str) -> Path | None:
    """The map to hand to object_aliases.py, or None when it has nothing to add.

    Three compiler-independent adjustments, all documented and all visible in
    the object afterwards:

    - Entries whose alias cpp_runtime.c already defines are dropped (see
      PORT_PROVIDED_ALIASES).
    - The owner's real section and offset come from the compiled object. With
      -fdata-sections/-ffunction-sections the owner sits in `.bss.<name>` /
      `.text.<name>` at offset 0, while the map names the DS's single `.bss` /
      `.text` and section-relative offsets. The map is rewritten with the real
      section, the real owner offset, and alias offsets shifted by the same
      delta: the labels stay at the same distance inside the same object.
    - A FUNC owner's `size` is MWCC's code size; GCC's code is a different
      length, so it is replaced with the compiled size. OBJECT (BSS) sizes are
      never adjusted: their layout must match the DS, so a mismatch stays
      visible as the tool's owner error.

    Returns the original map when nothing changed and no entry was dropped;
    otherwise a private copy under --out.
    """
    configs = load_alias_configs(alias_map)
    kept: list[dict] = []
    changed = False
    for config in configs:
        aliases = config.get("aliases", [])
        names = {alias["name"] for alias in aliases}
        if names and names <= PORT_PROVIDED_ALIASES:
            changed = True
            continue
        if names & PORT_PROVIDED_ALIASES:
            raise ValueError(f"{alias_map}: an owner mixes cpp_runtime-provided "
                             f"and aliased names: {sorted(names)}")
        owner = config.get("owner", {})
        compiled = symbol_section(readelf, obj, owner["name"])
        if compiled is not None:
            section, actual_offset, actual_size = compiled
            pinned_offset = owner.get("offset", 0)
            pinned_offset = (int(pinned_offset, 0) if isinstance(pinned_offset, str)
                             else pinned_offset)
            delta = actual_offset - pinned_offset
            pinned_section = config.get("section")
            config = dict(config)
            config["section"] = section
            config["owner"] = dict(owner, offset=actual_offset)
            if section != pinned_section or delta != 0:
                changed = True
            if owner.get("type") == "FUNC":
                pinned = (int(owner["size"], 0) if isinstance(owner["size"], str)
                          else owner["size"])
                if actual_size != pinned:
                    config["owner"]["size"] = actual_size
                    changed = True
            config["aliases"] = [
                dict(alias, offset=(int(alias["offset"], 0)
                                    if isinstance(alias["offset"], str)
                                    else alias["offset"]) + delta)
                for alias in aliases]
            if delta != 0:
                changed = True
        kept.append(config)
    if not kept:
        return None
    if not changed:
        return alias_map
    target = out / "gen" / "alias-maps" / (obj.relative_to(out / "obj").as_posix() + ".json")
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(json.dumps(kept, indent=2) + "\n", encoding="utf-8")
    return target


def apply_object_aliases(root: Path, src: Path, obj: Path,
                         env: dict[str, str] | None, nm: str | None = None,
                         readelf: str | None = None,
                         out: Path | None = None) -> tuple[bool, str]:
    """Run the alias stage for one object if its source has a sibling map.

    Returns (ok, output). A missing map is not a failure; a tool error is.
    """
    alias_map = alias_map_path(src)
    if not alias_map.is_file():
        return True, ""
    prepared = alias_map
    if nm is not None and readelf is not None and out is not None:
        prepared = prepared_alias_map(obj, alias_map, out, nm, readelf)
        if prepared is None:
            return True, ""
    proc = hgss_toolchain.run(object_alias_command(root, obj, prepared),
                              env=env)
    return proc.returncode == 0, proc.stdout + proc.stderr
