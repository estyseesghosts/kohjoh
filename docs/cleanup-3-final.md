# Cleanup pass 3 — final technical report

## Confirmed correctness repairs

- Wrapped BG maps kept only a truncated logical length; snapshots and
  comparisons now use both segments of the wrapped range.
- Palette diagnostic bytes counted snapshot writes instead of logical `memcmp`
  work; texture statistics now flow through one forwarding path.
- Arena and display-list reserve arithmetic could overflow; both are bounded
  before lazy allocation or multiplication.
- Wide-art blobs are validated through a private loader before use, with a
  packer/runtime compatibility test.
- Retained BG/OBJ validation lived in the compositor; it now belongs to the
  cache owner and publishes `valid` only after every snapshot succeeds.
- Retained slot touching happens before frame allocations; tests cover
  invalidation, failed publication and slot order.
- G3 diagnostics combined capture, reset and logging; these are now separate
  operations, and `[dlwhy]`/`[dlcov]` are no longer emitted in normal builds.
- G3 init/shutdown lifetime is explicit and one-way; repeated init is refused.
- Retained `band` storage was allocated by the compositor and freed by the
  retained module; allocation now also lives in the retained module.
- Mechanics: a stale comment, a local shadowing `kj_g2d_phys_x`, an unbraced
  affine-bounds block, a redundant ternary and a false lookup contract were
  corrected in the final audit.

## New tests

Host fixtures added or extended: wrapped maps, wide-art loader, retained-cache
validation/failure, G2D/G3 diagnostics, G3 lifecycle, G3 display-list store,
renderer diagnostics, renderer buffer failure injection, retained allocation
failure, unbraced-body check, standalone header check, and ASan/UBSan variants
(reported unsupported on this Windows host). All are registered in the default
`suite`; cached/uncached/verify, matrix, CPU/GPU lighting, producer-capture and
reference-differential gates remain in place.

## Responsibility boundaries changed

- `g2d_retained.c` owns cache entries, exact validation, snapshots, storage
  allocation and lifetime. `g2d.c` passes narrow source descriptions and makes
  draw decisions.
- `kj_g3_dl_store.c` owns the single entry array, eight-probe replacement,
  arena allocation/reset/release and flush accounting. It never reads live
  geometry state.
- `kj_g3_diag.c` and `renderer_diag.c` format captured snapshots only. Neither
  controls rendering.
- `wideart.c` owns blob validation and the texture; missing wide art degrades
  to side fills.

`fast_vertex`, `hot_command`, `execute`, `fifo_words_impl`, `dl_replay` and
`vertex_plan` intentionally remain in `kj_g3.c`: they share live DS state on
every vertex/command, and moving them would add cross-TU calls to the measured
hot path without hardware evidence. The cached/uncached/verify differentials
and the size table defend that decision.

## Size and build evidence

Frozen-baseline symbol sizes are unchanged for `NitroPort_GxFifoWords` (0x4),
all four matrix helpers, `fast_vertex` (0x55c), `execute` (0x162c),
`kj_screen_draw` (0x7e8) and `kj_ctr_publish_frame` (0x1a8). `fifo_words_impl`
is 0x2174 → 0x224c: the bounded-reserve and store-boundary calls, not a
file-length refactor. Silver normal `.3dsx` grew from 5,957,388 to 5,957,860
bytes. All four variants (gold/silver × normal/profile) build cleanly with the
pinned toolchain.

`main` is still at the merge base `de26b3c`; this branch is 30 commits ahead
and 0 behind, so it contains everything from `main`. Nothing was pushed.

## O3DS performance results

**Pending — no Old 3DS was attached.** No p50/p95, frame-interval, GPU-time or
gameplay result was collected or estimated. The full matrix is recorded in
`docs/cleanup-3-o3ds-matrix.md`. Host differential gates cannot establish
frame-budget neutrality for the cross-TU lookup; that question stays open.

## Remaining open issues

- O3DS matrix (critical for final acceptance).
- Linux CI run, sanitizer results and emulator/windowed/scripted-input checks
  are unavailable in this worktree.
- `dl_profile_report()` remains as a live compatibility alias for the shared
  `g3_diff.c` fixture; no dead alias or temporary scaffolding remains.
- `docs/cleanup-3.txt` is untracked task input, not a deliverable.
- Merge decision: correctness gates pass and both editions build, but the
  hardware acceptance gate in Task 19 is not satisfied, so this branch is
  **not yet ready to merge** on the plan's own criteria.
