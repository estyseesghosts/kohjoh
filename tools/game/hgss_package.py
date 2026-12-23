"""Packages a linked 3DS ELF as a .3dsx and checks that it will load."""

from __future__ import annotations

from pathlib import Path
import struct
import subprocess

import hgss_target
import hgss_toolchain


def three_dsx_command(tool: Path, elf: Path, dsx: Path,
                      smdh: Path | None = None) -> list[str]:
    """The 3dsxtool invocation: a Homebrew Launcher program from the ELF.

    The SMDH is optional; when present, 3dsxtool takes it as the third
    argument. The checked-in icon is a generic placeholder (no cart art);
    the cart-derived icon and banner are generated locally in Phase 5."""
    command = [str(tool), str(elf), str(dsx)]
    if smdh is not None:
        command.append(f"--smdh={smdh}")
    return command


def smdh_names(options: hgss_target.BuildOptions,
               build_id: str | None = None) -> tuple[str, str, str]:
    """Short, unique Homebrew Launcher names: (short, long, publisher).

    Every build shows its commit + experiment flags in the launcher, so two
    different .3dsx files never look identical there. Without a build id this
    is the old generic triple. With one the entry reads, e.g.
    "SS-9930261-dirty-a0diag" / "gxhot gxidx listcache statededup" /
    "SS-9930261-dirty": game + commit + dirty + A0 in the title, the exact
    geometry flag names in the description, game + commit as publisher.

    Lengths are load-bearing, not cosmetic: smdhtool lays each language out
    as short[64] + long[128] + publisher[64] UTF-16 units and copies without
    truncation, so anything past 63/127/63 units overflows into the next
    language's title and garbles every entry (seen on hardware with 72-char
    titles). The caps below keep a spare unit for the NUL.
    """
    if not build_id:
        return (options.game["app"], options.game["title"], options.game["app"])
    game = "SS" if options.game["binary"] == "pokesoulsilver" else "HG"
    # The tag is "{shortsha}[-dirty][-texprof][-texhint][-palhash][-gxhot]
    # [-gxidx][-listcache][-statededup][-fusehash][-lazy][-slot3][-a0diag]"
    # (experiment_build_id below): the SHA is first and never contains
    # a dash.
    short_sha = build_id.split("-")[0]
    rest = build_id[len(short_sha):]
    base = short_sha + ("-dirty" if rest.startswith("-dirty") else "")
    flags = [part for part in ("gxhot", "gxidx", "listcache", "statededup",
                               "fusehash", "lazy", "slot3", "adpcm", "a0diag",
                               "profoff")
             if f"-{part}" in rest]
    title = f"{game}-{build_id}"
    long = " ".join(flags)
    publisher = f"{game}-{base}"
    return (title[:63], long[:127], publisher[:63])


def make_smdh(options: hgss_target.BuildOptions, binary: Path,
              build_id: str | None = None) -> Path | None:
    """Build an SMDH beside the ELF, or None if the tool is absent.

    build_id is the experiment_build_id() tag (short SHA + -dirty +
    experiment suffixes); it goes into the SMDH short/long/publisher names
    so the Homebrew Launcher shows a unique entry per build. None keeps the
    old generic names (host-tool callers and tests).
    """
    tool = hgss_toolchain.devkit_tool("tools", "bin", "smdhtool")
    icon = (hgss_toolchain.REPO / "hgss" / "game" / "assets"
            / "placeholder-icon.png")
    smdh = binary.with_suffix(".smdh")
    if not tool.is_file() or not icon.is_file():
        return None
    short, long, publisher = smdh_names(options, build_id)
    proc = subprocess.run([str(tool), "--create", short,
                           long, publisher,
                           str(icon), str(smdh)],
                          capture_output=True, text=True)
    if proc.returncode != 0 or not smdh.is_file():
        return None
    return smdh


class ThreeDsxError(RuntimeError):
    """The packaged .3dsx would be rejected by the console's loader."""


