#!/usr/bin/env python3
"""Build the HeartGold/SoulSilver game sources with GCC, then try to link.

Usage (inside the dev container, after tools/game/bootstrap.py):

    python3 tools/game/hgss_game.py --target host32 --keep-going --out /work/out/game1
    python3 tools/game/hgss_game.py --target 3ds    --keep-going --out /work/out/game1
    python3 tools/game/hgss_game.py --game soulsilver --target 3ds --out /work/out/ss

`--game` selects the decomp's HEARTGOLD (the default) or SOULSILVER define and
names the program accordingly (pokeheartgold-3ds.elf vs pokesoulsilver-3ds.elf;
the packaged .3dsx drops the -3ds). Each variant needs its own --out directory:
the game objects differ, and both programs must not share an object tree.

This is the Phase 2 harness: it compiles the game as the port compiles the
SDK, builds the port's libnitro/libnitrosystem, generates the overlay table
and the Wi-Fi stand-ins, and links pokeheartgold-pc/pokesoulsilver-pc
(host32) or pokeheartgold-3ds.elf/pokesoulsilver-3ds.elf (3ds, through the
libctru/citro3d shell in hgss/game/app/main_3ds.c).

The source lists come from tools/game_sources.py (game src/ C/C++ and the
ARM9 .s data), the overlay ids and table from tools/game/game_overlays.py, the
generated .naix/msg/fx headers from tools/prepare_game_headers.py, and the
SDK libraries from tools/game/hgss_nitro.py. The stages themselves live in
the other tools/game/hgss_*.py modules; this one parses the command line
and runs them in order. Nothing in the build writes outside --out and the
generated headers under build/upstream (the decomp's build does the same).

Not every source compiles under GCC yet; --keep-going compiles what it can,
prints the error count per file, then links the objects that were produced
and prints the unresolved symbols. That list is the work queue for the next
slice. The link targets are deliberately named -pc/-3ds.elf, not .3dsx:
packaging (3dsxtool, the SMDH) is Phase 5. Exit status is 0 only when every
object compiled and the link succeeded; 1 means the run reached the link but
there were errors (the useful case).
"""

from __future__ import annotations

import argparse
import datetime
import os
from pathlib import Path
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import game_sources as gs  # noqa: E402
import hgss_aliases  # noqa: E402
import hgss_assets  # noqa: E402
import hgss_buildinfo  # noqa: E402
import hgss_compile  # noqa: E402
import hgss_generate  # noqa: E402
import check_hot_order as hgss_hot_order  # noqa: E402
import hgss_libraries  # noqa: E402
import hgss_link  # noqa: E402
import hgss_nns  # noqa: E402
import hgss_package  # noqa: E402
import hgss_pak  # noqa: E402
import hgss_sources  # noqa: E402
import hgss_target  # noqa: E402
import hgss_toolchain  # noqa: E402

DEFAULT_ROOT = hgss_toolchain.REPO / "build" / "upstream"


def build_lock(out: Path):
    """Refuse to run two builds against one --out tree (issue #12).

    Two concurrent builds mix object layouts (a shared header change
    compiles some objects with the old struct, some with the new) and link
    a binary whose halves disagree; it usually still boots, so the only
    symptom is measurement fiction. The lock is per --out tree; a stale
    file whose PID is gone is removed."""
    import atexit

    lock = out / ".build.lock"
    if lock.is_file():
        try:
            pid = int(lock.read_text().strip() or 0)
        except ValueError:
            pid = 0
        if pid and pid != os.getpid():
            alive = False
            try:
                os.kill(pid, 0)
                alive = True
            except OSError:
                pass
            if alive:
                raise SystemExit(
                    f"hgss_game: a build is already running on {out} "
                    f"(pid {pid}); wait for it or remove {lock}")
        print(f"hgss_game: removing a stale build lock (pid {pid})", file=sys.stderr)
    lock.write_text(str(os.getpid()))

    def release():
        try:
            if lock.read_text().strip() == str(os.getpid()):
                lock.unlink()
        except OSError:
            pass

    atexit.register(release)
    return release


