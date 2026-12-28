# Hot-path plan 00 — results (2026-12-07)

Execution record for `~/workdir/nintendo-homebrew/kohjoh-hot-path-00.md`
(rev. 2, against tree `3359fff`). Baseline hardware: Goldenrod field,
O3DS clock, run 5 in `hg-03.log` (logic p50 36.9 ms, capture p50
26.3 ms). Evidence levels follow kohjoh.md: **built** / **run** /
**verified** (host gate + LOTUS) / **O3DS** (not claimed anywhere below
without a hardware log).

## Defect 1: regen tax on static-texm frames — verified (host), LOTUS/hardware pending

- `dl_key_hit_regen` classifies the hit in the same `dl_key_diff` pass
  that decides it (full hit clears `regen`; texm-only sets it, for
  texgen-baked entries only). `dl_replay`/`dl_replay_impl` take the
  flag; the per-vertex regen loop is gated on it after the
  append-success check. Exit restore is unconditional, unchanged. The
  `KJ_DL_VERIFY` hit branch shares the one classification site; the
  capture-scene verify path still falls through to live record and
  never takes the regen path.
- Note vs the plan text: Step 3 had made texgen-baked hits skip the
  texm compare entirely. Classification needs that 16-word compare
  back on the hit path (checked last, so misses still short-circuit);
  it replaces a per-vertex regen over every baked vertex.
- Commit `faf5ebc`. Host differential gate bit-identical
  (`g3 d511eb58d36aceeb`, verify mode PASS).
- LOTUS A/B with the static segment exercised it (capture delta in
  the LOTUS section below); the hardware logic-p50 recovery toward
  the 34.5 ms baseline and `[dlkey]` texm ≈ 0 remain hardware-log
  checks.

## Defect 2: material-churn rebake loop — reverted, reset present in all copies

The hit-branch `e->key_misses = 0;` reset is still present in every current
copy: pndse `kj_g3.c:292`, and kohjoh, sinjoh and unowa after the engine
sync. The one-line removal (`f448ae7`) was deliberately reverted as
"unproven ... for hardware A/B" (`ad9eb1b`, `cbd5d11`), and the vertex-plan
latch it enabled survives only behind `KJ_G3_GPU_LIGHTING`, which no build
script defines. The removal is not in any shipping build.

Alternating hit/miss lists therefore clear `key_misses` on every hit and
rebake lighting and texgen per vertex on the following miss, instead of
latching the PICA-lit vertex plan at `key_misses >= 2`. The content-change
reset and the 64-picture retry reset to 1 are untouched. The `f448ae7` host
gate was bit-identical in normal and `KJ_DL_VERIFY` modes, and its LOTUS
result (plan path 0 → 42/94 calls in the last two windows, `dlcov keymiss`
words unchanged) describes that reverted candidate. Keeping `KJ_G3_GPU_LIGHTING`
on or deleting it pends the hardware A/B in the K5 session.

## Defect 4: opcode attribution variant — tooling verified; hardware run pending (owner)

Variant build (never the default prof build):

```sh
HGSS_PROFILE=on python3 tools/game/hgss_game.py --game heartgold --target 3ds \
  --out build/kj-gold-g3prof --define KJ_G3_PROFILE
```

- The build-id stamp now reads `<sha>-prof-g3prof` (or
  `-dirty-prof-g3prof`) when `KJ_G3_PROFILE` is among the `--define`
  values (`experiment_build_id` in `tools/game/hgss_buildinfo.py`); the
  `.build-info.txt` sidecar lists the defines as well. Stage/copy the
  whole `build/kj-gold-g3prof/` output, not just the `.3dsx`.
- Before interpreting a run: the `[app]` banner must contain
  `-prof-g3prof` **and** the log must contain `[g3prof]` lines. If
  either is absent the SD file was the standard prof binary (the
  run-4 mix-up) and the run says nothing.
- The gate compiles `g3_diff` with `KJ_G3_PROFILE` and requires the
  same hash (`check_hotpaths.py`), so the wrapper is output-clean in
  cached/verify/profile modes before its numbers are trusted.
- Commit `2a803a6`. Extract the top-10 from a hardware log with e.g.
  `grep '\[g3prof\]' hg-*.log` per the format
  (`op %02x calls … ticks … (…/call)`), ranking by ticks; absolutes are
  wrapper-inflated — ranking only.
