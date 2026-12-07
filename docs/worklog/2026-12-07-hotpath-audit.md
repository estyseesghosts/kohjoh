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

## Detailed hotspot analysis (2026-12-07, hg-04 run 5 + LOTUS segments)

Budgets for scale: one 33.4 ms deadline = 8.95M ARM11 cycles at
268 MHz (coffeepot performance.md: 4.47M cycles per 60fps frame).
Steady street field at HEAD (hg-04 run 5, per picture): logic
35.1 ms ≈ 9.4M cycles, of which capture 26.3 ms ≈ 7.05M cycles in
FIFO handling; publish 11.3 ms. LOTUS segments (instruction model):
street idle logic 8.86 ms (capture sampled 6.97), walk 9.35 ms
(7.45), menu ≈ idle, interior idle logic 3.76 ms (capture 2.07,
non-capture 2.19). Interior is not the street problem.

### H1. Capture remainder: lookup + key compare + record (~36% of sampled FIFO ticks)

What: `[g3sample]` (1/64 calls sampled) over a field window:
total 74.6M ticks, decode 22.1M (30%), replay 27.5M (37%), and the
unaccounted remainder ≈25M ticks (36%) covering everything else in
`fifo_words_impl`/`NitroPort_GxFifoWords`: `dl_slot` hash+probe
(kj_g3_dl_store.c:46, multiply-xor hash, ≤8 probes over the
1024-entry array), pointer/count validation, `words_same` memcmp
on suspected misses, `dl_key_diff` field compares, `dl_make_key`
on misses, recording (`rec_command` per op, block open/close
checks, verts/idx/events memcpy at finalize), plus the sampler's
own overhead. Extrapolated ×64 over 517,200 calls/window this
bucket is ≈10 ms/picture across capture+publish phases — the
largest single slice, and the least split.

Why it is hot: 862 FIFO calls/picture. Even 200 cycles of
per-call overhead (hash, probe loop, branches, key compares on
the ~200 hits/picture) × 862 ≈ 172k cycles ≈ 0.64 ms; recording
misses pay word-count-proportional memcpys on top. The big-list
tail is worse: `words_same` memcmp is count×4 bytes (a 3081-word
list = 12 KB compare) and it runs on every suspected miss of
every large list before the key compare is even reached.

History guardrails: Step 3 measured this bucket's lookup part
directly (diagnostic build with hit-check short-circuited bounds
key matching + miss handling ≈160 µs/frame of capture in LOTUS)
and reverted two lookup optimizations (last-entry memo: no
change; fused double-hash: +4–5 µs/frame slower). The
state-version stamp shortcut was rejected in writing: replay
restores exit state without rewinding versions so stamps can
false-hit, and the writer audit spans ~15 sites the fixture does
not cover. Any remainder work that ignores those verdicts will
re-buy them.

Fix plan: (1) split the remainder with prof-only counters around
lookup / key-diff / record inside the existing sampler — no new
probes on unsampled calls (the PORT_NOW lesson: probes that
dominate what they measure). (2) Only then optimize the indicted
piece. (3) Gate: differential bit-identical, LOTUS capture delta,
hardware capture p50 — kill if HW capture does not move.

### H2. Live short-call decode (77% of calls)

What: `decode_words_impl` (kj_g3.c:3591) per packed word: sum
`need` over 4 opcodes from `s_param_count[256]`, completeness
branch, per-op `rec_command` gate, `hot_command` dispatch
(always_inline: VTX ops set `s_coord` then `fast_vertex`/
`submit_vertex`; TEXCOORD/NORMAL trivial cases inline; everything
else `execute()`), then param advance. `[dlcov]`: bypass words
small 1,219,200 + split 1,042,800 per window never reach the DL
cache; `[g3work]` live decodes 397,800/window. `[dltop]` (HW):
1–14-word live lists aggregate decode ticks rivalling the
biggest replay lists.

Why hot: it's the interpreter tax on the majority path, and its
working set competes for the 16 KiB I-cache with everything else
in the frame. Coffeepot `cpu-optimization.md` cites kohjoh's own
14.6 KiB decode loop (force-inlined vertex path) as the example
of an emulator-invisible cliff: CPI 1.1 within 16 KiB of distinct
code, 5.6 at 32 KiB, ~37-cycle miss penalty. `57e633c` shrank it
to ~2 KiB of loop; D5's helper outlining then grew the *called*
working set (decode 1428→1872 B + `set_normal_word` 2008 B in the
normal ELF) — the revert (`06ea335`) restored the baseline shape.

