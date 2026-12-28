"""Per-build options and the compiler flags of each target.

Covers the games the tree builds, the defines and warning sets, the include
paths and the flags for the DS-side, 3DS-side and assembler stages.
"""

from __future__ import annotations

from collections.abc import Mapping
import dataclasses
import os
from pathlib import Path

import hgss_nitro as nitro
import hgss_toolchain

PORT_DEFINES = ["-DSDK_ARM9", "-DSDK_TS", "-DSDK_4M", "-DSDK_CODE_ARM",
                "-DSDK_FINALROM", "-DNNS_FINALROM", "-DSDK_PORT_3DS",
                # The DS build keeps assertions (config.mk). Several call
                # sites rely on GF_ASSERT's operand having a side effect
                # (e.g. SpriteTransfer_CreateAllCharTransferTasks builds the
                # char transfer tasks inside GF_ASSERT), so without this the
                # game links but silently skips work.
                "-DPM_KEEP_ASSERTS"]

#: The two games this tree builds. `define` is what the decomp's config.h
#: reads (HEARTGOLD/SOULSILVER); `binary` names the linked program and the
#: packaged .3dsx; `app` and `title` are the SMDH launcher names.
GAMES = {
    "heartgold": {
        "define": "HEARTGOLD",
        "binary": "pokeheartgold",
        "app": "Kohjoh Gold",
        "title": "Pokemon HeartGold for Nintendo 3DS",
    },
    "soulsilver": {
        "define": "SOULSILVER",
        "binary": "pokesoulsilver",
        "app": "Kohjoh Silver",
        "title": "Pokemon SoulSilver for Nintendo 3DS",
    },
}


@dataclasses.dataclass(frozen=True)
class BuildOptions:
    """What the command line chose for one build.

    Attributes:
        game: The GAMES entry being built.
        sanitize: Whether --sanitize asked for ASan and UBSan (host32 only).
        defines: The --define names, in command-line order.
    """

    game: Mapping[str, str]
    sanitize: bool
    defines: tuple[str, ...]


def game_defines(options: BuildOptions) -> list[str]:
    """The -D that selects this build's game in the decomp's config.h."""
    return ["-D" + options.game["define"]]


WARNINGS = ["-Wall", "-Wuninitialized", "-Wmaybe-uninitialized"]

# Kohjoh first-party 3DS code (engine/src/app, graphics, audio, storage, content,
# diagnostics). Legacy/decomp code keeps WARNINGS above; these flags are
# deliberately not mixed into the DS-ABI/game build, whose vendored headers
# and emulated compiler are outside this boundary.
FIRST_PARTY_WARNINGS = ["-Wall", "-Wextra", "-Wshadow", "-Wundef",
                        "-Wstrict-prototypes", "-Wmissing-prototypes",
                        "-Wpointer-arith", "-Wformat=2", "-Werror"]

# engine/src/runtime is first-party but must compile in the DS ABI with NitroSDK
# headers, so the C-only prototype rules stay out. The rest is useful and is
# checked separately from the decomp game objects. The NitroSDK headers use
# `u32 const` returns, which -Wextra reports as ignored qualifiers; that is a
# vendored-header exception, not a first-party finding.
RUNTIME_WARNINGS = ["-Wall", "-Wextra", "-Wshadow", "-Wundef",
                    "-Wpointer-arith", "-Wformat=2", "-Wno-ignored-qualifiers"]
SECTION_FLAGS = ["-ffunction-sections", "-fdata-sections"]
HOST_FLAGS = ["-m32", "-malign-double", "-fno-pie",
              "-Wno-pointer-to-int-cast", "-Wno-int-to-pointer-cast"]
ARM_FLAGS = ["-march=armv6k", "-mtune=mpcore", "-mfpu=vfp",
             "-mfloat-abi=hard", "-mtp=soft", "-mword-relocations", "-D__3DS__"]


def binary_name(options: BuildOptions, out: Path, target: str) -> Path:
    """The linked program's path for this game and target."""
    if target == "host32":
        return out / f"{options.game['binary']}-pc"
    return out / f"{options.game['binary']}-3ds.elf"