- LOTUS run of the variant (CITnLO, same protocol; banner verified
  `53eb953-dirty-prof-g3prof` in the guest log, so the stamp check
  works end-to-end). Aggregate ticks over the run's printed windows
  (wrapper overhead ≈370 ticks/call visible on trivial ops — subtract
  mentally; **emulator instruction model, not the hardware table**):

  | op | meaning | ticks | calls | ticks/call |
  | --- | --- | --- | --- | --- |
  | 0x40 | BEGIN | 563.7M | 1,426,191 | 395 |
  | 0x41 | END | 532.3M | 1,426,193 | 373 |
  | 0x1B | MTX_SCALE | 271.4M | 562,570 | 482 |
  | 0x70 | BOX_TEST | 269.8M | 84,396 | 3197 |
  | 0x19 | MTX_MULT_4x3 | 156.7M | 164,468 | 952 |
  | 0x2A | TEXIMAGE_PARAM | 154.8M | 404,260 | 382 |
  | 0x29 | ATTR_PEND | 125.8M | 334,531 | 376 |
  | 0x30 | DIFAMB | 107.5M | 247,561 | 434 |
  | 0x31 | SPEEMI | 97.3M | 247,561 | 393 |
  | 0x2B | PLTT_BASE | 94.6M | 245,708 | 385 |

  BEGIN/END rank is wrapper overhead × call count (replay state
  events); BOX_TEST is the heaviest real work per call; matrix ops
  (SCALE, MULT_4x3, plus POP/PUSH just below the table) rank high in
  the emulator too. The hardware top-10 from the command above is
  still the owner's to run — no hardware table is claimed.

## Defect 10: main-thread PMU — built; hardware pending

- Windowed MAIN-thread counters in the `[perf]` report
  (`[perf] pmu main cycles … icache_miss … dcache_read_miss …`):
  enabled once at the first window report, same event selections audio
  programs (`audio.c` pmu_begin: REG_0 instruction-cache miss, REG_1
  data-cache read miss, cycle counter), read-only `GET_VALUE` deltas,
  **never** `RESET`/`DISABLE` from the main thread (audio owns its
  reset; a main-thread reset would zero `[sndpmu]` windows).
- `R_FAILED` at enable marks unavailable (LOTUS/CITnLO returns zeros
  for the SVC and gets no line), first window is the baseline, an
  all-zero delta prints nothing. Deltas are `uint32_t` arithmetic:
  cycles wrap every ~16 s at 268 MHz, so a 600-publish window longer
  than that reports cycles modulo 2^32 (documented in perf.c).
- Commit `b2c5f48`. Host gate PASS (`perf_test`). Hardware line is a
  pending-log check: `[perf] pmu main …` present on O3DS, absent in
  LOTUS.

## Defect 3: capture instrumentation sampling — verified (host)

- `kj_perf_capture_sampled()` (prof-only accessor, `HGSS_PROFILE_OFF`
  stub returns false) gates CAPTURE accumulation to 1/16 of game
  frames. The serial advances in `record_game_logic`, shared by
  `kj_perf_publish_end` and `kj_perf_present_skipped`, so skipped
  pictures advance the stride exactly like published ones (no skew).
- `report()` computes CAPTURE percentiles over the sampled slots only.
  On the plan's "scale by 16": a percentile of sampled frames needs no
  x16 factor (the sampled values are already per-frame); x16 converts
  a sampled *sum* to a full-window sum, which this report does not
  show for CAPTURE. Other stages are unchanged; `[gamecpu]` active
  sums are untouched.
- Sampling error bound: a 600-publish window yields ~37 sampled
  frames; the median's standard error is ≈ 1.25·σ/√37 ≈ 0.21σ of the
  per-frame capture distribution. For the observed hardware capture
  spread that is of order the plan's ~2% working bound — stated as an
  estimate, not a guarantee measured here.
- LOTUS A/B (below): sampled capture p50 landed within −0.6…−2.8% of
  the unsampled baseline windows, i.e. at the sampling bound. The
  sampled frames' logic legitimately reads ~1.6 ms higher than
  typical frames because they alone carry the full tick-read overhead
  the other 15/16 now skip — that overhead removal is most of the
  LOTUS logic delta (prof-build instrumentation cost, the thing this
  defect exists to remove; on hardware the plan measured the same
  effect at ~3× the LOTUS call count).
- Commits `b0ed126`, `cee2af8`, `4b3108f` (plus the weak
  `kj_perf_capture_sampled` stub in `field_view_stubs.c` for host g3
  fixtures). Final stride: xorshift PRNG, top nibble, advanced once
  per recorded game frame. Gate PASS incl. `perf_test` stride/tagging
  asserts.

## Defect 6: whole-list cull shortcut — verified (host), LOTUS/hardware pending

- At record finalize (`KJ_G3_CULL` only), fixed-clip vertex lists
  capture a `dl_state` snapshot of exactly the groups their state
  events wrote (`dl_vertex_snap_mask`; matrix/light-vector/swap/
  geometry-test events disqualify — tests are game-visible register
  writes and must execute). Storage via `dl_reserve` with a new
  `cap_snap` field beside verts/texsrc; reserve failure just leaves
  the shortcut unused (no arena flush for an optional snapshot).