Fix plan: extend Step-2 whole-call dispatch (single complete
command, `fifo_words_impl`) to packed words whose opcodes are all
in the already-fast set (VTX/TEXCOORD/NORMAL/COLOR/BEGIN/END),
keeping matrix ops on the generic path (Defect 5 avoidable:
memoization candidate needs them centralized). Regression guard:
`nm -S` decode-loop footprint budget (loop + inlined handlers
must stay ≪16 KiB with headroom for submit/fast/texgen), PMU
icache-miss line once `9679888` is hardware-verified, gate
bit-identical. Kill criterion: HW icache misses or capture p50
rise, revert.

### H3. Same-words key-miss rebakes: 21 large lists/picture

What: `[g3work]` counts 12,600/window of lists ≥512 words whose
bytes are unchanged but whose key missed — geometry rebuilt for
state churn. Each pays full live decode + recording (rec hooks,
block bookkeeping, verts/idx/events memcpy into the entry) where
a hit would pay key-compare + block appends. D2's plan latch only
fires for *lit* lists (`lit && ++key_misses >= 2`, kj_g3.c record
path); unlit churn (tex_param/texm on non-baked entries — lists
whose texgen sources weren't captured, so `texgen_baked` stayed
false) rebakes forever. `[dlkey]` only prints first-diff fields
for lit misses, so the unlit majority is invisible today.

Fix plan: (1) prof-only diagnostic: extend the `[dlkey]`
first-diff print to large same-words misses regardless of lit
(cap already exists) — one hardware run names the field(s).
(2) Depending on the field: fix texsrc capture gaps (the
pending-source asymmetries between `fast_vertex` and
`submit_vertex` recording paths) or extend the plan escape to
unlit churn with the same 64-picture retry bound. Guard: gate +
HW `same_words_key_miss`/window counter must fall; kill if the
plan path's per-vertex cost (H2's loop) eats the gain — measure
`plan` calls and capture together, never one alone.

### H4. Replay STATE-event execution (~1M ops/window)

What: between blocks, `dl_replay_impl` executes STATE events via
`replay_exec` → `execute()` → `execute_body` switch: BEGIN/END,
material setters, viewport, attr-pending. `[g3work]` replay_ops
1.24M/window; LOTUS `[g3prof]` ranks BEGIN/END #1/#2 aggregate
(wrapper ~370 ticks/call inflates absolutes, counts are real:
326,770 calls each per LOTUS window). D6 shortcuts only
wholly-culled fixed-clip lists; every visible list pays all its
state events every replay, twice per picture (capture+publish).

Why hot: it's a switch dispatch + setter logic per event, and
the FlushP list alone re-executes 63 words ~105×/picture (prior
session: 6.42M sampled replay ticks/window for that one list —
the reason pure-state snapshots exist). Mixed lists (state runs
interleaved with blocks) get no snapshot help today.

Fix plan: pure-prefix snapshots for mixed lists — accept a
snapshot for the leading STATE-event run of a vertex list when
`dl_pure_mask` proves it pure (absolute setters only, reads
satisfied within the run), split at the first block-starting
event exactly as the GLB prefix split does. Restore via the
existing `dl_state_apply` (with its invalidations) and keep
executing from the first block onward. Guard: `KJ_DL_VERIFY`
replay-vs-live (it already verifies pure-state restores field by
field), the D6 fixture's inherited-state probe, LOTUS state
equality. Kill criterion: any verify mismatch or HW capture
rise.

### H5. Per-block cull tests (543,600 skips + 132,600 appends/window)

What: `replay_visibility`→`box_visibility`: 4 planes × int64
centre/extent math per block test. `cull_planes` itself is cached
per `s_clip_version`+view generation, but the per-block arithmetic
runs for every block of every partially-visible list (fixed-clip
wholly-inside lists skip tests wholesale; wholly-outside fixed
lists shortcut under D6). Coffeepot scene census: 72/124 batches
wholly outside one plane in Goldenrod — the remaining tests are
the straddling majority's per-block verdicts.

Fix plan: memoise per (entry, block, `s_clip_version`) — sound
by the same version argument the plane cache already uses.
Static-camera frames (idle/menu/dialog — most of play) reuse one
clip matrix across all lists, so hit rate should be high there
and ~zero while walking; add a prof hit counter first and only
keep the memo if static frames (the common case) actually hit.
Watch the u32 version wrap argument: the plane cache already
depends on it identically, so the memo adds no new correctness
assumption beyond the existing one. Gate: cull fixture hashes in
all four modes (cull/verify/uncached/no-cull) must stay equal.

### H6. Block append (copy 22% of replay ticks)

What: `dl_append_block` (kj_g3.c:2868): palette slot lookup,
batch match/open, per-vertex 4-word copy with matrix-id rewrite,
`vert_gmtx` store, per-index rebase `ix[i] = si[i] + v0`
(5.69M indices/window). `[g3sample]` block_copy_ticks ≈6M per
sampled window set, nested inside replay ticks.

