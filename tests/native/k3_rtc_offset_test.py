#!/usr/bin/env python3
"""A3#12 host reproduction for kohjoh's saved RTC offset decoder.

Compiles the SAME harness twice: once against a mechanically derived pre-fix
copy of @-'s src/game/kj_port_hgss.c (with the single .save_rtc_offset wiring
line removed, asserted) and once against the working tree's real port glue and
src/game/kj_rtc_hgss.c. Both drive the REAL upstream save code
(build/upstream/src/sav_system_info.c and MATH_crc.c) and the REAL engine
boot hook (engine/src/compat/nitro/src/port_arm7.c) with a fixed wall clock.
Scratch goes under ~/scratch.

Run from the repository root: python3 tests/native/k3_rtc_offset_test.py
"""

import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT / "tools" / "game"
UPSTREAM = ROOT / "build" / "upstream"
HARNESS = ROOT / "tests" / "native" / "k3_rtc_offset_test.c"
DECODER = ROOT / "src" / "game" / "kj_rtc_hgss.c"
PORT = ROOT / "src" / "game" / "kj_port_hgss.c"
RTC_INCLUDE = '#include "kj_rtc_hgss.h"\n'
RTC_WIRING = "    .save_rtc_offset = kj_hgss_save_rtc_offset,\n"

# Minimal NitroSDK headers for compiling ONLY port_arm7.c against the host
# harness (the harness itself uses the real patched SDK headers).
STUB_NITRO_H = """#ifndef K3_TEST_NITRO_H
#define K3_TEST_NITRO_H
#include <stddef.h>
#include <stdint.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64 __attribute__((aligned(4)));
typedef int64_t s64 __attribute__((aligned(4)));
typedef int BOOL;
#define TRUE 1
#define FALSE 0
#define PXI_FIFO_TAG_FS 11
#define PXI_FIFO_TAG_RTC 5
#define PXI_FIFO_TAG_PM 8
#define PXI_FIFO_TAG_TOUCHPANEL 6
#define PXI_FIFO_TAG_SOUND 7
void PXI_Init(void);
#endif
"""

STUB_NITRO_PORT_H = """#ifndef K3_TEST_NITRO_PORT_H
#define K3_TEST_NITRO_PORT_H
#include <nitro.h>
typedef void (*NitroPortArm7Handler)(int tag, u32 data, BOOL err);
void NitroPort_SetArm7Handler(int tag, NitroPortArm7Handler handler);
void NitroPort_ResetPmState(void);
void NitroPort_ResetTouchState(void);
void NitroPort_ResetSoundState(void);
#endif
"""


def run(args, **kwargs):
    print("+", " ".join(str(a) for a in args), flush=True)
    return subprocess.run([str(a) for a in args], cwd=ROOT, **kwargs)


def build_flags():
    sys.path.insert(0, str(TOOLS))
    import hgss_target

    options = hgss_target.BuildOptions(hgss_target.GAMES["soulsilver"], False, ())
    flags = [f for f in hgss_target.port_cflags(options, "3ds")
             if not f.startswith("-m")]
    flags += hgss_target.include_flags(UPSTREAM, ROOT / "build" / "kj-silver-normal")
    return flags


def pre_fix_port(text: str) -> str:
    """Derive the unwired pre-fix glue from @-'s real port source.

    Once the decoder landed on main, @- itself already carries the wiring, so
    reading @- verbatim would make the baseline build fail to link instead of
    reproducing the NULL hook. Assert the exact wiring line is present, then
    remove it and its include. Anything else is a hard stop, never a silent
    mislabel.
    """
    lines = text.splitlines(keepends=True)
    if lines.count(RTC_WIRING) != 1:
        sys.exit("FAIL baseline: expected one .save_rtc_offset wiring line in @-'s "
                 "src/game/kj_port_hgss.c")
    return "".join(line for line in lines
                   if line != RTC_WIRING and line != RTC_INCLUDE)


