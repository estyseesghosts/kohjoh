# Task 01 — build log scan and contamination checks

## Builds

All four variants were built sequentially from the clean tagged source with
`python tools/game/build_variants.py -j 32` inside devkitPro MSYS2. Gold
normals first, then diagnostics, then SoulSilver normals and diagnostics after
a stale-object retry:

```sh
C:/devkitPro/msys2/usr/bin/bash.exe -lc '
  cd /c/Users/terezi/workdir/nintendo-homebrew/kohjoh-cleanup-2
  python tools/game/build_variants.py --only gold-normal --only silver-normal -j 32
  python tools/game/build_variants.py --only gold-prof --only silver-prof -j 32
  python tools/game/build_variants.py --only silver-normal --only silver-prof -j 32'
```

## Marker scan

For each variant, `build/kj-<variant>-build.log` was scanned for `error:` and
`vendored library build failed`. Final logs contain **0** of either marker.
Every `.build-info.txt` reports `build: b58cef2` (or `b58cef2-prof`),
`sha: b58cef26145af45a1e73241f915c237ff5b13fdb`, `dirty: no`, and the flags
`profiling: off/on`, `defines: (none)`, `bench: no`, `a0_diag: no`.
ELF sizes: ~13.7 MB (normal) / ~13.8 MB (profile); `.3dsx` 5,958,032 bytes
(normal) / 5,988,424 bytes (profile). Exact SHA-256 values are in
`baseline-manifest.sha256`.

## Contamination events and resolution

1. The pre-existing build trees were stamped `build: ce513d3`, a **different
   binary** from the pinned `abb32f5`. They were preserved at
   `build/perf-repair-evidence/rollback-ce513d3/` before any rebuild and are
   not mixed into these measurements.
2. The first candidate build started while the source edits were uncommitted
   and picked up a modified header; those artifacts were moved to
   `build/perf-repair-evidence/census-dirty-builds/` and not used as baseline.
3. A LOTUS session holding a build asset blocked an `objcopy` temp-file
   creation and hung `hgss_game.py`. **Stop all LOTUS sessions before
   rebuilding.** After stopping the session, the build resumed.
4. `silver-normal` then failed with `objcopy: could not create temporary file
   ... Permission denied`, which triggered the documented stale-archive
   fallback and a 299-symbol link failure. The stale
   `build/kj-silver-normal/sdk/nns/hgss_nns` object directory was removed and
   both SoulSilver variants were rebuilt cleanly. The final logs are clean.

## Native verification of the frozen source

```sh
python tests/native/check_hotpaths.py --reference abb32f5
```

All sound, G3 cached/uncached/verify/profile, matrix, dependency, capture, lit
plan, GPU lighting, cull, pure-state, skipped-frame and PICA checks passed
against `abb32f5` before any source change.

## Tooling caveat

`tools/check_format.py` requires clang-format 18.1.8 on `PATH`; it reports
`clang-format not found` with the default PATH. A pinned 18.1.8 binary does
exist at `C:/Users/terezi/AppData/Local/Temp/opencode/clang312-venv/Scripts/`.
When run with that on PATH the repository-wide check is **not clean at the
baseline**: `renderer_diag.c`, `kj_g3.c` and `kj_g3_diag.c` already contain
layout violations (mainly 80-column `replay_timed` macro alignment) from
earlier passes. Cleanup-5 aligned its new `replay_exec` macro to the pinned
100-column style and introduced no new violations (see `06-hot-code-map.md`
and `14-correctness-audit.md`). `check_unbraced.py` and `check_headers.py`
pass, and no `kj_g3*.c` line exceeds 100 columns.
