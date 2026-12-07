# Hot-path audit after the 2026-12-07 pass (hg-04 + LOTUS)

What remains hot at HEAD after Steps 4/1/2/3 (2026-12-07 morning) and
hot-path Defects 1–10 (same day), cross-referenced against
`hg-04.log` (hardware), LOTUS CITnLO runs with ELF symbols bound, the
coffeepot wiki, and kohjoh's own regression history. Emulator numbers
are instruction-model evidence; hardware numbers are O3DS-clock
(New 3DS held at O3DS clock per the `[app]` banner).

## The last 24h in commits

- Steps (morning): `50fa6b0` capture stage split out of logic;
  `292c969` texgen bake + replay-regen (Phase B); `5637970` single
  complete short-command dispatch; `033d808` single-pass key diff.
- Hot-path pass (`faf5ebc`…`52aaa14`): Defects 1, 2, 4-tooling, 10,
  3, 6, 5, 8, 9 + sampling-stride fixes; then `9679888` (PMU
  availability) and `06ea335` (NORMAL/TEXCOORD hot-path restore).
- Killed regressions this history must not reintroduce
  (`docs/lessons.md`, coffeepot `cpu-optimization.md` cites kohjoh):
  the 14.6 KiB force-inlined decode loop against the 16 KiB I-cache
  (shrunk to ~2 KiB, `57e633c`); PR #8 doubling O3DS capture
  36→57 ms while Azahar still showed 30 FPS (emulator-blind
  regressions are the standing failure mode — today's LOTUS
  logic −15% was mostly Defect-3 tick-read removal, invisible as
  such in the emulator's own capture stage); probes that dominate
  what they measure (`PORT_NOW` lesson → Defect 3 itself);
  arena-flush spikes from re-recording into fresh space.

## What hg-04 run 5 (`52aaa14-dirty-prof`, newest) tells us

Steady Goldenrod field windows vs `3359fff-dirty-prof` (run 4 in the
same file) and `4fe8f3c-prof`:

| Metric (field windows) | 4fe8f3c | 3359fff | 52aaa14 |
| --- | --- | --- | --- |
| logic p50 (`[gamecpu]`) | 34.5 ms | 36.9 ms | 34.2–35.1 ms |
| capture p50 | — | 26.3 ms | 26.2–26.5 ms |
| publish p50 | 11.0 ms | 11.5 ms | 11.3 ms |
| `pub_prep` / `pub_draw` / `pub_rec` | — | — | 1.98 / 7.5–8.9 / 0.003 ms |
| `vb_svc` / `vb_upd`* | — | — | 0.027 / ~12.3 ms |
| `dlcov keymiss` words/win | 65–176k | 0 (+45k spike) | 0 |
| `plan` calls/win | ~3540 | 0 | 0 field (650–2161 early) |
| `[dlkey]` texm / material prints | 402 / 28 | 6 / 58 | 15 / 124 |
| frame time p50 | ~47 ms | ~48–51 ms | 47.5 ms (3 vb interval) |

\* `vb_upd` is sampled-frame logic−capture; sampled frames carry the
full tick-read overhead by design, so true non-capture logic is
≈35.1 − 26.3 ≈ **8.8 ms** (was 10.6 ms at 3359fff).

Readings:

1. **The logic recovery is Defect 3, not capture work.** Logic fell
   ~1.8–2.7 ms while capture is flat at 26.3 ms — exactly the
   tick-read removal at ~600 outermost calls/frame. Defects 1/2/5/6
   changed capture by ≈0 on hardware (LOTUS agreed: −1% class).
   The 36.9 ms regression from Steps 1–3 is bought back, but no
   capture-side headroom was gained on hardware yet.
2. **Defect 2 works as designed**: field `keymiss` words are 0
   (churn lists latch the GPU plan in early windows instead of
   rebaking per frame). Whether plan execution is cheaper than
   rebake+replay *on hardware* is precisely the open release-build
   question below.
3. **Defect 10 never fired on hardware**: no `[perf] pmu main` line
   in run 5 while `[sndpmu]` is healthy (mixer 12.8 Gcycles, 19.1M
   icache misses). Audio init already enabled the counters, so the
   main-thread `ENABLE` failed and the old code retired forever.
   Fixed in `9679888` (best-effort programming, availability = a
   successful baseline read, one diagnostic line on failure);
   needs a hardware retest to get the first main-thread
   icache/dcache numbers — the missing attribution for every
   cache hypothesis below.
4. **Publish split (Defect 8 works)**: `pub_prep` is a flat
   **1.98 ms** every window (LOTUS: flat 732 µs) — a fixed
   per-publish cost in `renderer_complete_previous_queue` +
   `renderer_prepare_frame` (texture compares ~26 KB/picture in the
   `[gpu]` line, palette generation, per-batch matrix slices).
   `pub_draw` 7.5–8.9 ms is CPU recording (g3d 5.7 + g2d 1.45 +
   ~1.5 ms overhead) against GPU P3D of only 2.53 ms/picture —
   the GPU is idle-waiting on CPU recording, consistent with
   `gpu_wait` ≈ 7 µs.
5. **Release (normal) regression, user-reported on hardware**:
   hg-04's normal runs are boot smokes only (no field windows), so
   there is no numeric release baseline in the log. Suspects among
   today's release-affecting changes, in order:
   - **D5 NORMAL/TEXCOORD helper outlining** — `decode_words_impl`
     1428→1872 B and a 2008 B `set_normal_word` entered the live
     decode working set; this is the same failure class as the
     14.6 KiB loop killed in `57e633c` (coffeepot
     `cpu-optimization.md` cites it verbatim). **Reverted** in
     `06ea335`; rebuilt release/prof binaries await the owner's
     retest.
   - **D2 plan latching** — vertex-plan execution (per-vertex
     `hot_command`/`fast_vertex`) vs block replay (memcpy) is
     plausibly dearer on ARM11 for lists that would have hit after
     one rebake. Test: retest release after the D5 revert; if still
     slow, A/B plan latching off (revert D2 only) on hardware.
   - D1's texm compare on baked hits and D6's record-time mask scan
     are ~1k-op-class per picture; unlikely to explain a felt
     regression.

## Remaining hot paths at HEAD (ranked)

Evidence: hg-04 run 5 `[g3sample]`/`[dltop]`/`[g3work]`, LOTUS
segments (street idle logic 8.86 ms / walk 9.35 ms / menu ≈ idle /
interior idle 3.76 ms, capture 2.07 ms — interior is *not* the
street problem; warp-spawn numbers are the street numbers),
LOTUS `[g3prof]` opcode ranking, coffeepot measurements.

1. **Capture remainder ≈36% of sampled FIFO ticks**
   (`total − decode − replay`: lookup, key compare, recording,
   short-call overhead; decode 30%, replay 35%, block-copy nested
   22% of replay). At 862 FIFO calls/picture, 77% of them *live*
   decodes (`[g3work]` paths: live 397,800 vs block 48,600 vs
   state 70,800 per window), this is per-call overhead × call
   count. `[dlcov]` short-call words dominate coverage. Next:
   profiled split of the remainder (lookup vs key-compare vs
   record) before touching any of it — Step 3 already rejected
   the state-stamp shortcut on risk grounds; do not resurrect
   without new evidence.
2. **Live short-call decode** (`[dltop]` hardware: words=1–14
   lists aggregate ≈ big-list replay ticks). The generic decode
   loop per word (param table, dispatch to `hot_command`/
   `execute`). Coffeepot guidance: specialise the common case,
   keep the loop's distinct-byte footprint tiny, check with the
   icache-miss counter (once D10 retest lands). Step-2-style
   whole-call dispatch exists for single commands; packed
   multi-op short calls still walk the loop.
3. **Replay state events**: ~1.0–1.2M `replay_ops`/window through
   `execute()` (`[g3prof]` LOTUS: BEGIN/END top by aggregate —
   wrapper-inflated, but the call counts are real). Defect 6
   shortcuts only wholly-culled fixed lists; visible lists still
   execute every interleaved STATE event. Candidate (history-
   approved pattern): pure-state *prefix* snapshots for mixed
   lists, à la the GLB FlushP split — snapshot what repeats.
4. **Per-block cull tests**: 543,600 skips + 132,600 appends per
   window; every block of a partially-visible list pays
   `box_visibility` (4-plane int64) unless the list classified
   wholly inside. Candidate: per-(entry, clip-version) visibility
   memo — static-camera frames reuse one clip matrix for all
   lists; moving frames invalidate by version bump (conservative).
   Needs the PMU/dcache numbers first to size the math vs stream.
5. **Block append**: index rebasing loop + vertex memcpy
   (5.69M indices, 3.56M verts/window; copy = 22% of replay
   ticks). Candidate: store indices pre-based by a per-append
   base the renderer adds (changes the frame ABI — wide blast
   radius, gate-covered but slow to land).
6. **Publish prepare 1.98 ms flat** (above). Read
   `renderer_prepare_frame` for the fixed cost: texture-cache
   compares and matrix-palette slice copies are the suspects;
   `pub_rec` is 3 µs (the work is prepare/draw, not submission).
   `C3D_FrameEnd`'s whole-heap flush is ~90 µs/frame measured by
   coffeepot — look here first, as the wiki says.
7. **Matrix ops** remain unranked on hardware (`[g3prof]` HW run
   pending; LOTUS ranks MTX_SCALE #3, MULT_4x3 #5 aggregate,
   BOX_TEST heaviest per call at 3197). Defect 7's memoization
   stays gated on that run. `clip_matrix()` recomputes on the
   first use after any clip change — per-list this is already
   amortised by `s_clip_version` caching in cull planes/slots.
8. **Non-capture logic ≈8.8 ms** (overlay update; services are
   27 µs). No sub-attribution inside the overlay exists; LOTUS
   GDB sampling is safe-point-biased (every attach lands in the
   vblank spin), so PC sampling needs Azahar `gdbprof.py` or a
   true async-interrupt sampler. Known from prior sessions:
   Pokémon crypto (already word-wide by patch 2006), script/
   entity updates. Interior non-capture is 2.2 ms — street
   entity/script density is the cost.
9. **GPU draw recording** (`pub_draw` 8.6 ms CPU vs P3D 2.5 ms):
   ~78 batches/picture × citro3d draw setup. `state skips`
   141,909/window shows the batcher already dedups state binds.

## Next measurements (in order)

1. Owner retest: release binary after `06ea335` (D5 revert) —
   if the felt regression persists, D2 plan-latching A/B next.
2. Hardware log with `9679888` prof: first `[perf] pmu main`
   line (or the one-line `pmu unavailable rc …` diagnosis).
   Icache-miss + fetch-stall would be the ideal REG_1 pairing
   after that (coffeepot icachebench events), but REG_1 stays
   dcache-read-miss while audio owns the same selections.
3. Hardware `[g3prof]` run (Defect 4 command in
   `hot-path-00-results.md`) → Defect 7 decision + opcode table.
4. Remainder split (lookup/key/record) inside `[g3sample]`'s
   unaccounted 36% before any capture-remainder work.

## Fix plans per hotspot (with regression guards)

Guardrails inherited from the history above, applied to every item:
differential gate bit-identical; `nm -S` hot-size budget checked
before/after (16 KiB I-cache working set, coffeepot icachebench);
LOTUS A/B for instruction-visible costs, hardware log for
cache-visible ones; a named kill criterion per item (revert if the
hardware metric does not move, whatever the emulator says — the
PR #8 lesson).

1. **Remainder split first.** Add prof-only sub-counters around
   store lookup, `dl_key_diff`, and the record path inside the
   existing coarse sampler (same 1/64 sampling, no new probes on
   unsampled calls). Step 3 already measured lookup probing as a
   non-cost (listcache/fusehash both reverted: fusehash was
   *slower* in LOTUS) and rejected the state-version stamp shortcut
   (writer audit spans ~15 sites, stamps can false-hit across
   replays). Whatever the split shows is the only thing built.
2. **Live short-call decode.** Per-word work in `decode_words_impl`
   is: param-need sum (4 table reads), completeness branch,
   `rec_command` gate, `hot_command` dispatch, param advance.
   Coffeepot: specialise the common case, keep distinct executed
   bytes tiny. Plan: measure the loop's executed-byte footprint
   (`nm -S` on `decode_words_impl`+`hot_command` inlines) and the
   icache-miss counter once D10 lands on hardware; only then
   consider extending Step-2 whole-call dispatch to packed words
   whose ops are all in the already-fast set. Kill criterion:
   decode_words_impl footprint grows or HW icache misses rise.
3. **Replay STATE events.** ~1M `execute()` calls/window for
   absolute setters between blocks. Precedent that works here:
   pure-state prefix snapshots (`dl_state_replay`, GLB split at
   the last command word — "snapshot what repeats"). Plan:
   extend the pure-prefix acceptance to mixed lists' leading
   state runs only (blocks before the prefix stay live), gated by
   `dl_pure_mask`'s own proof, verified by `KJ_DL_VERIFY` and the
   cull-test inherited-state probe pattern. No change to event
   order for anything the mask cannot prove pure.
4. **Cull tests.** Memoise `box_visibility` per (entry, block,
   `s_clip_version`): the version already invalidates every cache
   keyed on the clip matrix (planes, slots), so a memo hit is
   sound by the same argument; static-camera frames (idle, menu,
   dialog) reuse one clip for thousands of blocks. Guard: counter
   first (hits/window in prof log) — if moving-camera frames
   dominate, the memo never hits and the item is dropped.
5. **Block append.** The index-rebase loop is scalar by
   necessity (frame ABI stores absolute indices); the vertex copy
   is 4-word streaming. Coffeepot memory-and-cache guidance says
   sequential streaming is already the right shape; the only
   lever is fewer appended vertices (culling, hotspot 4) — no ABI
   change without a measured copy share on hardware PMU first.
6. **Matrix ops (Defect 7).** As specified in the hot-path plan:
   product memo keyed on (op, params, effective source matrix),
   epoch bumped on every stack mutation including
   `dl_state_apply`. Trigger remains the hardware `[g3prof]`
   top-5 ranking; LOTUS ranks SCALE #3 / MULT_4x3 #5 already.
   `matrix_diff` is the gate fixture.
7. **Publish prepare (1.98 ms flat).** Split before fixing:
   sub-timers inside `renderer_prepare_frame` (prof-only, D8
   pattern) over `kj_tex_begin_frame` (texture compares ~26 KB/
   picture), `kj_g2d_begin_frame`, `kj_atlas_begin_frame`,
   `kj_text_frame`. The flatness across interior/street/menu
   says fixed per-publish work, not per-scene work — the split
   will name it. FrameEnd flush is ~90 µs measured (coffeepot
   flushbench) — explicitly not this bucket.
8. **Publish draw recording.** ~78 batches/picture against
   2.5 ms GPU P3D: per-batch citro3d setup dominates. Coffeepot
   renderer-architecture: batch by material first (already true
   in capture), avoid per-draw bind churn. Any change here is
   ordering-sensitive (depth/translucency) — treat as a renderer
   project with pixel-identical frame captures as the gate, not
   a micro-fix.
9. **Non-capture logic (8.8 ms).** Services are 27 µs; the rest is
   overlay game code (interior 2.2 ms vs street 8.8 ms says
   entity/script density). Attribution needs PC sampling:
   Azahar `gdbprof.py` precedent (found the crypto cost that
   patch 2006 then word-widened) — LOTUS GDB attach stops only
   at safe points (vblank spin), so it cannot sample. Do not
   instrument decomp overlays (Defect 9 avoidable); sub-timers
   in our frame loop around overlay phases are the acceptable
   intermediate step.