Why hot: it's streaming work over ~95 KB/picture of vertex data
plus a scalar index loop — memory-bandwidth-shaped, not
branch-shaped. The frame ABI (absolute uint16 indices) forces
the rebase; pre-basing indices would change the renderer
contract for every consumer.

Fix plan: none structural until H5 reduces appends (every culled
block is also an un-copied block). If PMU dcache numbers indict
the copy streams after the D10 retest, revisit with
`KJ_G3_REPLAY_DIAG`'s per-stage ticks (palette vs copy vs state
vs tail) which already exist behind the diag define.

### H7. Matrix operations (unranked on hardware)

What: `mult_matrix`/`scale_matrix`/`translate_matrix` int64
fixed-point in `execute_body` (0x18–0x1C), plus `clip_matrix()`
recompute (16×16 mul) on first use after each clip change.
LOTUS `[g3prof]`: MTX_SCALE 482 ticks/call, MULT_4x3 952
(wrapper ~370 included), 164k–562k calls/window. Hardware share
unknown — Defect 7's memoization (product cache keyed on op +
params + effective source matrix, epoch bumped by every stack
mutation *including* `dl_state_apply` restores) is specified in
the hot-path plan and gated on the HW top-5 ranking. History
guardrail: `read_matrix` reads from registers for some ops, so
the key must cover the effective source, not just params — a
stale-product leak is a silent wrong-matrix bug the gate's
`matrix_diff` fixture exists to catch.

### H8. Publish prepare — flat 1.98 ms (hardware), 732 µs (LOTUS)

What: between `C3D_FrameBegin` and draw: `kj_gpu_quads_reset`,
`kj_atlas_begin_frame`, `kj_g2d_begin_frame`, `kj_text_frame`,
`kj_g3d_set_frame`, `kj_world_view_init_display`,
`kj_tex_begin_frame`. The last calls
`palette_generation_update`: up to 6 slots × 16 KiB `memcmp`
against shadow snapshots *every publish* (96 KB streamed through
a 16 KB D-cache, evicting capture's working set as a side
effect), plus `memcpy` on change. Flat across interior/street/
menu in both environments ⇒ fixed cost, not scene cost. Next
step is the D8 pattern one level down: prof sub-timers per
begin-frame call. Coffeepot's measured FrameEnd whole-heap flush
(~90 µs/frame, `flushbench`) is explicitly *not* this bucket —
compare first, as their renderer-architecture table says.

### H9. Publish draw recording — 8.6 ms CPU vs 2.5 ms GPU P3D

What: `kj_screen_draw` ×2: 3D batches 62,232/window ≈ 104/picture
each paying citro3d bind/draw setup, plus 2D quads 514,800 bg +
211,800 obj per window (~1,211 quads/picture in hitch lines) at
g2d 1.45 ms. GPU P3D is 2.53 ms/picture, PPF 0.50, PSC 0.31 —
the GPU starves behind CPU recording (`gpu_wait` 7 µs).
Coffeepot renderer-architecture: batch by material first
(already true in capture; `state skips` 183,696/window in the
draw layer shows bind dedup working). Any change here is
draw-order-sensitive: gate is pixel-identical held frames +
capture p50, treated as a renderer project, not a micro-fix.

### H10. Non-capture logic ≈8.8 ms (overlay update + hblank walk)

What: `[ds]` hardware: hblank walk 1106 µs/game frame
(`NitroPort_HBlankLinesOnce` in `kj_frame.c` publish path —
per-scanline handlers armed by the game), timer sync 36 µs,
sound pump 7 µs (services total `vb_svc` 27 µs), leaving
≈7.6 ms of overlay field update (scripts, entities, animation,
collision). Interior non-capture is 2.2 ms (LOTUS) — street
entity density is the multiplier. Attribution inside the
overlay does not exist yet and LOTUS GDB attach only stops at
safe points (verified live: every sample lands in the vblank
spin), so PC sampling must come from Azahar `gdbprof.py` (the
tool that previously found the crypto hotspot patch 2006 then
fixed) or frame-loop sub-timers around overlay phases.
Defect 9's avoidable stands: no instrumentation inside decomp
overlay code for this step.

### Cross-cutting: the unmeasured cache question

Every number above except PMU icache/dcache misses is now
counted. The original 2.9× hardware-vs-emulator gap (Defect 0)
is still attributed by hypothesis (16 KiB I-cache vs CITnLO's
1-tick/instruction model, status.md:162) because the main-thread
PMU line never fired on hardware. `9679888` fixes the enable
path; the next hardware log either shows `[perf] pmu main`
(misses per window, per capture ms) or the one-line
unavailable diagnostic. Until then, H2/H4/H5/H6 sizing stays
provisional — which is why each fix plan above starts with a
counter, not a change.