- In `dl_replay_impl`, a wholly-culled (`list_vis < 0`, fixed-clip
  union) list with a snapshot and closed exit primitive applies the
  snapshot and the shared tail restore, and returns. The tail is
  extracted into `dl_replay_tail_restore` so both paths rebasing
  `s_prim_verts`/`s_strip_parity` identically; open primitives never
  shortcut (their last block must append). New `PS_LIVE_ATTR` group
  carries the BEGIN attr transition field-for-field.
- `g3_cull_test` gains exit-state setters plus an inherited-state
  probe list whose batch palette/viewport/tex_param and vertex
  colours are hashed; cull/verify/uncached/no-cull hashes all match
  (`visible 0a79c585360cc1c0`). Mutation check: disabling the snapshot
  apply flips the cull hash against the uncached oracle — reverted.
- Commit `ec256d2`. LOTUS/hardware cull-counter and capture-delta
  comparisons are pending-log checks.

## Defect 5: interpreter fast dispatch — verified (host), hardware pending

- COLOR/NORMAL/TEXCOORD/BEGIN/END now dispatch in `hot_command` via
  helpers extracted verbatim from `execute_body`
  (`set_color_word`, `set_normal_word`, `set_texcoord_word`,
  `begin_primitive_word`; END inline), gated on `!s_rec.active` so
  recording keeps the generic loop and `rec_command` hooks in order.
  Complete-command availability is inherited (decode-loop need check;
  Step-2 single-command guard), no pending `s_fifo_need` reaches the
  fast cases. Matrix stack ops stay centralized in `execute_body`;
  `param_count` semantics untouched. Vertex ops keep their existing
  recording-aware `fast_vertex`/`submit_vertex` paths, so `s_coord`
  accumulation for VTX_DIFF is byte-identical.
- `execute_geometry_tests` gains `cold` beside its existing `noinline`.
- Commit `a3ca50f`. Gate bit-identical in all modes incl.
  `KJ_G3_PROFILE`. Hardware logic/capture delta vs the pre-change prof
  run (Defects 1–3, 6 already landed) is the pending attribution.

## Defect 7: matrix-product memoization — deferred by its own condition

The plan conditions this on Defect 4 ranking matrix ops top-5 by ticks
**on hardware**. No hardware `[g3prof]` data exists yet (see Defect 4
above), so the trigger is unmeasured and the cache is not implemented
— per the coffeepot guide, no unmeasured optimization. The LOTUS
variant run ranks MTX_SCALE #3 and MTX_MULT_4x3 #5 by aggregate ticks
in the emulator's instruction model, so the hardware run will very
likely confirm the trigger — but the plan's condition is the hardware
table, and it stays deferred until that exists. When the owner's
g3prof run lands: if matrix ops (0x16–0x1C) rank top-5,
implement the epoch-stamped direct-mapped product cache beside the
matrix helpers, with the epoch bumped on every stack mutation
including `dl_state_apply` snapshot restores, effective-source-matrix
keys (`read_matrix` register cases), and counters via `[g3prof]`
before/after. `matrix_diff` already exercises matrix ops host-side,
so the gate coverage the plan asks to check first is in place.

## Defect 8: publish sub-stages — built; hardware split pending

- `KJ_PERF_PUB_PREPARE/PUB_DRAW/PUB_RECORD` appended before
  `KJ_PERF_STAGE_COUNT` (existing values unchanged), timed in
  `kj_ctr_publish_frame` at the prepare/draw/record call boundaries
  (prepare starts after the FrameBegin wait and includes
  `renderer_complete_previous_queue`). Report-only subsets of PUBLISH:
  never added into publish totals or `[gamecpu]` active; add-at-close
  timing and the skipped-picture early return leave nothing open.
- Commit `485f72b`. Gate PASS incl. `perf_test` enum-name sample
  assert. The one-run hardware split (which substratum owns the
  ~3.9 ms exclusive) is pending the owner's log.

## Defect 9: vblank sub-stages — built; hardware split pending

- `KJ_PERF_VB_SERVICES`: apt/input/script/audio-service segment timed
  in `kj_ctr_vblank` between the existing joints, a subset of
  VBLANK_WAIT; no call reordering (aptMainLoop stays first, once per
  V-blank), and the resync spin re-reads `real_vblanks()` every
  iteration so the joint tick read cannot stale it.
