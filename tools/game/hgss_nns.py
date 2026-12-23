"""NitroSystem's volume table: its names and the post-link check."""

from __future__ import annotations

from pathlib import Path
import re

import hgss_toolchain

# NitroSystem's volume->decibel table, _0210D750, is an alias of NitroSDK's
# SNDi_DecibelTable on the DS: lib/asm/nitro_sdk_data.s emits it as an empty
# .rodata.alias_d750 section and the DS link order places that section right
# before SND_util.o's .rodata.snd_decibel. The port's default section order
# does not: the empty symbol landed on unrelated .rodata, and NNS read pointer
# bytes as decibels (a large positive fader pinned every channel at 0 dB and
# kept the release stop from ever firing, so notes hung until the next key-on).
# Drop the empty section from the SDK data object for the port links and
# provide the table from the port object below.
NNS_VOLUME_ALIAS_SECTION = ".rodata.alias_d750"
NNS_VOLUME_SDK_SOURCE = "lib/asm/nitro_sdk_data.s"
NNS_VOLUME_PORT_SOURCE = (hgss_toolchain.PORT / "compat" / "hgss" / "src"
                          / "nns_volume_table.c")
NNS_VOLUME_SYMBOL = "_0210D750"

# 256 entries: 0..127 are SNDi_DecibelTable and 128..255 are the DS's
# .rodata.unified_01 tail that the port source reproduces. snd_player.c indexes
# the table with the fader's high byte too, and the field code parks the fader
# at NNS_VOLUME_FADER_INDEX (GF_SndHandleMoveVolume(..., 128, 15)), so that
# entry must read 0 dB, as it does on the DS.
NNS_VOLUME_TABLE_ENTRIES = 0x100
NNS_VOLUME_TABLE_SIZE = NNS_VOLUME_TABLE_ENTRIES * 2
NNS_VOLUME_FADER_INDEX = 128
ELF_LAYOUT_SECTION_RE = re.compile(
    r"\s*\[\s*\d+\]\s+\S*\s+(\S+)\s+([0-9a-fA-F]+)\s+([0-9a-fA-F]+)\s+"
    r"([0-9a-fA-F]+)\s")


def elf_bytes_at(readelf: str, binary: Path, addr: int, count: int) -> bytes | None:
    """The file bytes behind `count` loaded bytes at virtual address `addr`.

    None if no allocated, file-backed section holds the whole range.
    """
    for line in hgss_toolchain.run(
            [readelf, "-SW", str(binary)]).stdout.splitlines():
        match = ELF_LAYOUT_SECTION_RE.match(line)
        if not match:
            continue
        kind = match.group(1)
        vaddr, offset, size = (int(g, 16) for g in match.group(2, 3, 4))
        if kind == "NOBITS" or vaddr == 0:
            continue
        if not (vaddr <= addr and addr + count <= vaddr + size):
            continue
        with binary.open("rb") as handle:
            handle.seek(offset + addr - vaddr)
            data = handle.read(count)
        return data if len(data) == count else None
    return None


def check_nns_volume_table(nm: str, readelf: str, binary: Path) -> tuple[bool, str]:
    """Confirm the linked program's NNS volume table is the full 256-entry table.

    The decomp's empty .rodata.alias_d750 is removed from the SDK data object
    and hgss/compat/src/nns_volume_table.c supplies the table; a future section
    rename or an accidentally dropped app object must fail the build here
    rather than silently take the audio back to a clipped wall with hung notes.
    The field fader parks at NNS_VOLUME_FADER_INDEX, so that entry must be 0 dB:
    a short table reads whatever follows it there.
    """
    try:
        proc = hgss_toolchain.run([nm, "-S", "--defined-only", str(binary)])
    except OSError as exc:
        return False, f"can't run {nm}: {exc}"
    for line in proc.stdout.splitlines():
        parts = line.split()
        if len(parts) >= 4 and parts[-1] == NNS_VOLUME_SYMBOL:
            try:
                addr = int(parts[0], 16)
                size = int(parts[1], 16)
            except ValueError:
                break
            if size != NNS_VOLUME_TABLE_SIZE:
                return False, (f"{NNS_VOLUME_SYMBOL} is {size} bytes, "
                               f"want {NNS_VOLUME_TABLE_SIZE}")
            fader = elf_bytes_at(readelf, binary,
                                 addr + 2 * NNS_VOLUME_FADER_INDEX, 2)
            if fader is None:
                return False, (f"{NNS_VOLUME_SYMBOL}[{NNS_VOLUME_FADER_INDEX}] "
                               "is not in the file")
            value = int.from_bytes(fader, "little", signed=True)
            if value != 0:
                return False, (f"{NNS_VOLUME_SYMBOL}[{NNS_VOLUME_FADER_INDEX}] "
                               f"is {value}, want 0 (0 dB)")
            return True, (f"{NNS_VOLUME_SYMBOL} -> "
                          f"{NNS_VOLUME_PORT_SOURCE.name} ({size} bytes, "
                          f"[{NNS_VOLUME_FADER_INDEX}] = 0)")
    return False, f"{NNS_VOLUME_SYMBOL} is not defined"