def port_cflags(options: BuildOptions, target: str,
                cxx: bool = False) -> list[str]:
    """The port's compiler flags (3ds_port/common.mk) for one target.

    The language standard differs for C++ (gcc rejects -std=gnu99 for C++);
    everything else is what every port object is compiled with. The C++
    game files (src/lobby) are built without exceptions and RTTI, so their
    static constructors stay ordinary .init_array entries.
    """
    if target not in ("host32", "3ds"):
        raise ValueError(f"unknown target {target!r}")
    flags = ["-std=gnu++98" if cxx else "-std=gnu99",
             "-fgnu89-inline", "-fno-strict-aliasing", "-fno-short-enums",
             "-fsigned-char", "-fwrapv",
             "-fno-aggressive-loop-optimizations",
             "-fno-delete-null-pointer-checks"]
    flags += PORT_DEFINES
    # Instrumentation build (Packet A / PICA200-INSTRUMENTATION §B): the
    # kohjoh default is OFF; HGSS_PROFILE=on compiles the PROFILE build
    # (every counter and tick probe). The OFF build: the 2D
    # renderer's per-draw tick reads (R2D_NOW) become zero and the geometry
    # diagnostics stop logging. The two builds must differ only in this
    # define; everything else (flags, commit, inputs) stays identical.
    # The same define must reach libnitro.a/libnitrosystem.a, which is why
    # tools/game/hgss_nitro.py also injects it (see its sdk_includes callers).
    if profile_mode() == "off":
        flags += ["-DHGSS_PROFILE_OFF"]
    # Automated benchmark builds only (docs/autobench.md): HGSS_BENCH=1
    # compiles the hb:ldr chainload path in hgss/game/app/main_3ds.c.
    # Normal builds never define it, so the chainloading code cannot end
    # up in a release artifact. 3DS-only: the path uses libctru/hb:ldr
    # and does not compile against the host libc.
    if target == "3ds" and os.environ.get("HGSS_BENCH") == "1":
        flags += ["-DHGSS_BENCH"]
    # Diagnostic build only: never enable texture timing in normal releases.
    if target == "3ds" and os.environ.get("HGSS_TEXTURE_PROFILE") == "1":
        flags += ["-DHGSS_TEXTURE_PROFILE=1"]
    if target == "3ds" and os.environ.get("HGSS_TEXTURE_HINT") == "1":
        flags += ["-DHGSS_TEXTURE_HINT=1"]
    if target == "3ds" and os.environ.get("HGSS_GX3D_HOTLOOP") == "1":
        flags += ["-DHGSS_GX3D_HOTLOOP=1"]
    if target == "3ds" and os.environ.get("HGSS_GX3D_INDEXED") == "1":
        flags += ["-DHGSS_GX3D_INDEXED=1"]
    if target == "3ds" and os.environ.get("HGSS_GX3D_LISTCACHE") == "1":
        flags += ["-DHGSS_GX3D_LISTCACHE=1"]
    if target == "3ds" and os.environ.get("HGSS_GX3D_STATEDEDUP") == "1":
        flags += ["-DHGSS_GX3D_STATEDEDUP=1"]
    # BG3SLOT gates NITRO_GPU_BG_SLOTS in the shared render2d header, so
    # every port object (lib and app) must see it: a split otherwise
    # corrupts the split/layer structs across the drawer call.
    if target == "3ds" and os.environ.get("HGSS_GX3D_BG3SLOT") == "1":
        flags += ["-DHGSS_GX3D_BG3SLOT=1"]
    # kohjoh diagnostic switches (--define NAME): MSYS2 Python does not see
    # variables set inline on the command line, so these are arguments.
    flags += [f"-D{d}" for d in options.defines]
    if target == "3ds" and os.environ.get("HGSS_A0_DIAG") == "1":
        flags += ["-DHGSS_A0_DIAG=1"]
    flags += game_defines(options)
    flags += WARNINGS + SECTION_FLAGS
    if cxx:
        flags += ["-fno-exceptions", "-fno-rtti"]
    flags += HOST_FLAGS if target == "host32" else ARM_FLAGS
    if options.sanitize and target == "host32":
        flags += SANITIZE_FLAGS
    else:
        # The game is 1,092 objects and used to carry no -O at all, so GCC's
        # default (-O0) applied to all of them: no inlining, no frame-pointer
        # elision, no IPA. Measured on devkitARM 16.1.0, -O2 shrinks the game's
        # .text from 8,146,868 to 4,512,808 B (-44.6%) and the packaged .3dsx
        # from 9,403,804 to 5,762,900 B -- and on an Old 3DS that freed memory
        # comes straight out of the 64 MiB process budget and grows the linear
        # heap, which is the resource the compositor is short of. -O3 and -Os
        # were measured too: O3 is +17% over O2 for no measured gain, Os only
        # saves a further 0.61 MB and slows hot code. Keep the sanitizer build
        # where it was (the replay wants its debug info and its -O0 behaviour).
        #
        # -fno-ipa-icf: -O2 merges functions that compile to identical bodies,
        # which changes function-pointer identity. This port passes functions
        # around constantly (IRQ table entries, HBlank tasks, SysTask
        # callbacks), so two byte-identical callbacks becoming one is not
        # something the game's code can be assumed to survive. It costs well
        # under 1% of code size.
        flags += ["-O2", "-fno-ipa-icf"]
    return flags