- `KJ_PERF_VB_UPDATE`: non-capture logic, computed at publish close as
  logic − capture on sampled frames and reported over the same sampled
  slots as CAPTURE (unsampled frames store full logic and are excluded
  by the sampled branch). Sub-stage sums reconcile by construction:
  update + capture = logic on sampled frames; any gap vs the parent
  stages in a hardware log is itself the finding.
- No instrumentation inside decomp overlay code. Gate PASS.
- Commit `e415ac8`.

## LOTUS A/B (CITnLO, frozen outdoor protocol + static segment)

Protocol: warp-spawn save (`sav4hgss-cli location warp <save> 76 5`,
`build/ab/outdoor.sav`), boot taps to field, static segment (idle
600f, X menu open/idle, B close), then 8×480f street-walk loops with B
held — committed as `tests/inputs/goldenrod-static-walk.txt` (V-blank
units) with the MCP guest-frame equivalent in its header. Baseline =
clean `3359fff` prof build (`3359fff-prof`, sha256 `2c877c65…`),
candidate = tip of this work (`cee2af8`/`4b3108f` prof). ELF symbols
bound per run (`load_symbols` content-SHA matched the guest binary).
Final captures are visually identical (player, street, open menu in
both). Emulator numbers only — CITnLO tick = instruction model.

Field windows (600-publish `[perf]` blocks 2–7, paired by order):

| Stage | Baseline p50 | Candidate p50 | Δ |
| --- | --- | --- | --- |
| logic (`[gamecpu]`) | 10490–10593 µs | 8371–8950 µs | **−15.1…−18.1%** |
| capture (sampled) | 6564–7086 µs | 6523–6985 µs | −0.6…−2.8% |
| logic−capture (candidate `vb_upd`) | 3301–3599 µs | 3311–3596 µs | ≈ unchanged |

Most of the logic delta is Defect 3 removing per-call tick reads from
15/16 of frames in prof builds (577 FIFO calls/frame in this log);
the sampled capture delta is the real-work effect of Defects 1/2/5/6
in the emulator's instruction model (−1% class). Hardware will rank
the cache-sensitive parts — LOTUS cannot. `[dlkey]` texm-first prints:
0 in both runs' field windows (Phase B already achieved that; Defect 1
keeps it while skipping regen). Plan path: 0 baseline → 42/94 calls in
the last two windows (Defect 2 latching, small in this protocol);
`dlcov keymiss` words unchanged (0–218/window here vs 45k hardware
spikes — this protocol's material churn is minor). Cull skips
unchanged (±0.1%): the shortcut changes *where* the skip happens
(whole list vs per block), counted identically.

Sub-stage evidence from the same candidate log (emulator ticks):
`pub_prep` 732 µs flat every field window, `pub_draw` ≈2.47–2.82 ms,
`pub_rec` 1 µs, `vb_svc` 4 µs, `vb_upd` ≈ logic−capture as tabled.
`[perf] pmu main …` is absent under CITnLO exactly as designed
(SVC unimplemented there); its presence is a hardware-log check.

## ARM builds and hot-function sizes

- `HGSS_PROFILE=on` prof and normal HeartGold 3DS builds (devkitARM
  container `kohjoh-devkitpro`): both exit 0, zero `error:` lines.
  Prof `.3dsx` sha256 `90f4a831…` at `4b3108f`.
- `nm -S` on the prof ELF, candidate vs `3359fff` baseline:
  `execute` 4060 B (was 4464 B), `fifo_words_impl` 10796 B (was
  12108 B), `fast_vertex` 1424 B, `submit_vertex` 1324 B, `texgen`
  244 B (unchanged). Hot set ≈6.5 KiB, well inside the 16 KiB I-cache
  working-set rule (coffeepot cpu-optimization).

## Verification summary

- Host differential gate (`tests/native/run_host.py`, includes
  `KJ_DL_VERIFY` replay-vs-live and the `KJ_G3_PROFILE` wrapper mode):
  PASS after every defect commit; hashes bit-identical
  (`g3 d511eb58d36aceeb` throughout, cull fixture hash
  `0a79c585360cc1c0` after its Defect-6 extension).
- ARM11 normal + prof builds: PASS (above), hot sizes checked.
- LOTUS frozen-protocol A/B with static segment: DONE (above);
  visual identity at matched final frame, logic/capture deltas
  reported with the instrumentation caveat.
- Hardware (`hg-03.log` successors): logic p50 vs the 36.9 ms run-5
  baseline, `[dlkey]` texm ≈ 0, material-keymiss/plan path
  reappearing at scale, `[perf] pmu main …`, publish/vblank sub-stage
  splits on O3DS, and the Defect 4 top-10 — all pending the owner's
  O3DS runs (commands in the Defect 4 section). Nothing here is
  claimed O3DS-measured.