## hg-05 addendum (2026-12-07): PMU unlocks, release still unproven

`hg-05.log` holds three runs: `52aaa14-dirty` release (pre-revert,
D5 present), `06ea335-dirty` release (post-revert), and
`06ea335-dirty-prof` (post-revert + `9679888` PMU fix; git order puts
`9679888` before `06ea335`, so the stamp includes both).

1. **PMU works.** Nine `[perf] pmu main` lines; no unavailable
   line. Steady windows 5–10 (identical census every window):
   cycles 3.510–3.539 G, icache_miss 37.82–38.04 M,
   dcache_read_miss 37.75–37.85 M per 600-publish window =
   5.86 M cycles, 63,238 icache misses and 62,997 dcache read
   misses per picture. Coffeepot `icachebench` measured miss cost
   ≈36.5 cycles on O3DS: ≈2.31 M stall cycles/picture ≈39% of
   main-thread cycles (5.86 M/picture ≈21.9 ms at 268 MHz).
   `[sndpmu]` deltas in the same run (~0.58 M icache misses per
   9.4 s) bound any shared-counter audio contamination at ~5%.
   Ramp corroborates footprint scaling: icache 9.0 M (w2, 412 KiB
   retained) → 30.9 M → 35.0 M → 37.9 M steady (1688 KiB
   retained). The cross-cutting hypothesis above is now measured,
   not inferred — but at window granularity only; it cannot yet
   allocate misses to decode/replay/remainder/publish buckets.
2. **Steady state reproduced.** hg-05 prof windows 5–10 vs hg-04
   run 5 windows 7–14 on byte-identical census (517,200 calls,
   3,559,800 verts, 2,095,200 tris per window): logic 35.0 vs
   35.1 ms, capture 26.3 vs 26.3 ms flat, `[g3sample]` decode
   27.6% / replay 37.6% / remainder 34.8% (hg-04: 28.3/37.1/34.6),
   copy 24.8% of replay, pub_prep 2.02–2.05 vs 1.98 ms,
   hblank ≈1.10–1.14 ms/game frame. Publish moved +0.48 ms
   (11.81 vs 11.33) driven by pub_draw 9.25 vs ~8.45 ms median —
   layout noise class; do not chase it as a renderer signal.
3. **Release question NOT closed by this log.** Release builds
   strip all `[perf]`/`[frame]`/`[g3sample]` lines by design
   (0 in both release runs), so no numeric release A/B exists.
   The vblank-iteration rate (33.8/s pre-revert vs 59.1/s
   post-revert) is suggestive but confounded by 278–381 s silent
   tails (idle/sleep/input timing unknown). Prof capture is flat
   pre/post revert (26.3 both): the prof build cannot see a
   `PROFILE_OFF` layout effect — the PR #8 / `57e633c` failure
   class with the instrumentation build as the blind oracle.
   The owner's felt verdict on the post-revert release is the
   only datum that closes D5; if still slow, the queued D2
   plan-latching A/B is next, not more decode shaping.
4. **Per-hotspot status vs hg-05:** H1 remainder 34.8% mean —
   confirmed, still un-split (now known to contain stall time,
   not just instructions). H2 decode — NULL-src short groups
   9/20 dltop lines, 13.7 M of 16.0 M top-20 decode ticks;
   icache/picture baseline now exists as the kill criterion.
   H3 same-words 12,600/window steady, plan 0; dlkey still
   lit-only (68 lit-1, 0 lit-0 prints) — widen-diagnostic still
   owed. H4 top dltop line still the 63-word zero-copy list
   (~22% of replay ticks); verify its path (snapshot+tail vs
   vertex replay) before designing mixed-list prefix work.
   H5 cull memo — still counter-first; a memo table adds
   streamed data against a 63k-miss/picture budget, so PMU
   downgrades it below footprint/traffic fixes. H6 copy share
   unchanged; compulsory streaming lines (~3k/picture) vs 63k
   total read misses indict reuse distance, not the copy loop.
   H7 — no `[g3prof]` lines in hg-05 (wrong build); still
   correctly gated. H8 pub_prep flat 2.02–2.05 ms incl. title
   windows; pal compare exactly 38,400 KiB/window steady
   (64 KiB/picture, copy 0) — suspect strengthened, sub-timer
   split still owed. H9 pub_draw delta is layout noise until
   measured on a release-representative build. H10 hblank
   1.1 ms and non-capture ≈8.7 ms reproduced exactly.

Revised order: (1) owner felt verdict on post-revert release;
(2) remainder split counters; (3) pub_prep sub-timers;
(4) widen `[dlkey]` to unlit large misses; (5) only then
footprint/data-traffic fixes, each gated on icache+dcache
misses per picture not rising (baselines: 63,238 / 62,997).
