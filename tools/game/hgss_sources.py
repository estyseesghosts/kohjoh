"""Which sources are compiled and which of their objects are linked."""

from __future__ import annotations

from pathlib import Path

import hgss_toolchain

# The libraries the game's own build compiles from lib/ but the port's
# libnitro.a/libnitrosystem.a do not contain: NitroCrypto (lib/src) and the
# syscall helpers (lib/syscall/src). Everything else under lib/ is either in
# one of those archives, replaced by newlib (MSL_C) or stubbed
# (NitroDWC/NitroWiFi/libCPS/libVCT/dsprot).
GAME_LIB_PREFIXES = ("lib/src/", "lib/syscall/src/")

# Port-replaced or stubbed SDK trees, and MSL_C, must not be compiled a
# second time next to the archives.
SKIP_LIB_PREFIXES = ("lib/NitroSDK/", "lib/NitroSystem/", "lib/MSL_C/",
                     "lib/NitroDWC/", "lib/NitroWiFi/", "lib/libCPS/",
                     "lib/libVCT/", "lib/dsprot/")

# Objects that must not be linked into the single host/3DS program:
# Metrowerks' C library data (the host libc/newlib owns errno, ctype, ...),
# the stubbed Wi-Fi/DWC/CPS/VCT/dsprot libraries, and MSL's C++ runtime data
# (3ds_port/nitro's port_misc.c owns the destructor chain). They are still
# assembled/compiled, so the conversion is checked; the missing symbols they
# would provide show up in the link's unresolved list.
LINK_EXCLUDED_PREFIXES = ("lib/MSL_C/", "lib/NitroDWC/", "lib/NitroWiFi/",
                          "lib/libCPS/", "lib/libVCT/", "lib/dsprot/",
                          "lib/asm/msl_")

# Pure-data objects from a stubbed library that the game's own link needs:
# the lobby chat protocol tables, the wifi_setup screens/keypad tables and
# their bss. Every lib/NitroDWC/asm object is data (no T symbols); the DWC
# functions themselves live in lib/NitroDWC/src and remain stubbed, so only
# the asm data objects are allowed through the NitroDWC exclusion.
LINK_DATA_EXCEPTION_PREFIXES = ("lib/NitroDWC/asm/",)

# ...except the DWC-internal libc state: these reference MSL/glibc's errno
# as an ordinary symbol, which clashes with glibc's TLS definition at link
# time. Every DWC function is stubbed, so nothing in the game reads them.
LINK_DATA_EXCLUDED = ("lib/NitroDWC/asm/dwc_gamespy_bss.o",
                      "lib/NitroDWC/asm/dwc_lib_bss.o",
                      "lib/NitroDWC/asm/dwc_lib_data.o",
                      "lib/NitroDWC/asm/dwc_lib_rodata.o")


def select_sources(data: dict) -> dict[str, list[str]]:
    """C, C++ and asm sources this harness compiles, from game_sources data.

    C/C++: every game source under src/ (the original common.mk lists them
    all), plus the game's own lib/ sources that neither libnitro.a nor
    libnitrosystem.a provides (NitroCrypto and syscall). SDK sources are not
    compiled here: the archives own them, and compiling them twice would
    duplicate every symbol at link time.
    """
    c = list(data["c_sources"])
    cpp = list(data["cpp_sources"])
    for rel in data["port_lib_sources"]:
        if rel.startswith(GAME_LIB_PREFIXES) and not rel.startswith(SKIP_LIB_PREFIXES):
            if rel.endswith(".cpp"):
                cpp.append(rel)
            else:
                c.append(rel)
    return {"c": sorted(set(c)), "cpp": sorted(set(cpp)),
            "asm": sorted(set(data["asm_sources"]))}


def app_sources(target: str) -> list[Path]:
    """kohjoh's DS-side objects: compiled with the game's flags and NitroSDK
    headers (4-byte enums). They are the bridge between the original game and
    the 3DS runtime; they never include libctru (see ctr_sources)."""
    if target not in ("host32", "3ds"):
        raise ValueError(f"unknown target {target!r}")
    compat = hgss_toolchain.ENGINE / "compat"
    sources = [compat / "stubs" / "cpp_runtime.c",
               hgss_toolchain.PORT / "compat" / "hgss" / "src"
               / "msl_runtime.c",
               hgss_toolchain.PORT / "compat" / "hgss" / "src"
               / "nns_volume_table.c",
               compat / "stubs" / "wm_stubs.c",
               compat / "stubs" / "dsprot_stubs.c",
               compat / "stubs" / "mb_stubs.c"]
    sources += sorted([*(hgss_toolchain.ENGINE / "runtime").glob("*.c"),
                       *(hgss_toolchain.PORT / "game").glob("*.c")],
                      key=lambda p: p.name)
    return sources


#: 3DS-side directories: compiled with libctru's ABI (short enums), never
#: with NitroSDK headers. They talk to the game only through
#: engine/src/runtime/kj_bridge.h (fixed-width C types only).
CTR_SOURCE_DIRS = ("app", "cheats", "graphics", "audio", "storage", "content", "diagnostics")


def ctr_sources() -> list[Path]:
    out: list[Path] = []
    for d in CTR_SOURCE_DIRS:
        out += sorted((hgss_toolchain.ENGINE / d).rglob("*.c"))
    return out


def object_path(out: Path, rel: str) -> Path:
    """out/obj/<checkout-relative path with .o> (main.lsf's object spelling)."""
    return out / "obj" / Path(rel).with_suffix(".o")


def lsf_object_set(data: dict) -> set[str]:
    """The object paths main.lsf links (Static, Autoloads, every overlay).

    src/text_0205B4EC.c is compiled by the original build's wildcard but is
    in no block; linking it would duplicate dialog_box.c's functions.
    """
    return {entry["object"] for block in data["overlay_map"]
            for entry in block["objects"]}


def link_objects(objects: list[Path], data: dict, out: Path) -> list[Path]:
    """The objects the link gets, in link order.

    Only main.lsf's objects (the original build's linked set) and only the
    libraries the port provides itself: Metrowerks' C library data (errno,
    ctype, printf tables) would clash with the host libc/newlib, and the
    stubbed Wi-Fi/DWC/CPS/VCT/dsprot libraries are replaced by
    hgss/game/stubs. The excluded objects are still built, so the conversion
    is checked and the symbols they would provide appear as unresolved.
    """
    allowed = lsf_object_set(data)
    result = []
    for obj in objects:
        rel = obj.relative_to(out / "obj").as_posix()
        if rel not in allowed:
            continue
        if any(rel.startswith(prefix) for prefix in LINK_DATA_EXCEPTION_PREFIXES) \
                and rel not in LINK_DATA_EXCLUDED:
            result.append(obj)
            continue
        if any(rel.startswith(prefix) for prefix in LINK_EXCLUDED_PREFIXES):
            continue
        result.append(obj)
    return result