def print_freshness_stamp(out: Path) -> None:
    """Print the newest object and the newest port header (issue #12).

    Comparing these two timestamps is what diagnosed the mixed-layout
    incident: kj_frame.o was older than the header edit while renderer.o
    was newer, and the numbers were fiction. A measurement that depends on
    a struct layout should check this line before believing a window."""
    try:
        objects = sorted(out.rglob("*.o"), key=lambda p: p.stat().st_mtime)
        headers = sorted([*hgss_toolchain.ENGINE.rglob("*.h"),
                          *hgss_toolchain.PORT.rglob("*.h")],
                         key=lambda p: p.stat().st_mtime)
        if objects and headers:
            fmt = "%Y-%m-%d %H:%M:%S"
            o, h = objects[-1], headers[-1]
            print(f"   [fresh] newest object {o.relative_to(out)} "
                  f"({datetime.datetime.fromtimestamp(o.stat().st_mtime, datetime.timezone.utc).strftime(fmt)} UTC), "
                  f"newest header {h.relative_to(hgss_toolchain.REPO)} "
                  f"({datetime.datetime.fromtimestamp(h.stat().st_mtime, datetime.timezone.utc).strftime(fmt)} UTC)")
    except OSError:
        pass


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--target", choices=["host32", "3ds"], default="host32")
    ap.add_argument("--game", choices=sorted(hgss_target.GAMES),
                    default="heartgold",
                    help="which version to build (default: heartgold); selects "
                    "the decomp's HEARTGOLD/SOULSILVER define and the program name")
    ap.add_argument("--root", type=Path, default=DEFAULT_ROOT,
                    help="patched pokeheartgold checkout (default: build/upstream)")
    ap.add_argument("--out", type=Path, required=True,
                    help="private output directory (objects, libraries, binary)")
    ap.add_argument("--keep-going", action="store_true",
                    help="compile every file, report per-file error counts, then link")
    ap.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 1)
    ap.add_argument("--skip-prepare", action="store_true",
                    help="reuse the generated headers already in --root")
    ap.add_argument("--define", action="append", default=[],
                    help="extra preprocessor define for the runtime and game (e.g. KJ_G3_PROFILE)")
    ap.add_argument("--sanitize", action="store_true",
                    help="host32 only: build with -fsanitize=address,undefined")
    args = ap.parse_args(argv)

    if args.sanitize and args.target != "host32":
        ap.error("--sanitize is host32 only")
    options = hgss_target.BuildOptions(game=hgss_target.GAMES[args.game],
                                       sanitize=args.sanitize,
                                       defines=tuple(args.define))

    root = args.root.resolve()
    out = args.out.resolve()
    if not (root / "main.lsf").is_file():
        print(f"hgss_game: {root} is not a bootstrapped checkout "
              f"(run python3 tools/game/bootstrap.py)", file=sys.stderr)
        return 2
    # The patch stack is part of the source, and a tree that is missing a
    # patch compiles silently and then misbehaves on hardware: a native tree
    # without 1905 kept a raw 0x04000000 read that aborted the console at the
    # first map load drawing the wireless icon. One `git log` is cheap.
    if root.name == "upstream" and root.parent.name == "build":
        patch_check = subprocess.run(
            [sys.executable, str(hgss_toolchain.TOOLS / "check_patches.py"),
             "--quiet", "--root", str(root.parent.parent)],
            capture_output=True, text=True)
        if patch_check.returncode != 0:
            print(patch_check.stderr, file=sys.stderr, end="")
            print("hgss_game: build/upstream is missing patches; run "
                  "python3 tools/game/check_patches.py for the list", file=sys.stderr)
            return 2
    tools = hgss_toolchain.target_tools(args.target)
    out.mkdir(parents=True, exist_ok=True)
    build_lock(out)
    log_dir = out / "logs"
    log_dir.mkdir(exist_ok=True)
    gen = out / "gen"
    gen.mkdir(exist_ok=True)
    # Commit identity for the boot banner + build-info sidecar (log.txt
    # must trace to its binary). Content-only change: clean-tree rebuilds
    # stay byte-identical.
    build_info = hgss_buildinfo.git_build_info()
    build_id = hgss_buildinfo.write_build_id_header(options, gen, build_info)
    print(f"== build id: {build_id}", flush=True)
    alias_env = hgss_aliases.alias_tool_environment(out, tools)

    if not args.skip_prepare:
        cmd = hgss_generate.prepare_command(root, out)
        print("+ " + " ".join(cmd), flush=True)
        if subprocess.run(cmd).returncode != 0:
            print("hgss_game: header generation failed", file=sys.stderr)
            return 2

    data = gs.all_data(root)
    sources = hgss_sources.select_sources(data)
    print(f"== {args.game} {args.target}: {len(sources['c'])} C, {len(sources['cpp'])} C++, "
          f"{len(sources['asm'])} .s")

    cflags = hgss_target.port_cflags(options, args.target)
    cxxflags = hgss_target.port_cflags(options, args.target, cxx=True)
    includes = hgss_target.include_flags(root, out)
    # The DS-side runtime API (engine/src/runtime/*.h) is included by patched game
    # sources (render_text.c, bg_window.c) under SDK_PORT_3DS.
    includes.append(f"-I{hgss_toolchain.ENGINE / 'runtime'}")
    overlay_header = out / "gen" / "overlay_ids.h"
    cflags += includes + ["-include", str(overlay_header)]
    cxxflags += includes + ["-include", str(overlay_header)]

    # Game objects: src/**/*.c, src/**/*.cpp, and the game-only lib sources.
    # C and C++ need different standards and, for C++, no exceptions/RTTI.
    c_jobs = [(root / rel, hgss_sources.object_path(out, rel), "c")
              for rel in sources["c"]]
    cxx_jobs = [(root / rel, hgss_sources.object_path(out, rel), "c++")
                for rel in sources["cpp"]]
    print(f"== compiling C/C++ ({len(c_jobs) + len(cxx_jobs)} files, -j{args.jobs})",
          flush=True)
    c_objects, c_failed = hgss_compile.compile_objects(
        tools["cc"], cflags, c_jobs, args.jobs, log_dir, args.keep_going,
        root, alias_env, tools["nm"], tools["readelf"], out)
    cxx_objects, cxx_failed = hgss_compile.compile_objects(
        tools["cc"], cxxflags, cxx_jobs, args.jobs, log_dir, args.keep_going,
        root, alias_env, tools["nm"], tools["readelf"], out)
    c_objects += cxx_objects
    c_failed += cxx_failed
    print(f"   {len(c_objects)} compiled, {len(c_failed)} failed")
    if c_failed:
        print(f"   {sum(e for _, e, _ in c_failed)} compiler errors in "
              f"{len(c_failed)} files")
        for src, errors, log in c_failed:
            print(f"     {errors:4d}  {src}  ({log})")

    print(f"== assembling ARM9 .s ({len(sources['asm'])} files)", flush=True)
    aflags = hgss_target.asm_flags(options, args.target, root, out)
    # The overlay IDs are assembled as numbers (see tools/s_to_gas.py):
    # a link-script absolute symbol would leave R_ARM_ABS32 relocations with
    # values below the image base, which 3dsxtool rejects.
    asm_objects, asm_failed = hgss_compile.assemble_objects(
        root, tools["cc"], aflags, out, sources["asm"], args.jobs, log_dir,
        args.keep_going, alias_env, tools["nm"], tools["readelf"],
        gen / "overlay_ids.ld", tools["objcopy"])
    print(f"   {len(asm_objects)} assembled, {len(asm_failed)} failed")
    if asm_failed:
        print(f"   {sum(e for _, e, _ in asm_failed)} errors in "
              f"{len(asm_failed)} files")
        for src, errors, log in asm_failed:
            print(f"     {errors:4d}  {src}  ({log})")

    print("== port libraries", flush=True)
    libs_ok, libs = hgss_libraries.build_libraries(root, args.target, out, args.jobs)
    if not libs_ok:
        print("hgss_game: vendored library build failed; refusing to link "
              "stale archives", file=sys.stderr)
        return 1
    if not hgss_libraries.palette_sdk_mode_matches(out):
        print("   error: palette-hash SDK mode was not built; refusing a potentially stale archive", file=sys.stderr)
        return 1
    if not hgss_libraries.profile_mode_matches(out):
        print("   error: instrumentation mode was not built; refusing a "
              "potentially stale archive (PROFILE and OFF must never share "
              "one libnitro.a)", file=sys.stderr)
        return 1
    if args.target == "3ds":
        # The bench chainload path lives only in main_3ds.o. Make does not
        # track the HGSS_BENCH toggle, so drop that object when the mode
        # changes: a normal and a bench artifact must never share it.
        mode = hgss_libraries.bench_mode()
        marker = out / ".bench-mode"
        if not marker.is_file() or marker.read_text().strip() != mode:
            (out / "app" / "main_3ds.o").unlink(missing_ok=True)
        marker.write_text(mode + "\n")
    elif os.environ.get("HGSS_BENCH") == "1":
        print("hgss_game: HGSS_BENCH=1 is 3DS only; refusing a host32 bench build",
              file=sys.stderr)
        return 2

    print("== overlay table", flush=True)
    proc = subprocess.run(
        hgss_generate.overlay_command(root, out, tools["objcopy"]),
        capture_output=True, text=True)
    print(proc.stdout.rstrip())
    if proc.returncode != 0:
        print(proc.stderr.rstrip(), file=sys.stderr)

    game_objects = hgss_sources.link_objects(
        sorted(c_objects + asm_objects), data, out)

    print("== duplicate symbols", flush=True)
    duplicates, touched = hgss_compile.weaken_duplicate_symbols(
        tools["nm"], tools["objcopy"], game_objects, out)
    print(f"   {len(duplicates)} symbols defined in more than one object "
          f"({touched} objects weakened)")
    for name in duplicates[:40]:
        print(f"     {name}")
    if len(duplicates) > 40:
        print(f"     ... and {len(duplicates) - 40} more in "
              f"{out / 'gen' / 'duplicate_symbols.txt'}")

    print("== Wi-Fi stand-ins", flush=True)
    wifi_c = gen / "wifi_stubs.c"
    proc = hgss_toolchain.run(hgss_generate.wifi_stub_command(
        tools["nm"], root, game_objects, wifi_c))
    print(proc.stdout.rstrip())
    if proc.returncode != 0:
        print(proc.stderr.rstrip(), file=sys.stderr)

    app_jobs = [(src, out / "app" / (src.stem + ".o"), "c")
                for src in hgss_sources.app_sources(args.target)]
    if wifi_c.is_file():
        app_jobs.append((wifi_c, out / "gen" / "wifi_stubs.o", "c"))
    # The program's own libpak reader: the vendored one keeps Platinum's ROM
    # allowlist, this copy adds HGSS's (see pak_reader_source).
    pak_c = hgss_pak.pak_reader_source(out)
    app_jobs.append((pak_c, out / "app" / "pak_reader_hgss.o", "c"))
    print(f"== compiling the DS-side runtime ({len(app_jobs)} files)", flush=True)
    app_cflags = list(cflags) + hgss_target.RUNTIME_WARNINGS + [
        f"-I{hgss_toolchain.ENGINE / 'compat' / 'pak' / 'include'}",
        f"-I{hgss_toolchain.ENGINE / 'runtime'}"]
    app_objects, app_failed = hgss_compile.compile_objects(
        tools["cc"], app_cflags, app_jobs, args.jobs, log_dir, args.keep_going)
    if args.target == "3ds":
        ctr_jobs = [
            (src, out / "ctr"
             / src.relative_to(hgss_toolchain.ENGINE).with_suffix(".o"), "c")
            for src in hgss_sources.ctr_sources()]
        print(f"== compiling the 3DS-side runtime ({len(ctr_jobs)} files)", flush=True)
        ctr_objects, ctr_failed = hgss_compile.compile_objects(
            tools["cc"], hgss_target.ctr_cflags(options, out), ctr_jobs,
            args.jobs, log_dir, args.keep_going)
        app_objects += ctr_objects
        app_failed += ctr_failed
        try:
            app_objects += hgss_assets.shader_objects(out)
            app_objects.append(hgss_assets.wideart_object(out))
        except RuntimeError as exc:
            print(f"   shader build failed: {exc}", file=sys.stderr)
            app_failed.append((Path("shaders"), 1, ""))
    for src, errors, log in app_failed:
        print(f"     {errors:4d}  {src}  ({log})")
    if app_failed:
        print(f"   {len(app_failed)} app source(s) failed; not linking")
        return 1

    # The overlay table includes <nitro_port.h> only.
    table_src = gen / "overlay_table.c"
    table_obj = gen / "overlay_table.o"
    table_ok, table_errors, table_log = hgss_compile.compile_one(
        tools["cc"], hgss_target.port_cflags(options, args.target) + includes,
        table_src, table_obj, "c", log_dir) if table_src.is_file() else (False, 0, "")
    if not table_ok:
        print(f"     {table_errors:4d}  overlay_table.c  ({table_log})")

    link_path = hgss_target.binary_name(options, out, args.target)
    print(f"== link -> {link_path}", flush=True)
    binary = hgss_target.binary_name(options, out, args.target)
    rsp = out / "link.rsp"
    link = hgss_link.link_command(
        options, tools["cc"], args.target, app_objects, game_objects,
        [], table_obj, gen / "overlay_ids.ld", libs, binary, rsp)
    proc = subprocess.run(link, capture_output=True, text=True)
    text = proc.stderr + proc.stdout
    unresolved = hgss_link.unresolved_symbols(text)
    (out / "link.log").write_text(text, encoding="utf-8")
    # Timestamped copy: rebuilding the same --out must not silently lose the
    # previous link log. link.log stays the latest; link-<utc>.log keeps
    # every attempt.
    try:
        stamp = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%d-%H%M%S")
        (out / f"link-{stamp}.log").write_text(text, encoding="utf-8")
    except OSError:
        pass
    if proc.returncode == 0 and binary.is_file():
        print(f"   linked {binary}")
        table_ok, table_text = hgss_nns.check_nns_volume_table(
            tools["nm"], tools["readelf"], binary)
        print(f"   [sound] {table_text}")
        if not table_ok:
            print("hgss_game: the NNS volume table is missing or the wrong size; "
                  "the port must drop "
                  + hgss_nns.NNS_VOLUME_ALIAS_SECTION + " from "
                  + hgss_nns.NNS_VOLUME_SDK_SOURCE + " and link "
                  + str(hgss_nns.NNS_VOLUME_PORT_SOURCE),
                  file=sys.stderr)
            return 1
        # A renamed hot function drops out of --section-ordering-file without
        # a linker error (pndse docs/link-order.md); fail the build instead.
        map_path = binary.with_suffix(".map")
        order_problems = hgss_hot_order.check(hgss_link.link_order(binary.parent), map_path)
        if order_problems:
            for problem in order_problems:
                print(f"   {problem}", file=sys.stderr)
            print(f"hgss_game: hot_order.ld does not match {map_path.name}",
                  file=sys.stderr)
            return 1
        try:
            dsx = hgss_package.package_three_dsx(
                options, binary, args.target, build_id)
        except hgss_package.ThreeDsxError as exc:
            print(f"   the .3dsx was not accepted: {exc}")
            return 1
        if dsx is not None:
            manifest = hgss_buildinfo.write_build_info(
                options, dsx, args.game, args.target, build_info)
            print(f"   build info: {manifest.name}")
        print_freshness_stamp(out)
        return 0
    print(f"   link failed ({len(unresolved)} unresolved symbols); log: {out / 'link.log'}")
    for name in unresolved:
        print(f"     {name}")
    if not unresolved:
        print(text[-4000:])
    return 1


if __name__ == "__main__":
    sys.exit(main())