# --sanitize: instrument the game and app objects (and the link) for the
# Phase 4 replay. The vendored archives are built normally; ASan still
# interposes malloc and checks the game's accesses into them.
SANITIZE_FLAGS = ["-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-g"]


def hgss_includes(root: Path, sdk: Path, gen: Path) -> list[str]:
    """Include paths for game sources.

    tools/game/hgss_nitro.py's list (nitro_port + HGSS's flat SDK headers) plus
    the game's own include directory, its library headers, the generated
    naix/msg headers under files/, and the generated overlay-id header.
    """
    nitro_dir = hgss_toolchain.ENGINE / "compat" / "nitro"
    return nitro.sdk_includes(root, sdk, nitro_dir, gen) + [
        f"-I{hgss_toolchain.ENGINE / 'compat' / 'pak' / 'include'}",
        # After the system headers: HGSS's lib/include has the game's own
        # <dwc/...> and other library headers, but also Metrowerks
        # stdarg.h/stddef.h/string.h. -idirafter lets the real system headers
        # win while still finding the game's library headers.
        "-idirafter", f"{root}/lib/include",
        f"-I{root}/files",
        f"-I{root}/files/msgdata",
        f"-I{gen}",
    ]


def include_flags(root: Path, out: Path) -> list[str]:
    """Include paths for a real build (creates the SDK shim's symlinks)."""
    sdk, _ = nitro.make_shim(root)
    return hgss_includes(root, sdk, out / "gen")


def ctr_cflags(options: BuildOptions, out: Path) -> list[str]:
    # These objects are the vendored pndse engine, not kohjoh's own sources.
    # The 11e6fd53 pin declares kj_input_clear and kj_crash_uninstall at
    # their call sites rather than in a shared header (crash.h is shared with
    # host tools that have no libctru), which trips -Werror=missing-prototypes
    # here. Keep the warning, do not let it fail a clean sync build.
    return ["-std=gnu11", "-O2", "-fno-ipa-icf", "-g", *FIRST_PARTY_WARNINGS, *SECTION_FLAGS,
            "-Wno-unused-function", "-Wno-error=missing-prototypes",
            *ARM_FLAGS, *game_defines(options),
            *(["-DHGSS_PROFILE_OFF"] if profile_mode() == "off" else []),
            *[f"-D{d}" for d in options.defines],
            # libctru/citro3d are vendor headers: keep them outside the
            # first-party warning boundary instead of editing them.
            "-isystem", f"{hgss_toolchain.devkitpro() / 'libctru' / 'include'}",
            f"-I{hgss_toolchain.ENGINE}",
            f"-I{hgss_toolchain.ENGINE / 'runtime'}", f"-I{out / 'gen'}"]


def asm_flags(options: BuildOptions, target: str, root: Path,
              out: Path) -> list[str]:
    """Flags for the assembler stage: the target machine plus every include,
    but no C-only -std/-f flags (s_to_gas passes them to the preprocessor,
    which rejects some of them for assembler input)."""
    machine = list(HOST_FLAGS) if target == "host32" else list(ARM_FLAGS)
    return (machine + PORT_DEFINES + game_defines(options)
            + include_flags(root, out))


def profile_mode() -> str:
    """The instrumentation mode compiled into the archives (see hgss_nitro)."""
    # kohjoh: OFF unless asked for. The PROFILE probes are svcGetSystemTick
    # calls (several hundred per frame in the H-blank walk alone), and every
    # normal build used to carry them (o3ds-log-0 was such a build).
    return "profile" if os.environ.get("HGSS_PROFILE") == "on" else "off"