def validate_3dsx(path: Path) -> list[str]:
    """Problems a 3DS loader meets relocating this .3dsx; [] when it is sound.

    Raises ValueError when the file is not a .3dsx at all (truncated or foreign
    output is a packaging bug, not a clean result).

    Why this exists: 3dsxtool decides a word is an absolute pointer because its
    value is at least the image base (0x00100000). A word that is really
    "symbol - 0x06800000" -- what GCC makes of
    NitroPort_LcdcVram + (address - 0x06800000) -- is therefore packed as a
    pointer about 4 GB below the image, and the console's Loader aborts while
    relocating it (Luma: undefined instruction in process "loader"). The
    vendored 3dsxdump refuses the same file; this reproduces its checks. They
    must run before an artifact reaches a card: the whole PC build and every
    host test pass with the bad word in place.
    """
    data = Path(path).read_bytes()
    if len(data) < 0x20 or data[:4] != b"3DSX":
        raise ValueError("not a 3dsx (bad or missing magic)")
    header_size, reloc_hdr_size = struct.unpack_from("<HH", data, 4)
    code, rodata, data_size, bss = struct.unpack_from("<IIII", data, 0x10)
    if header_size < 0x20 or reloc_hdr_size < 8 or reloc_hdr_size % 4:
        raise ValueError(
            f"implausible header (header {header_size:#x}, relocs {reloc_hdr_size:#x})")
    if data_size < bss:
        raise ValueError("data segment smaller than its bss")
    tables = reloc_hdr_size // 4
    stored = (code, rodata, data_size - bss)
    segment_off = header_size + 3 * reloc_hdr_size
    if segment_off + sum(stored) > len(data):
        raise ValueError("truncated segments")
    sizes = [(code + 0xFFF) & ~0xFFF, (rodata + 0xFFF) & ~0xFFF,
             (data_size + 0xFFF) & ~0xFFF]
    counts = [struct.unpack_from(f"<{tables}I", data, header_size + 8 * i)
              for i in range(3)]
    bases = [0x00100000, 0x00100000 + sizes[0],
             0x00100000 + sizes[0] + sizes[1]]

    cursor = segment_off + sum(stored)
    problems: list[str] = []
    start = 0
    for index in range(3):
        words = bytearray(data[segment_off + start:segment_off + start + stored[index]])
        words += bytes(sizes[index] - len(words))
        start += stored[index]
        limit = sizes[index] // 4
        for table in range(2):
            position = 0
            for _ in range(counts[index][table]):
                if cursor + 4 > len(data):
                    raise ValueError("truncated relocation table")
                skip, patch = struct.unpack_from("<HH", data, cursor)
                cursor += 4
                position += skip
                for _ in range(patch):
                    if position >= limit:
                        break
                    value = struct.unpack_from("<I", words, position * 4)[0]
                    where = (f"segment {index} word {position:#x} "
                             f"(address {bases[index] + position * 4:#010x})")
                    if table == 0 and value >> 28:
                        problems.append(f"{where} is marked absolute but holds "
                                        f"{value:#010x} (outside the image)")
                    elif table == 1 and (value >> 28) > 1:
                        problems.append(f"{where} is marked relative but holds "
                                        f"{value:#010x}")
                    position += 1
    return problems


def package_three_dsx(options: hgss_target.BuildOptions, binary: Path,
                      target: str, build_id: str | None = None
                      ) -> Path | None:
    """Package a linked 3DS ELF as a .3dsx next to it, or do nothing.

    Packaging is deliberately after the link: a static link with zero
    unresolved symbols is the Phase 2 bar, and the .3dsx is the runnable
    artifact for the Homebrew Launcher. A missing 3dsxtool is reported, not
    fatal (the ELF is already the proof of the link). build_id (the
    experiment tag) goes into the SMDH names so the launcher entry is
    unique per build; None keeps the old generic names.
    """
    if target != "3ds":
        return None
    tool = hgss_toolchain.devkit_tool("tools", "bin", "3dsxtool")
    dsx = binary.with_name(binary.name.replace("-3ds.elf", "").replace(".elf", "")
                           + ".3dsx")
    if not tool.is_file():
        print(f"   note: {tool} not found; leaving {binary.name} unpackaged")
        return None
    smdh = make_smdh(options, binary, build_id)
    proc = subprocess.run(three_dsx_command(tool, binary, dsx, smdh),
                          capture_output=True, text=True)
    if proc.returncode != 0:
        print(f"   note: 3dsxtool failed: {(proc.stderr or proc.stdout).strip()}")
        return None
    print(f"   packaged {dsx} ({dsx.stat().st_size} bytes)")
    try:
        problems = validate_3dsx(dsx)
    except ValueError as exc:
        print(f"   error: {dsx.name} is not a usable .3dsx: {exc}")
        raise ThreeDsxError(str(exc)) from exc
    if problems:
        print(f"   error: {dsx.name} would be rejected by the console's loader "
              f"({len(problems)} problem{'s' if len(problems) != 1 else ''}):")
        for problem in problems[:5]:
            print(f"     {problem}")
        print("     the loader aborts on this; fix the relocation, not the .3dsx")
        raise ThreeDsxError(problems[0])
    return dsx
