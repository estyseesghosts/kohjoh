# Host regression coverage and CI summary (cleanup-3 Task 18)

## Default host suite

`tests/native/run_host.py` now runs every regression added in this pass:
wrapped maps, palette accounting, texture stats, arena/reserve bounds, wide
art, retained-cache invalidation and slot touch order, G3 store, G3
diagnostics, G3 lifecycle, renderer diagnostics, renderer storage failure,
plus the pre-existing texture, blend, save, touch, visibility, PICA and
differential suites. `check_hotpaths.py` still performs the reference-vs-current,
cached-vs-uncached, `KJ_DL_VERIFY`, matrix differential, CPU/GPU lighting and
producer-capture comparisons against the true branch base.

Normal and profile configurations remain separate (`test_textures.py`,
`test_g3_diag.py`, and the profile differential builds).

## Sanitizer variants

`tests/native/run_sanitizers.py` adds `-fsanitize=address,undefined` cases for
config, matrix, arena, arena fault injection, G3 display-list store, layout
and world-view modules. Each case compiles a real first-party module with a
small host fixture; no production flag was changed. Flags can be overridden
with `KJ_SANITIZER_FLAGS`, and the compiler with `CC`.

**Platform discrepancy recorded:** the Windows MSYS2 gcc in this worktree has
no `libasan`/`libubsan`, so a probe reports `UNSUPPORTED` and the variants do
not run here. This is an explicit "not run", not a pass. The Linux CI job now
installs `libasan8 libubsan1` and runs the script; that result is not available
in this worktree.

## CI summary

`.github/workflows/build.yml` adds a `summary` job that always runs after
format, native and build jobs. It reports the merge-base reference SHA, the
current SHA, the test configurations, each job's pass/fail result and both
editions' build status, and fails if any required job did not succeed.

## Validation performed here

- `python tools/check_format.py` (clang-format 18.1.8 plus the scoped unbraced
  conditional check).
- `KJ_CHECK_BRANCH_BASE=1 python tests/native/run_host.py` on Windows/MSYS2.
- `python tools/check_headers.py` on Windows/MSYS2.
- `python tests/native/run_sanitizers.py` — unsupported runtime, reported.
- `tools/game/build_variants.py` for gold-normal, gold-prof, silver-normal and
  silver-prof with the pinned devkitARM toolchain and strict first-party flags.

No Linux CI run, Old 3DS run, emulator capture or proprietary ROM asset is
claimed in this worktree.