def committed_source(path: str) -> str:
    """The committed text of `path`: @- under jj, HEAD under plain git."""
    if shutil.which("jj"):
        res = run(["jj", "file", "show", "--no-pager", "--color=never", "-r", "@-", path],
                  capture_output=True, text=True)
        if res.returncode != 0:
            sys.exit("FAIL baseline: cannot read @-'s " + path)
        return res.stdout
    res = run(["git", "show", "HEAD:" + path], capture_output=True, text=True)
    if res.returncode != 0:
        sys.exit("FAIL baseline: cannot read HEAD's " + path)
    return res.stdout


def build(cc: str, tmp: Path, port_src: Path, with_decoder: bool, exe: Path):
    stubs = tmp / "stubs"
    stubs.mkdir(parents=True, exist_ok=True)
    (stubs / "nitro.h").write_text(STUB_NITRO_H, encoding="utf-8")
    (stubs / "nitro_port.h").write_text(STUB_NITRO_PORT_H, encoding="utf-8")

    flags = build_flags()
    common = [cc, "-std=gnu11", "-g", "-O1",
              "-fsanitize=undefined", "-fsanitize-undefined-trap-on-error",
              "-I", (ROOT / "src" / "game").as_posix(),
              "-I", (ROOT / "engine" / "src" / "runtime").as_posix(),
              "-I", (ROOT / "engine" / "src").as_posix()]
    arm7 = tmp / "port_arm7.o"
    arm7_res = run([*common, "-I", stubs.as_posix(), "-I", (ROOT / "engine" / "src").as_posix(),
                    "-c", (ROOT / "engine" / "src" / "compat" / "nitro" / "src"
                           / "port_arm7.c").as_posix(), "-o", arm7.as_posix()],
                   capture_output=True, text=True)
    if arm7_res.returncode != 0:
        sys.exit(arm7_res.stdout + arm7_res.stderr)

    sources = [HARNESS,
               UPSTREAM / "src" / "sav_system_info.c",
               UPSTREAM / "lib" / "NitroSDK" / "src" / "math" / "MATH_crc.c",
               port_src]
    if with_decoder:
        sources.append(DECODER)
    cmd = [*common, "-Wl,--wrap=time", *flags,
           *[str(s) for s in sources], str(arm7), "-o", str(exe)]
    res = run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        sys.exit(res.stdout + res.stderr)
    if "error:" in res.stderr:
        print(res.stderr.strip())


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cc", default="gcc")
    args = parser.parse_args()

    scratch = Path.home() / "scratch"
    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="kohjoh-rtc-", dir=scratch) as t:
        tmp = Path(t)
        pre_port = tmp / "kj_port_hgss_pre.c"
        pre_port.write_text(pre_fix_port(committed_source("src/game/kj_port_hgss.c")),
                            encoding="utf-8")

        build(args.cc, tmp / "pre", pre_port, False, tmp / "rtc_pre")
        build(args.cc, tmp / "post", PORT, True, tmp / "rtc_post")

        bad = run([str(tmp / "rtc_pre"), str(tmp / "pre.sav")],
                  capture_output=True, text=True)
        if bad.returncode == 0:
            sys.exit("FAIL reproduction: pre-fix build passed (expected failure)")
        detail = (bad.stdout + bad.stderr).strip().replace("\n", " | ")
        print(f"FAIL reproduction (expected): exit {bad.returncode}, {detail}")
        if "kj_port.save_rtc_offset is NULL" not in bad.stdout:
            sys.exit("FAIL reproduction: unexpected pre-fix failure: " + detail)

        good = run([str(tmp / "rtc_post"), str(tmp / "post.sav")],
                   capture_output=True, text=True)
        print(good.stdout, end="")
        if good.returncode != 0:
            sys.exit(f"post-fix run failed (exit {good.returncode}):\n{good.stdout}{good.stderr}")
        for marker in ("PASS newer sector B, positive and negative offsets",
                       "PASS wrapping counter keeps sector 0",
                       "PASS one valid sector",
                       "PASS blank chip returns false",
                       "PASS damaged CRC returns false",
                       "PASS missing file returns false",
                       "k3_rtc_offset_test: PASS"):
            assert marker in good.stdout, f"missing {marker}"
    print("k3_rtc_offset_test.py: PASS")


if __name__ == "__main__":
    main()
