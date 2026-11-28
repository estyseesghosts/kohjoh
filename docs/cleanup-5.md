# Kohjoh `cleanup-2` — bounded investigative performance repair

**Target:** `estyseesghosts/kohjoh`, branch `cleanup-2`, inspected head [`abb32f53212c1d2d8beed0ead577e220ff00904e`](https://github.com/estyseesghosts/kohjoh/commit/abb32f53212c1d2d8beed0ead577e220ff00904e), 28 November 2026. **Target hardware:** Old 3DS, 268 MHz application CPU, normal 64 MiB application mode, 1× field mode, 30 distinct pictures/s with meaningful headroom. **Input:** newest HeartGold hardware log `heartgold-2.log`, *last* run, `ce513d3-dirty-prof`; earlier `ce513d3-prof` run is a comparison, not part of the last run. **Do not confuse the dirty binary with the subsequently committed `abb32f5` binary.** Its unpublished changes are not independently identifiable from the log.

**Controlling references:** [Coffeepot C style guide](https://github.com/estyseesghosts/coffeepot/blob/main/c-style-guide.md) (hereafter **C Guide**); [ARM11 CPU optimisation](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/cpu-optimization.md) (**CPU**); [PICA renderer architecture](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/PICA200/renderer-architecture.md) (**Renderer**); [frame pacing](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/PICA200/frame-pacing.md) (**Pacing**); [memory and cache management](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/memory-and-cache.md) (**Memory**); [Kohjoh's existing LOTUS A/B report](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/docs/cleanup-4-lotus-investigation.md) (**Prior A/B**). Follow their actual requirements; do not use their microbenchmarks as evidence that *this specific implementation* is faster.

## Mission, evidence, and boundaries

This is **one bounded repair pass**, not another unending profiling or decomposition campaign. Make actual algorithmic cuts that eliminate repeated work, validate correctness automatically, and keep/revert based on a few **end-to-end** hardware checks. The implementer owns investigation, source changes, build variants, regression checks, logs, and a written decision for every candidate. The user should not be required to hand-test every tiny experiment.

### What the last hardware run actually says

The final `ce513d3-dirty-prof` HeartGold session ran on **New 3DS hardware held at Old 3DS clock**, not an actual Old 3DS. Its steady heavy field is windows 3–14; windows 17–18 are a lighter field. Representative values below come from **window 3 and window 17 of that same final run**. The preceding sessions in the appended log must not be mixed into these measurements.

| Counter | Heavy field, window 3 | Lighter field, window 17 |
|---|---:|---:|
| `[gamecpu]` active logic+publish p50 | 46,258 µs | 27,546 µs |
| `[perf]` logic p50 | 35,485 µs | 18,217 µs |
| `[perf]` publish p50 | 11,389 µs | 8,028 µs |
| `[perf]` CPU G3D p50 | 5,954 µs | 4,200 µs |
| `[perf]` CPU G2D p50 | 1,450 µs | 1,446 µs |
| FIFO words / game frame | 35,096 | 16,758 |
| Display-list operations | 115,680 replays, almost all from cache | much less work |
| Draws / submitted picture | about 110 | 88 |
| Triangles / submitted picture | 3,918 | 2,166 |
| Presents skipped / 600 submissions | 274 | 0 |
| 2D atlas lookups / conversions | 0 / 0 | 0 / 0 |
| Completed GPU draw | approximately 4 ms | approximately 3 ms |

**Interpretation:** The heavy scene is consistently CPU limited, with severe G3 workload sensitivity. The new palette/atlas optimisation cannot affect a window with zero atlas work. GPU completion wait is effectively zero, so a GPU-only rewrite would attack the wrong resource. The game is running a DS simulation with a 30 Hz target and skipping picture production when late; that policy is a symptom-management mechanism, **not** the underlying source of overload. No LCD scanout timing is recorded—`[frame]` reports *submission* intervals. See [Kohjoh testing conventions](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/docs/testing.md) and [Pacing](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/PICA200/frame-pacing.md).

**Known but not yet proved:** Some display-list “hits” can still iterate over all events and reconstruct vertices; *which* heavy lists use this path remains to be classified. The combined size of `fifo_words_impl`, `execute`, and `fast_vertex` was historically ~15.5 KiB in normal builds, near the 16 KiB ARM11 instruction cache; that is **not** proof that all three execute concurrently or that misses dominate. The large win we seek is to stop rebuilding identical static model geometry, not merely shave a few instructions from a sampler. See [G3 engine](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_g3.c), [G3 storage/ABI](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_bridge.h#L95-L169), [Prior A/B](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/docs/cleanup-4-lotus-investigation.md).

### Non-negotiable rules for this pass

1. **Game correctness precedes speed.** Preserve the DS command stream's externally visible state, box/position tests and reads, matrix stack, material/light/texture state, primitive boundaries, alpha and shadow ordering, 1× viewport, 2× exact crop, legacy mode, both editions, audio, save handling, and per-frame animation. A skipped visual draw is not permission to skip game-visible geometry computations.
2. **No stereo implementation this pass.** But keep geometry in object space, separated from view/projection and final eye-specific uniform values, so it can be drawn for two eyes later. Do **not** bake the current view/projection into persistent positions, and do not duplicate static vertex storage per eye.
3. **A “cache hit” is not a performance result.** Count independent *work eliminated*: state execution, CPU vertex generation, CPU attribute generation, FIFO words/calls, copies, GPU draw calls, and bytes written. Classify hits by actual path, not a shared `s_dl_hits` counter.
4. **No broad rewrite.** Preserve `kj_g3.c` as owner of live DS geometry state and the existing frame bridge. Add small owner-defined structures only where necessary. Do not split hot loops into cross-translation-unit callbacks just to shorten files. C Guide [§4](https://github.com/estyseesghosts/coffeepot/blob/main/c-style-guide.md#4-files-and-modules-responsibilities-not-arbitrary-size-limits), [§12](https://github.com/estyseesghosts/coffeepot/blob/main/c-style-guide.md#12-state-initialization-and-globals), [§15](https://github.com/estyseesghosts/coffeepot/blob/main/c-style-guide.md#15-optimize-with-evidence-not-folklore).
5. **Every experiment gets a reversible boundary.** Work on `perf-repair` from the checked SHA, with one commit per independent algorithmic change; keep the former version reproducible. Temporary compile-time A/B switches belong only in diagnostic builds and must be removed or fully documented at the end. Never leave a rendering-correctness shortcut enabled by default.
6. **Automate evidence, not ceremonies.** Do not request a manual hardware run for every candidate. The agent performs host differentials and LOTUS correctness checks locally. **Two planned user hardware checkpoints** are enough for the main work: after CPU/vertex changes, and after coherent persistent-scene changes. One final smoke/acceptance run may replace the second checkpoint if they coincide. If the first group fails to show meaningful improvement, stop and revise before spending another full phase.
7. **Avoid contaminated builds.** Use clean, separate output directories for each variant. Check the generated `.build-info.txt` and ELF, verify patch stack freshness, ensure there is no stale NitroSDK/NitroSystem archive fallback. `ce513d3-dirty-prof` and `abb32f5-prof` are not assumed identical. [Build instructions](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/docs/building-windows.md), [build driver](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/tools/game/hgss_game.py).

### The performance bar

The **first** required outcome is a sustained 30-submission/s cadence with no steady-state producer skips in demanding Goldenrod 1×, normal build, and no correctness regression. **That alone is not sufficient.** Adopt a **stretch engineering acceptance target**, not a claimed existing measurement: approximately **25 ms or less p95 active logic+publication**, and **30 ms or less p99** on an equivalent steady heavy-field workload, leaving headroom for variability and future stereo. If real hardware repeatedly cannot reach this, report the measured gap and continue with the next bounded lever; do not relabel 29.9 fps with a 33.2 ms p95 as “ample headroom.” Per-frame tails and visible motion matter; scene transitions/loading are judged separately. For future stereo, CPU reuse and low draw-command count matter as much as current mono GPU time.

Normal builds decide **player smoothness**. A single low-overhead diagnostic/cadence variant may be used to record 600-frame counters with negligible instrumentation; the full `HGSS_PROFILE=on` binary is for attribution only. Do not add raw sampled FIFO ticks to `[gamecpu]` wall times, or call LOTUS guest microseconds Old 3DS timings.

---

## Phase A — Freeze the evidence and cut genuinely repeated CPU work

### Task 01 — Freeze a clean reference, preserve a real rollback, and define one small benchmark protocol

**Grounding:** [build flags/`-O2` and `HGSS_PROFILE` in `tools/game/hgss_game.py`](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/tools/game/hgss_game.py#L211-L293); [sequential variant builder](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/tools/game/build_variants.py); [profiling semantics](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/docs/testing.md#L90-L124); [C Guide §15/§17](https://github.com/estyseesghosts/coffeepot/blob/main/c-style-guide.md#15-optimize-with-evidence-not-folklore); [CPU §hardware PMUs](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/cpu-optimization.md#hardware-performance-counters).

**Instructions:**

1. Record the exact branch SHA, current uncommitted status, toolchain revisions, patch count, edition, config (`field_scale=1x`, legacy text), device model, application mode, and clock/L2 state. Create an isolated worktree or branch **without altering the source in the user's other checkout**. Record a literal SHA, not just `cleanup-2`.
2. Build HeartGold and SoulSilver **normal** variants, followed by diagnostic variants, sequentially. Verify each output's build-info/ELF. Scan all build logs for compiler/linker errors, stale archive fallback, and mismatched flags. Use the existing `tools/game/build_variants.py`; do not reinvent build orchestration.
3. Save one immutable baseline package with the exact normal ELF, `.3dsx`, SHA-256 and build-info for each edition. Include the current `heartgold-2.log` in a read-only evidence directory or reference its unchanged hash. Preserve the old binary for instant rollback.
4. Define a **single** hardware comparison protocol to reuse at each checkpoint: same saved Goldenrod position/camera, no scripted input, no CPU speedup, 1× mode, at least three settled 600-submission windows, steady audio; record actual model (N3DS-underclock is not an O3DS certificate). Also record a lighter field control. Make the user perform only this protocol, not a growing collection of per-op timing experiments.
5. If normal builds do not expose submission counters, add an **optional cadence-only diagnostic** limited to one increment per submitted picture, per skipped picture and per game frame, plus one summary per reporting window. Do not enable `KJ_G3_PROFILE`, per-op `svcGetSystemTick()`, log every frame, or use an input script; scripts disable skipping. Run a clean normal build as a visual cross-check.
6. Write an acceptance sheet recording baseline median/p95/p99 active work where available, submission intervals, skipped-presents, audio underruns, crashes, peak memory, plus how each candidate will be compared. Never enter invented normal-build timings simply because only the full profile build has `[perf]` lines.

**Deliverables:** `docs/perf-repair/00-baseline.md`, verifiable two-edition artifacts/manifests, a one-command native/LOTUS smoke runner or documented existing commands, fixed benchmark protocol, and a revert branch/tag. **No substantive renderer change in this task.**

**Avoidables:** Reusing incremental objects across changed macros, merging appended run logs, treating `-dirty` as a source revision, demanding the user repeat many microbenchmarks, trying to compensate by speeding the New 3DS, or changing frame pacing to fabricate frame rate.

**Regression traps / gate:** The build driver can link old vendored archives after a failure; inspect `vendored library build failed`, not only the exit code. Workloads with scripted input disable present skipping. LOTUS's host scheduling and missing PMU implementation are *not* valid timing comparators. **Gate:** source SHA and both clean normal builds proven; otherwise stop.

### Task 02 — Make G3 accounting truthful and identify exactly which hit paths are hot

**Grounding:** [`fifo_words_impl`, `vertex_plan`, `dl_replay_impl`, `dl_state_replay` in `kj_g3.c`](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_g3.c#L2817-L2904); [G3 diagnostics](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_g3_diag.c#L18-L100); [internal entry kinds](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_g3_dl_internal.h#L91-L133); [C Guide §1/§13/§15](https://github.com/estyseesghosts/coffeepot/blob/main/c-style-guide.md#1-rules-and-priorities); [CPU: avoid high-overhead hot probes](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/cpu-optimization.md#hardware-performance-counters).

**Instructions:**

1. Before changing the algorithm, inspect all paths incrementing `s_dl_hits` / `DLC_HIT`. Record whether they: (a) restore a state-only snapshot, (b) replay retained geometry blocks, (c) run `vertex_plan()` and rebuild vertices, or (d) only reuse a command plan. Identify possible overlapping branches and be precise about whether counts mean *list calls*, *words*, or *frames*. `dlplan` reporting zero is **not** proof that no GPU-lit vertex plan executed; confirm where that counter increments.
2. Add a **small, compile-time gated, aggregate** `g3work` census for those mutually exclusive paths: calls, words, emitted vertices/indices, number of `hot_command`/`replay_exec` operations, block appends, block-culling skips, and successful whole-list reuse. Accumulate integers at decision points; do not perform syscalls or timestamp reads for every opcode, vertex, batch or lookup. Reset once per reporting window using existing capture/reset/log ordering in `kj_frame.c` and `kj_g3_diag.c`.
3. Report two denominators explicitly: per **game frame** and per **captured/submitted picture**. In the last log 600 pictures span more than 600 game frames because of producer skips. Never compare `FIFO words/game frame` directly with `draws/picture` as though the denominators match.
4. Audit the geometry classification for `KJ_G3_GPU_LIGHTING` and `e->gpu_lit/e->gpu_churn` and identify whether the 1,046/1,065-word entries really execute `vertex_plan`, or take a different cached path. **Do not assume that from `hits=16` and `copy_bytes=0`.** The source has multiple hit paths and the correct decision requires the actual flags and caller sequence.
5. Add native fixtures that trigger each path deterministically; verify counters under cached, uncached, CPU-lighting and verification modes. Compile the counters entirely out of `HGSS_PROFILE_OFF` or a narrower diagnostics define, with no new branches left in the hot normal path.

**Deliverables:** a short `01-g3-path-census.md` with one table of counted paths and what each counter *means*; additive/mutually exclusive counter invariants; tests in `tests/native/`; a single log line in the diagnostic build; normal ELF-size comparison.

**Avoidables:** Another detailed timing infrastructure, 1-in-64 extrapolated samples presented as millisecond savings, per-command tick reads, rewriting `kj_g3.c`, or retaining diagnostic BSS/table growth in the release binary.

**Regression traps / gate:** Nested timers and game-thread audio preemption make wall-time attribution non-additive. Preserve the differential result and queue/reset behavior. **Gate:** classify the expensive lists correctly and keep normal size and output essentially unchanged, or remove the instrumentation and proceed with existing evidence.

### Task 03 — Resolve the actual heavy producers and classify immutable versus dynamic assets

**Grounding:** [DMA/GXFIFO forwarding in `src/compat/nitro/src/port_dma.c`](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/compat/nitro/src/port_dma.c); [NNS global flush patch `0306`](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/patches/NitroSystem/0306-g3d-batch-global-state-for-the-port-and-omit-empty-F.patch); [field producer patch `2007`](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/patches/pokeheartgold/2007-Skip-discarded-field-and-title-scene-producers-while.patch); [LOTUS verified symbolization](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/docs/cleanup-4-lotus-investigation.md#L18-L51); [C Guide §14/§15](https://github.com/estyseesghosts/coffeepot/blob/main/c-style-guide.md#14-separate-the-game-from-the-hardware); [Renderer: retained vs immediate](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/PICA200/renderer-architecture.md#retained-or-immediate-rendering).

**Instructions:**

1. Resolve **new-log** callers against the ELF *from that build*, or rebuild the latest code and capture matching addresses. Prior LOTUS symbol names from a different build are suggestions, not conclusive mappings. The new hot list includes the 63-word source `0x6b52f0` (`0x570098` caller), 1,046-word source `0x19285b4`, 1,065-word `0x1908e84`, 5,201/5,204-word scenery, short calls from `0x572cec`, plus DMA-wrapper caller `0x58e8e8`—use the exact build's maps before assigning names. Distinguish a FIFO **data/source address** from a **function address**.
2. Follow each hot producer through the patched decomp: `FieldMap_Render3D`, `MapLoadManager_RenderLoadedMaps`, NNS SBC model functions, `NNS_G3dGlbFlushP`, `MI_SendGXCommand*`/DMA bridge. Keep notes about whether the producer is field map terrain, map prop, animated character, billboard, camera/state setup, a game-visible BOX_TEST, or a transient particle/effect.
3. For each candidate record **all source dependencies** needed to reuse geometry: model and animation identity, immutable vertex/index bytes, command-layout changes, position/vector/texture matrices, material and palette, `NORMAL` and lighting context, texture-generation mode, viewport, transparency, primitive continuation, source resource generation, and scene/map-cell generation. Document which dependencies change in Goldenrod *and why*. Stable source-pointer address alone is insufficient; addresses are reused on asset unload/reload.
4. Produce a concise eligibility table: **A** immutable shape/indices with per-frame transform only; **B** shape stable but shader/texture-generation/material state dynamic; **C** CPU state/tests or animation must execute; **D** unknown—always use baseline. Identify exactly **one A or tightly bounded B model class** for the first implementation. If no class is provably safe, return to the simpler GPU-lit fast path in Task 04 instead of implementing speculative static retention.
5. Record why 1× exposes additional geometry: [world view extents](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/graphics/world_view.c) are a wider frustum and [map residency patch `2013`](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/patches/pokeheartgold/2013-field-report-map-residency-to-the-3DS-port-SDK.patch) shows four loaded cells. This is real desired content; **do not erase it to obtain 30 fps**.

**Deliverables:** `02-hot-model-inventory.md`: exact ELF/build SHA, symbolized paths with game/NNS call sites, one eligibility class per hot asset, invalidation dependencies, and selected first candidate. Include a “rejected/unknown” column.

**Avoidables:** Treating all retained lists as static, guessing function identities from one source address, treating `texm` changes as harmless, caching animations as scenery, touching game simulation, or broad source edits before the inventory exists.

**Regression traps / gate:** Real DS geometry test operations must still mutate/query exactly as before; matrix stacks and NNS SBC state are live even if geometry appears static. Build-generated `build/upstream` is not the source of record; commit necessary game modifications as narrowly scoped patches in `patches/pokeheartgold`/`patches/NitroSystem`, then bootstrap and check patches. **Gate:** at least one safe candidate with a specific source and invalidation contract.

### Task 04 — Cut repeated vertex-plan construction while retaining live lighting and texture semantics

**Grounding:** [`vertex_plan` and `compile_vertex_plan`](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_g3.c#L3449-L3559), [`fast_vertex`, live `texgen`, command dispatch](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_g3.c#L1770-L1965), [dependency/key model](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_g3_dl_internal.h#L24-L36), [prior stable-lit-baking work](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/docs/worklog/2026-11-15-hardware-cuts.md), [C Guide §13/§15](https://github.com/estyseesghosts/coffeepot/blob/main/c-style-guide.md#13-data-oriented-design-without-sacrificing-clarity), [CPU: compact instruction paths](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/cpu-optimization.md#keeping-the-hot-path-small).

**Instructions:**

1. Start **only** with the specific hot lists established by Task 03. Explicitly determine whether they take `vertex_plan`, normal `dl_replay`, or live decode. If they do not take `vertex_plan`, do **not** “optimize” `vertex_plan` on a guess; adapt to the actual hot path.
2. For a repeated vertex-plan list, separate the **immutable decoded geometry** (vertex op layout, original coordinates, index topology, constant normals when safe) from **live inputs** (matrix stack, current position/vector matrices, lighting context, live texture matrix, `TEXCOORD`, material/polygon attributes, primitive carry). Cache the former once, then apply only the latter per frame. The existing `e->events`, `e->coords`, and `dl_block` records may be reusable; avoid a second unrelated duplicate cache.
3. Prototype one of these **in escalating order**, stopping at the first safe effective result: **(a)** compile a more compact, fixed sequence of cached operations so repeated opcode parsing disappears; **(b)** reuse completed index/topology and immutable vertex bytes while writing only truly dynamic attributes; **(c)** for an eligible class, let the existing GPU-lit shader/matrix palette handle dynamic position/lighting, with dynamic texcoord calculation limited to cases that need it. This is a *geometry cache*, not permission to replay the previous frame's pixels.
4. `texm` is explicitly seen changing in the previous diagnostic run. Check whether DS texgen mode uses *incoming coordinates*, *normals* or a changing texture matrix. Preserve the original 12.4 texture-coordinate result and saturation/truncation behavior. A GPU texgen extension is **optional only if exactness can be proved** in the project's PICA oracle; otherwise keep CPU texgen on those vertices and reuse only topology/other fixed work.
5. Keep `BEGIN`/`END`, strips, quads, shared vertices, `s_prim_verts`, `s_strip_parity`, palette indices and `e->exit` semantics exactly intact. A list with an open primitive or dependent incoming coordinates stays on the baseline path. Ensure current `s_capture_scene` and captured-frame storage semantics remain valid.
6. Do not add `malloc`, a virtual dispatch, hash computation or a function-pointer call for every vertex. Favor bounded arrays and one pass with predictable branches. Inspect normal `nm -S` sizes after each meaningful code change.
7. A/B at the **whole-frame** level in LOTUS with same scene and binary flags, compare counts of *vertices reprocessed* and *actual CPU stage medians*. A drop in sampled replay ticks without a drop in meaningful work or stage time is insufficient. Keep the exact reference path behind a temporary test define until verified; delete unnecessary options before final merge.

**Deliverables:** one isolated geometry-plan improvement; a measured reduction in live per-vertex work and no differential output change; extended `g3_lighting_test`, `g3_state_test`, `g3_cull_test`, and `check_hotpaths.py` coverage, including mutated `texm`, camera, material, normal and colour; an A/B decision note.

**Avoidables:** Dropping lighting dependencies from `dl_key_matches`, storing final texture coordinates for animated texgen, treating any NORMAL as automatically static, moving texture generation into an imprecise shader, or growing a generic interpreter for the new cache.

**Regression traps / gate:** `KJ_G3_GPU_LIGHTING` is enabled by default unless `KJ_G3_CPU_LIGHTING` is set; test *both*. A “baked” colour may depend on vector matrices or enabled lights and therefore not be reusable. GPU lit vertices encode lighting/normal bits in `mtx`; preserve packing and mapping. **Gate:** either end-to-end workload and source-level work both improve, or revert and document why the path was not viable. Don't carry a neutral experiment forward.

### Task 05 — Compress repeated NNS state work without skipping required DS side effects

**Grounding:** [`dl_state_replay` and pure-prefix snapshot](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_g3.c#L3164-L3210), [NNS patch `0306`](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/patches/NitroSystem/0306-g3d-batch-global-state-for-the-port-and-omit-empty-F.patch), [state differential fixture](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/tests/native/g3_state_test.c), [C Guide §5/§15](https://github.com/estyseesghosts/coffeepot/blob/main/c-style-guide.md#5-functions-make-the-sequence-obvious), [CPU: state/input cache costs](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/cpu-optimization.md#memory-access-patterns).

**Instructions:**

1. The 63-word `NNS_G3dGlbFlushP` path is **already** packed into one FIFO call when safe and already uses a cached pure prefix. Do not repeat that old repair. Identify what it *still* does on a hit: prefix content check, `replay_apply()` of matrix/light/material state, last-tail `replay_exec`, and invalidation/state propagation.
2. Work out the exact **writes and reads** of that snapshot: matrices, four light vectors/colors, material, flags, textures, viewport, transformed light products and tests. Model this as a function with explicit entry state, mutations, and exit state. Any no-op bypass must preserve **all outputs seen by the next model or a game-visible test**, not merely current pixels.
3. If Task 02 shows this still occupies a substantial end-to-end share after Task 04, implement a narrow deduplication of *provably identical* updates, preferably using versioned dirty fields already present in `kj_g3.c`. A candidate may avoid recalculating dependent products if the exact inputs have not changed; it must still restore externally visible state when the preceding model modified it. Do **not** skip the whole global-state list on source-pointer equality.
4. Use the existing `g3_state_test.c` mutations: changing camera between two identical command lists, changing active/pending lights, flipping polygon attributes, changing incoming colour, and reading a test result after the list. Extend only missing cases; require equality of full state plus rendered hash under cached, uncached and CPU-light modes.
5. If static-scene retention in Phase B eliminates most of these calls, close this task without additional work. Do **not** spend a large pass saving 0.2 ms while the scene still costs 46 ms.

**Deliverables:** either a narrow, fully verified state-command reduction with frame-level workload evidence, **or** a documented “superseded / no safe gain” decision. A bounded task may legitimately end in a revert. Preserve the working pure-prefix optimization.

**Avoidables:** Restoring stale snapshots, missing lighting cache invalidation, treating `NNS_G3dGlb.flag` as the entire state, removing DS writes that precede tests, adding flags that modify the user's game behavior, or optimizing from a single `dltop` sample.

**Regression traps / gate:** Source equality is not current-state equality. Snapshot state is conditional on the prefix **and all dependencies**, and the last command word varies per model. **Gate:** change must be observationally equivalent and make measurable nontrivial whole-frame progress; otherwise revert promptly.

### Task 06 — Audit and reduce the actual ARM11 hot instruction footprint

**Grounding:** [`hot_command` and `fast_vertex`](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_g3.c#L1770-L1965); [`execute`, `fifo_words_impl`, live replay](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_g3.c#L3561-L3745); [normal function size record](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/docs/code-cleanup-acceptance.md#L169-L181); [C Guide §4/§15](https://github.com/estyseesghosts/coffeepot/blob/main/c-style-guide.md#15-optimize-with-evidence-not-folklore); [CPU: 16 KiB I-cache cliff and branch costs](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/cpu-optimization.md#keeping-the-hot-path-small).

**Instructions:**

1. Save a sorted `arm-none-eabi-nm -S --size-sort` list of every relevant **normal ELF** function before editing: `fifo_words_impl`, `execute`, `fast_vertex`, G3 matrix helpers, `dl_replay_impl`, `dl_state_replay`, `vertex_plan`, `dl_key_matches`, NNS SBC routines, `Transfer`, and `kj_g3d_draw`/`draw_batch_direct`. Supplement with a small call graph/disassembly of the **paths actually taken** in Task 02; do not add unrelated function sizes and call the sum a simultaneous working set.
2. Look for repeated function-pointer dispatch, large `switch` bodies traversed in tight loops, excessive inlining, per-vertex fallback checks, LDR/STR spilling to stack, branch chains and compiler helper calls. Inspect `objdump` for `__aeabi_*`, Thumb/ARM interworking, and other unwarranted expensive operations.
3. Make one narrow structural change that actually **removes active instructions or reduces the working set**: pull cold error/rare-op logic out of the most common path, create a compact specialized handler for a proven common short-command class, or fold repeated validation into once-per-list checks. Don't blindly force-inlining or mark everything `noinline`—both can worsen I-cache misses. Prefer ordered, direct calls over per-command indirect dispatch when correctness permits.
4. Keep the generic decoder as the reference for uncommon commands, split FIFO calls and tests. Do not reorder stateful commands or batch across barriers. Preserve exact fixed-point rounding, matrix stack errors, lighting, polygon attributes and command `0x50` behavior.
5. If one targeted Old 3DS counter run is possible **as part of Checkpoint A**, read application-thread instruction-cache misses/fetch stalls and CPI; ensure audio's PMU measurements are not mistaken for game-thread counters. Otherwise treat instruction-cache impact as a hardware hypothesis and judge by normal game smoothness. Do not ask for a series of independent PMU probes.
6. Record source change, hot-function sizes before/after, byte-identical or reference-hash differential results, active workload, and any compiler warning. Reject a change that shrinks a function but adds an extra call/branch on every vertex or worsens end-to-end timing.

**Deliverables:** annotated before/after normal ELF hot-code map and one coherent compact-hot-path candidate or an explicit refusal to alter a path without evidence. A successful task cuts **real work** and reduces footprint while retaining correct output.

**Avoidables:** Handwritten assembly as a first move; increasing `-O3`; modifying whole-game optimisation; assuming 16 KiB footprint means an automatic 5× slowdown; using LOTUS as I-cache authority; replacing known hot loops with a virtual/object-oriented abstraction.

**Regression traps / gate:** Coffeepot's I-cache cliff was measured with synthetic straight-line code, not Kohjoh. The old acceptance sizes may differ in the exact new build; remeasure. Preserve both normal/profile builds and host `-O2` differential outputs. **Gate:** keep only a change with a credible instruction/branch reduction and no sign of harmful code growth; hardware Checkpoint A decides the actual speedup.

### Task 07 — First hardware checkpoint: keep useful Phase A changes or stop

**Grounding:** [frame scheduling in `src/app/main.c`](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/app/main.c#L94-L131), [capture/skip policy in `renderer.c`](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/graphics/renderer.c#L86-L102), [game frame bridge](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_frame.c), [C Guide §15/§17](https://github.com/estyseesghosts/coffeepot/blob/main/c-style-guide.md#15-optimize-with-evidence-not-folklore), [Pacing: skip picture, keep tick](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/PICA200/frame-pacing.md).

**Instructions:**

1. Package **one** cumulative Phase A candidate (Tasks 04–06, only changes that passed native/LOTUS correctness); package matching baseline in the same build mode. Confirm same compiler flags, edition, 1× mode, pack, ROM-derived assets and save.
2. User hardware action: one standardized **normal-build** Goldenrod observation, heavy and lighter control, optionally the lightweight cadence binary. Avoid `HGSS_PROFILE=on` as the primary speed test. If any extra diagnostic is required, run one full-profile build only after a real effect or a regression needs explanation.
3. Compare actual counts and experience: sustained two-refresh submission intervals, skipped presents, repeated scenes, responsiveness, animation/tile popping, audio underruns, crash, and peak memory. When full-profile numbers are provided, compare `[gamecpu] active logic+publish` **per game frame** and record the corresponding number of submitted pictures. Never sum overlapping stages.
4. If performance improves clearly and consistently, preserve Phase A as one known-good milestone. If it is **within the log's run-to-run noise**, revert weak candidates and write the failure reason; do not polish them further. If there is a correctness regression, stop immediately and bisect the bounded commits. No argument from fewer sampled ticks substitutes for actual improvement.
5. Decide whether Phase B static retention is still justified (it probably is if heavy Goldenrod remains far from the target). Carry only proven Phase A improvements forward; do not start Phase B on a dirty, unverified branch.

**Deliverables:** `07-phase-a-decision.md`: exact candidate/baseline SHAs, clean build identities, work eliminated, observed hardware outcome, keep/revert/uncertain status for each change, remaining gap. **This is the first of only two planned hardware performance checkpoints.**

**Avoidables:** One user's anecdotal impression replacing an objective submission trace when one is available; comparing different locations/versions/clock modes; turning off frame skip or audio to gain FPS; claiming N3DS-underclock is O3DS validation.

**Regression traps / gate:** A log window can contain 600 pictures but 800–900 game updates. A frozen player location still allows NPC movement and time-based animation. Stage medians overlap; missing normal-build probes are not zero-cost proof. **Gate:** no unverified Phase A code crosses into Phase B.

---

## Phase B — Stop translating the same static field meshes every picture

**Phase B is the main architectural cut.** Implement it only for a **proven immutable class** established in Task 03. Its goal is to bypass repeated *CPU reconstruction* of that class, not to bypass simulation or game-visible DS commands. This is a narrow retained-geometry path with fallback, not a new rendering engine.

### Task 08 — Define an exact static-mesh cache contract and a memory budget before allocating anything

**Grounding:** [G3 ABI `kj_g3_vertex`, `kj_g3_batch`, `kj_g3_frame`](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_bridge.h#L105-L165); [double-buffered frame storage](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_g3.c#L537-L681); [renderer-owned linear allocations](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/graphics/renderer.c#L55-L81); [G3 6 MiB arena](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_g3_arena.c); [C Guide §6/§7/§8/§14](https://github.com/estyseesghosts/coffeepot/blob/main/c-style-guide.md#6-lifetime-and-ownership-are-part-of-the-api); [Memory: ownership, residency and GPU synchronization](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/memory-and-cache.md#buffer-lifetime); [Renderer: static retained commands](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/PICA200/renderer-architecture.md#retained-or-immediate-rendering).

**Instructions:**

1. Specify a `static_mesh` contract **before implementation**. Cached payload: immutable **object-space** packed vertices (`kj_g3_vertex`, 16 bytes), index topology, bounded material-group metadata, immutable attribute/texture identity where proven, source generation, and validity fingerprint/typed key. Dynamic payload: current frame's camera/clip matrices, per-instance transform, texture generation or lighting values if they can change, stencil/window/depth and draw ordering. Never cache final screen-space positions or the 1× projection.
2. Choose ownership: one explicitly named **renderer-owned** static mesh store with a constrained interface to G3 producer and G3D consumer; no global untracked pointers into `s_buf[2].verts` or `indices`. A double-buffered frame pointer is **not persistent storage**. Cache entries must own their buffers until no submitted GPU work references them, with a documented shutdown/eviction path.
3. Account memory in bytes. Use the current real Old 3DS linear/ordinary heap budgets; preserve the existing dynamic vertex buffers, targets, atlas, texture cache, audio, and 6 MiB DL arena. Set a **conservative fixed capacity** from measured free memory (not an invented universal figure), tracked high-water mark and a deterministic fallback on exhaustion. Avoid transient allocation spikes when entering/exiting maps.
4. Key an entry by resource identity **and generation**, not raw pointer alone. Required invalidation events must include map unload/reload, changed model data, changed display-list bytes/layout, morph/shape animation, texture animation where vertices/UVs depend on it, lighting/material dependency changes beyond the retained contract, and invalidation of any GPU object. If generation or dependencies are unknown, render via the old path.
5. Specify how gameplay-visible operations are represented. A cached visual mesh may not replace live `BOX_TEST`, matrix stack reads/writes or other DS register effects. Explicitly document a **shadow-state replay/continuation** mechanism or prohibit producer bypass when those effects occur. No hidden “looks the same” exception.
6. Add arithmetic checks before allocation and writes, `count <= capacity` after every append, correct alignment/cache handling for GPU reads, and a single transactional create/evict/destroy path. Reuse the existing style and debug logging. No per-frame malloc/free. A cache failure must not poison the prior known-good mesh or the live decoder.
7. Explicitly consider eventual stereo: one object-space mesh resident once, two independent view/projection uniforms later; no cached eye-specific vertices, scissor, or clipping decisions. The mono pass must not make that harder.

**Deliverables:** `08-static-mesh-contract.md`, private types/interfaces, capacity/ownership diagram **in text**, invalidation/negative-cache policy, and host tests for allocation failure, overflow, generation reuse, stale content, missing resources, and shutdown. A hard maximum resident size must be enforced.

**Avoidables:** Heap allocations inside `dl_replay`; a 1,024-entry full-state duplicate store; moving all of `kj_g3.c` into a new “manager”; VRAM-only storage without a writable upload/staging path; pointers to old frame vertices; permanently pinning every visited model; caching translucency without a stable ordering contract.

**Regression traps / gate:** On a normal Old 3DS, code+data and 32 MiB-ish linear allocations compete for restricted process memory; the New 3DS can hide a memory failure. GPU use survives CPU submission; `C3D_FrameBegin` of the next frame marks prior completion under the current Citro3D frame loop, not mere successful `C3D_DrawElements`. See Memory cache/transfer rules. **Gate:** entry lifetimes and fallback proved in host tests before allowing any real model to use them.

### Task 09 — Cache one real immutable map model at the producer boundary, without dropping state changes

**Grounding:** [field producer skip hook `FieldMap_Render3D`](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/patches/pokeheartgold/2007-Skip-discarded-field-and-title-scene-producers-while.patch); [map-slot traversal patch](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/patches/pokeheartgold/2013-field-report-map-residency-to-the-3DS-port-SDK.patch); [DMA geometry path](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/compat/nitro/src/port_dma.c); [G3 event/block capture](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_g3.c#L2817-L2904); [C Guide §4/§14/§15](https://github.com/estyseesghosts/coffeepot/blob/main/c-style-guide.md#14-separate-the-game-from-the-hardware); [Renderer: retained geometry](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/PICA200/renderer-architecture.md#retained-or-immediate-rendering).

**Instructions:**

1. Choose the concrete **class A** scenery object from Task 03. Begin with **one model/one loaded-cell class**, not all four cells, every prop, every model, or every scene. Make a narrowly named port hook in the patched game/NNS call site that reports stable model resource identity/generation and the exact draw boundary. Store game-side patch edits in `patches/pokeheartgold` or `patches/NitroSystem`, not only in generated `build/upstream`.
2. First implement an **observe-only** mode: capture the model's DS FIFO sequence and show it produces identical static vertex/index shape over moving camera frames while the expected per-instance matrices change. Use the existing `dl_key_matches`, input dependencies and recorded `dl_block` structures as reference. Identify any tests/reads/interleaved state so that “render static mesh” is never confused with “omit DS commands.”
3. Install a content-derived, generation-aware static mesh entry *once* at first eligible encounter; on later encounters, emit a **retained-geometry reference** and apply only required live state. Retain the exact temporal placement among dynamic sprites and other batches. The producer must still execute gameplay-visible model/update/test work, but should not regenerate vertex-position/primitive data when there is no new information.
4. Where the original NNS producer would have updated state needed for subsequent model draws, replay that state **without reconstructing the mesh**, using the existing live DS command semantics as an oracle. On any uncertain side effect, dynamic transform, write-back, open primitive or interleaved state command, **fall back before making a partial mutation**. Don't execute cached and live paths twice.
5. Explicitly separate “asset is loaded” from “asset is visible.” Four map cells staying resident does not mean every model in each must draw or that all are inside the widened 1× frustum. Do not change the map loading policy in this task.
6. Compare exact same-frame output in LOTUS and native differential tests for at least: stationary Goldenrod, camera pan, walking boundary, entering/exiting a building, reloading the cell, changing a map prop, and an unrelated game-visible BOX_TEST. Keep `debug` bypass features off during final comparisons.
7. Run a short local workload census. If the intervention still emits almost the same FIFO words, traverses identical SBC state, and rebuilds the same CPU vertices, it hasn't achieved the architectural goal; do not extend it to more models. Fix the boundary or revert it.

**Deliverables:** one class-specific retained producer path with a strict fallback; a source/asset generation key; a demonstrated reduction in model-specific **vertex-generation and FIFO work**; tests and frame captures; a patch-stack update; a short decision on whether to extend the class.

**Avoidables:** Replacing `MapLoadManager_RenderLoadedMaps` wholesale, altering residency/loading, skipping all `FieldMap_Render3D`, skipping update tasks, hardcoding captured addresses, caching animated props under static identities, weakening `dl_key`, or treating visual identity alone as permission to skip DS geometry tests.

**Regression traps / gate:** `MapLoadManager_RenderLoadedMaps` uses four loaded slots and controls model call order; move one mesh and you can alter alpha/depth interactions even when the vertices match. The 1× view has already exposed game-side culling differences in Goldenrod; do not introduce pop-in. **Gate:** model-level output/state parity and a real reduction in geometry-producer work, or revert the experimental hook.

### Task 10 — Teach the PICA backend to consume a persistent mesh without rebuilding its vertex stream

**Grounding:** [single-frame geometry ABI](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_bridge.h#L110-L165), [`kj_g3d_draw`, `draw_pass`, `draw_batch_direct`](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/graphics/g3d/g3d.c#L430-L445), [renderer double-buffer allocation and publication](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/graphics/renderer.c#L55-L81), [existing GPU batch join path](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/graphics/g3d/g3d.c#L456-L565), [C Guide §6/§14](https://github.com/estyseesghosts/coffeepot/blob/main/c-style-guide.md#14-separate-the-game-from-the-hardware), [Memory: GPU ownership and flush](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/memory-and-cache.md#keeping-caches-coherent), [Renderer: vertex buffers](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/PICA200/renderer-architecture.md#vertex-processing).

**Instructions:**

1. Preserve `kj_g3_frame`'s existing dynamic frame representation and renderer behavior. Extend it only with **bounded, ordered references** to a persistent mesh source (or a similarly small per-batch storage-kind tag) that can be resolved by the G3D consumer. Document exact ownership, index bounds, material ordering, frame-generation and borrowed lifetime. Prefer a narrow optional field over turning every `kj_g3_batch` into a heap object.
2. For a persistent draw, bind the prebuilt linear-memory VBO/IBO and issue an ordinary `C3D_DrawElements` with the current material, shader, texture and **current frame's matrix palette**. Handle transitions back to dynamic `f->verts` by restoring `C3D_BufInfo`; do not rely on prior Citro3D dirty flags. Keep the current `draw_batch_direct()` available as the fallback.
3. Preserve current opaque/translucent order, polygon ID and shadow cases, alpha test, depth/W-buffer mode, viewport, texture palette, stencil/window passes and double-screen ordering. **Do not sort the DS draw stream globally** to make material batching easier. Static storage may reduce construction even when number of draw calls stays unchanged.
4. For mesh creation, copy into the resident VBO/IBO once, flush the dirty GPU-visible region **after CPU writes and before GPU submission**, and thereafter reuse unchanged memory without redundant per-frame copies or flushes. Never modify or evict memory still queued for GPU consumption; reference counting/retirement must follow actual frame-completion semantics. Check vertex address/index rebasing and `uint16_t` index capacity before drawing.
5. Keep the static-mesh cache bounded. If vertex or index buffers overflow, model identity changes, a needed palette exceeds `KJ_G3_PALETTE`/`KJ_G3_LIT_PALETTE`, a mesh cannot be allocated, or a state dependency fails, atomically fall back to the original frame-local draw path. Don't draw a partial batch and then try to recover.
6. Test two adjacent draws using **different** source types (persistent → dynamic → persistent), two material states, translucent order, alpha/mask, reloading a map, and failed allocation. Verify no stale bind, stale palette, or use-after-free. Keep an explicit GPU synchronization/retirement test and a host-only stub for the draw-source selection.
7. Confirm the producer and consumer together have **eliminated per-frame vertex/index regeneration for that class**, not merely introduced an extra copy to an intermediate cache. Compare total CPU preparation per frame, not just number of `C3D_DrawElements` calls.

**Deliverables:** correct persistent draw source with immutable GPU buffers; bounded capacities; residency metrics; verified dynamic↔static bind transitions; tests and visual captures; memory high-water record. The ordinary renderer remains fully functional with static retention disabled.

**Avoidables:** Per-frame copying a cached mesh back into `s_buf`; per-batch `linearAlloc`; flushing the whole cache for every mesh; changing vertex layout or shader interface without tests; switching to raw PICA register writes; freeing at submission rather than completion; forcing joins to fake draw-count improvements.

**Regression traps / gate:** Current G3D code binds `f->verts` once at draw entry, then temporarily rebinds join scratch; persistent buffers add another state transition. A missed restore draws with stale addresses. The shader uses matrix indices, including high-bit lighting data for lit vertices; remapping them incorrectly silently corrupts models. **Gate:** stable captured pixels/state plus reduced CPU vertex traffic. Do not proceed to broadly bypass producers until this is proven.

### Task 11 — Stop traversing/rendering *provably* invisible static scenery earlier

**Grounding:** [`MapLoadManager_RenderLoadedMaps` hook in patch `2013`](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/patches/pokeheartgold/2013-field-report-map-residency-to-the-3DS-port-SDK.patch); [field view/clip extents](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/graphics/world_view.c); [G3 retained-block visibility](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_g3.c#L2817-L2849); [existing 1× bypass checks](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/docs/engineering/hgss-remaster/FIELD_SCALING.md#L157-L198); [C Guide §1/§7/§15](https://github.com/estyseesghosts/coffeepot/blob/main/c-style-guide.md#7-make-failures-and-invariants-explicit); [CPU: avoid unnecessary work](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/cpu-optimization.md#memory-access-patterns); [Renderer: retained culling](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/PICA200/renderer-architecture.md#retained-or-immediate-rendering).

**Instructions:**

1. **Only after Task 09/10** yields static models and exact object bounds, derive a conservative cull using the **current 1× view and model/world transform**, not the original 256×192 DS view. Reuse the existing `replay_visibility` conservative side-plane logic where possible rather than inventing a new screen-space bounding-box algorithm.
2. Distinguish three states: **visible** (must render), **definitely outside** (skip visual geometry only), and **unknown/intersecting** (render). Include a margin for rounding, camera motion, billboard extents and the game's existing render horizon. Keep exact 1×/legacy/2× behavior separately.
3. Reject an entire static model **before** expensive NNS mesh production or FIFO translation when the visual output is definitely absent **and** no game-visible read/write or required state effect is skipped. If the model contains a BOX_TEST or state that affects later models, process those commands as the baseline and suppress only visual geometry.
4. Do not change the loaded map-matrix cells, game-side map-prop BOX_TEST policy or out-of-range script queries. The existing scoped `KJ_DEBUG_PROPVIS_BYPASS` tests showed that a broad game-side bypass changes imagery for signs/fountain. This is a hard correctness warning, not an optional visual concession.
5. Verify a walking sequence both directions across visible edges and cell boundaries, foreground objects, props, animated billboards, shadows, and title/battle transitions. Compare image captures at fixed game frames, with the same save and deterministic camera. No model may appear late or disappear early because of an insufficient margin.
6. Count **whole objects not traversed**, CPU geometry commands not generated, and true visual draw reductions. Since the GPU already has ample headroom, an end-of-pipeline triangle reduction alone is not enough to count as success.

**Deliverables:** a conservative model-level early-rejection path restricted to one classified static class, with a fallback for unknown cases, motion/boundary tests, quantified avoided producer work and no pop-in.

**Avoidables:** Culling based on the DS safe area, assuming unloaded/offscreen are synonyms, discarding game queries, culling shadow casters without matching shadow semantics, changing object activation logic, or “fixing” performance by reducing the desired 1× field of view.

**Regression traps / gate:** An object outside the screen can still affect another object's state/test or cast visible geometry/shadows. If proof is unavailable, render it normally. **Gate:** provably correct moving-camera captures and a substantial CPU workload reduction; otherwise retain only the tested static-mesh optimization and revert early culling.

### Task 12 — Make static scenery cheaper to *draw*, but only after its CPU production cost is gone

**Grounding:** [`join_key_equal`, `draw_joined`, `draw_pass`](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/graphics/g3d/g3d.c#L270-L315); [previous rejected join experiments](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/docs/cleanup-4-lotus-investigation.md#L170-L201); [G3D state filter and `upload_palette`](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/graphics/g3d/g3d.c#L162-L182); [C Guide §15](https://github.com/estyseesghosts/coffeepot/blob/main/c-style-guide.md#15-optimize-with-evidence-not-folklore); [Renderer: state binding and batching](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/PICA200/renderer-architecture.md#draw-call-and-command-buffer-optimisation); [Memory: cache management](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/memory-and-cache.md#keeping-caches-coherent).

**Instructions:**

1. Check that Tasks 09/10 actually lowered CPU work. **Do not start this task if they didn't.** The previous two runtime join changes reduced draws but *increased* `g3d` time; they were correctly reverted. Repeating them would waste this pass.
2. At **static-mesh creation time**, consider coalescing **only consecutive, opaque, state-compatible** submeshes into one immutable vertex/index allocation with a bounded matrix palette. Keep the original DS order, depth/stencil and geometry-test effects. This removes repeated scratch remapping and failed join attempts from each frame. If the palette overflows or materials disagree, leave submeshes separate.
3. Preserve `join_key_equal`'s actual conditions: polygon attrs, texture parameter/palette, viewport, lit shader and lighting context, shadow handling. Verify matrix palette capacity and remapping of the high lighting bits in `mtx`. Do **not** globally sort geometry by texture or merge translucent batches.
4. For a repeat material, examine `apply_batch_state`, `upload_palette` and `C3D_TexBind` state caching. Avoid redundant binds **only if** state input is unchanged and the renderer's invalidation mechanism agrees. Do not bypass citro3d's dirty-state tracking or hand-emit PICA registers in this pass.
5. Record actual per-frame draws and CPU submission time against the existing persistent path; if the prejoin increases initialization time or resident memory while saving negligible frame work, revert it. There is no target number of draw calls worth compromising correctness.

**Deliverables:** optional retained-time material grouping or state-cache change with A/B output proof and reduced *whole-frame* CPU work, **or** a documented no-gain decision. It is acceptable for the final pass to keep the original `draw_pass` path unchanged.

**Avoidables:** Retrying failed runtime joins with smaller prefixes, palette-cap heuristics that repeated `draw_joined` work, per-frame rebuilding of a “cached” joined mesh, hand-coded GPU register lists, or quoting isolated `drawbench` cost as an observed Kohjoh saving.

**Regression traps / gate:** Translucency order, lit matrix indices, stencil windows, and shadows are order-sensitive. The current renderer uses state invalidation before drawing and restores frame-local buffers after scratch joins; changes to persistent binding must respect that. **Gate:** retain only if frame-level speed improves and exact output holds.

---

## Phase C — Consolidate, perform one meaningful hardware decision, and leave a clean tree

### Task 13 — Secondary CPU headroom: only tackle verified non-geometry costs if the main cut falls short

**Grounding:** [audio thread and mixer priority `src/audio/audio.c`](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/audio/audio.c#L1-L10); [the original audio differential work](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/docs/worklog/2026-11-15-audio.md); [3D texture validation](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/graphics/g3d/textures.c#L555-L620); [G2D atlas optimisation in `abb32f5`](https://github.com/estyseesghosts/kohjoh/commit/abb32f53212c1d2d8beed0ead577e220ff00904e); [C Guide §15/§17](https://github.com/estyseesghosts/coffeepot/blob/main/c-style-guide.md#15-optimize-with-evidence-not-folklore); [CPU: arithmetic and cache](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/cpu-optimization.md#expensive-constructs-and-their-replacements); [Memory: flush upper bounds](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/memory-and-cache.md#measured-costs-old-3ds).

**Instructions:**

1. Use this task **only if** the major geometry work is correct, demonstrably faster, yet the heavy scene still misses the target. Do not use it to delay a useful Phase B prototype.
2. Audio presently renders 512 samples at 32,768 Hz on a high-priority thread on the same application core. The log's roughly 1.8–2.1 ms mixer refill is a material fixed CPU load. Start from existing `sndstage` and `sndpmu` counters to identify the most expensive still-live channel mode. If there is a proven algorithmic improvement—e.g. shared ADPCM decode/scale work while retaining bit-exact DS output—implement **one** narrow change with the existing sound differential suite. Never sacrifice audio queue depth/priority or move it to the shared system core without separately demonstrating safe system behavior.
3. In heavy static Goldenrod the 2D atlas reports **zero lookups/conversions**; do not revisit palette masks, G2D tile conversion, or 2D retention here. The 3D texture cache's `still_valid` and palette slot comparisons run separately, but their ~24 MB texture and ~37.5 MiB palette compares **per 600 pictures** do not yet establish a large cost. Only consider a safe once-per-frame exact snapshot reuse if it removes repeated checks without weakening VRAM invalidation or creating stale textures.
4. Treat whole-linear-heap flush tricks, `C3D_FrameEnd` flags and VRAM placement as *later* work unless a measured stage shows they are large. Coffeepot's measured Old 3DS full flush is on the order of ~0.1 ms, not the missing ~15–20 ms. Do not trade GPU coherence for theoretical wins.
5. Carry at most **one** secondary change into the final checkpoint; otherwise conclude this task as deferred. No unbounded audio/GPU optimisation sweep.

**Deliverables:** a single bounded, proven non-geometry improvement with sound/texture exactness tests or an explicit **not justified / deferred** decision. Document the likely theoretical ceiling and distinguish it from measured gain.

**Avoidables:** Unstable audio timing, moving audio to core 1 because it seems idle, replacing exact comparisons with untracked hashes, introducing VRAM races, premature narrow-flush code, or mistaking an unchanged stage for the bottleneck.

**Regression traps / gate:** Audio underruns are unacceptable even when FPS rises; all DSP buffers need proper post-write cache flush and ownership. Texture cache comparisons protect against VRAM changes unseen by previous frames. **Gate:** bit-exact audio / pixel-correct textures, no underruns, and a worthwhile whole-frame effect; otherwise revert.

### Task 14 — End-to-end correctness, resource, and stereo-readiness audit

**Grounding:** [G3 frame ownership and double buffers](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_g3.c#L537-L681), [renderer transactional init/exit](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/graphics/renderer.c#L122-L210), [frame publication/skip](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/graphics/renderer.c#L483-L539), [native tests](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/tests/native/check_hotpaths.py), [C Guide §6–§8/§14/§17](https://github.com/estyseesghosts/coffeepot/blob/main/c-style-guide.md#6-lifetime-and-ownership-are-part-of-the-api), [Memory: buffer lifetime](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/memory-and-cache.md#buffer-lifetime), [Renderer: overlapping CPU/GPU and future render passes](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/PICA200/renderer-architecture.md#vertex-processing).

**Instructions:**

1. Build and test **both** editions normal and profiled, but perform detailed LOTUS correctness chiefly with one edition initially, then a short SoulSilver acceptance. Run `tests/native/check_hotpaths.py --reference <frozen-SHA>` and the directly affected G3, texture, sound, save and view-mode tests. Keep differentials between current and reference output, not two accidentally rebuilt identical binaries.
2. Verify the full matrix of relevant scene *classes*: Goldenrod idle, walking, camera pan and map boundary; Route 34; one battle including moves and HP-box; title Ho-Oh/Lugia; dark cave Flash; a mixed 2D/3D menu; model/material and texture animation; soft reset/relaunch; HOME/sleep as hardware permits. Do not turn this into full-story testing now; these are **targeted regression sentinels** for the changed renderer.
3. Check 1×, legacy 1.25×, and exact 2× central crop. No returning pop-in at screen margins; no rounded or filtered geometry that changes 2× pixel equality; no text renderer or WideArt behavior change. Keep existing layout and text fallback intact.
4. Exercise cache invalidation and failure: resource unload/reload at identical pointer, different model data, map-cell replacement, stale shader/material dependency, abrupt scene switch while GPU queued, renderer partial init failure, allocation failure, capacity overflow, and shutdown. All failure paths must release exactly what they own and choose old rendering before partial GPU submission.
5. Check actual static memory uses: owned buffers, size limit, high-water, total linear free memory, device synchronization and scene exit. Compare against **Old 3DS** budget. Ensure a repeated transition doesn't leak memory or progressively reduce the cache hit rate. The resident cache cannot reduce headroom for audio, save handling or future stereo to zero.
6. Audit source under the C Guide: explicit owned/borrowed lifetimes, clear API contracts, bounded arithmetic, no `volatile` synchronization, no per-frame allocation, no unexplained `#ifdef` thicket, headers compiling independently, one consistent error convention, no silent fallback that corrupts state, good comments on hardware constraints, and release build warnings/formatting clean. Respect `clang-format 18.1.8` and the project's warning configuration.
7. Verify stereo **design readiness**, not stereo implementation: static object-space mesh reused across independent view matrices; cache key excludes eye-specific camera only when the dynamic matrix interface handles it; GPU lifetime supports two successive draws before overwrite/eviction; no dependence on single 1× view in resident geometry. Do not add a second render target or stereo shader in this pass.

**Deliverables:** two-edition build/test report, source/style audit, failure-injection evidence, reusable screen-capture comparison set, memory high-water, and an explicit list of remaining unsupported 3D effects unrelated to this pass.

**Avoidables:** Testing only a happy Goldenrod idle frame; blessing N3DS allocations as O3DS-safe; keeping latent debug-only macros in normal builds; treating a LOTUS still image as evidence of frame pacing; changing unrelated window/text/audio features to fix one renderer regression.

**Regression traps / gate:** Game-visible DS register reads, animation and translucency can diverge without obvious changes in a single screenshot. Sound may be correct in LOTUS while completely unavailable to test there. Cache memory invalidation is as important as cache hit rate. **Gate:** no known correctness regression; all newly introduced ownership/overflow paths tested; both normal editions package cleanly.

### Task 15 — Final hardware checkpoint, strict keep/revert decision, and one consolidated handoff

**Grounding:** [pacing bridge](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/app/main.c#L94-L131), [capture policy and publication](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/graphics/renderer.c#L483-L539), [logging and interpretation](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/docs/testing.md#L90-L124), [C Guide §15–§18](https://github.com/estyseesghosts/coffeepot/blob/main/c-style-guide.md#15-optimize-with-evidence-not-folklore), [Pacing](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/PICA200/frame-pacing.md), [CPU](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/cpu-optimization.md).

**Instructions:**

1. Produce two complete, reproducible packages: **frozen baseline** and **best integrated candidate**. Same ROM-derived pack, save, geometry mode, CPU clock and audio settings; no profiler in the normal comparison. Record exact commit/build hashes, developer flags, code sizes, cache memory use and screenshots. Clean the worktree of accidental benchmark artifacts/stale objects.
2. Run **one** final standardized hardware A/B in the demanding field and light control. If user's real O3DS is unavailable, report the result as N3DS-underclock evidence and do **not** claim Old 3DS certification. The normal binary determines whether scrolling, NPC motion, field animation and audio are acceptable; a cadence-only binary can add aggregate counts without per-op probes.
3. Decide whether the heavy scene has a *sustained* 30-submission/s cadence: two physical refreshes between submitted pictures, no recurring skipped captures, no long hitch tail while stationary/slowly walking. Require at least **three settled reporting windows** and examine p95/p99 *if available*, not only p50. Separately record media/scene transitions and worst-case camera turns.
4. Compare against the chosen **25 ms p95 / 30 ms p99** engineering headroom target. If 30 FPS is achieved but the tail is still close to 33.3 ms, call the mono cadence good but **headroom inadequate**. If lower than 30, report the exact remaining gap and which work still executes; do not invent an FPS gain by counting skipped game frames as pictures.
5. For each task-specific performance change, record **keep / revert / deferred** with a one-sentence source-grounded reason and evidence. Revert nondominant optimizations if they add cache complexity, memory or failure modes for margin-of-error gains. Preserve a small, fast, readable codebase; the best result may legitimately include fewer changes than the experiment branch.
6. Merge only the proven, style-compliant set after passing Task 14. Update `docs/status.md`, `docs/code-cleanup-acceptance.md` or a dedicated performance worklog with the exact limits of the hardware evidence. Provide the next bounded target **only if** substantial work remains, not a shopping list of speculative micro-optimizations. Note future stereo implications (two eyes, per-eye matrices, GPU time and draw calls) without implementing it.

**Deliverables:** final `15-results.md` with side-by-side clean normal evidence, source/build identifiers, work eliminated by category, p50/p95/p99 or explicitly unavailable fields, submission cadence, skips, GPU work, audio, O3DS/N3DS caveat, memory peak, and commit-level keep/revert decisions. Two clean edition builds and a short user-facing outcome summary. **A completed plan without a meaningful hardware result is not a success claim.**

**Avoidables:** Moving the 30 FPS goalpost, disabling presentation skips just to change reported numbers, applying a global system clock speedup, claiming stereo readiness from mono FPS alone, trusting emulator timing, or merging experimental fallback paths as defaults.

**Regression traps / gate:** The 30 Hz DS game tick and the number of distinct submitted pictures are separate. Profiled times can include sampler and audio preemption; a queue completion is not LCD scanout. Physical New 3DS held at 268 MHz is a useful proxy, not exact Old 3DS equivalence. **Gate:** final code proves both correctness and a tangible real-device improvement or clearly reports that the experiment failed and leaves only verified safe changes.

---

## Work order, stopping rules, and reporting template

**Execute in this sequence:** Tasks **01–03** (clean baseline and true path classification) → **04–06** (one or two aggressive CPU-path cuts) → **07** (**hardware Checkpoint A**, keep/revert) → **08–10** (one eligible persistent field-mesh class end to end) → **11** (early visibility only when safe) → **12** (optional retained-time grouping) → **13** (only if major CPU gap remains) → **14** (complete correctness and memory gate) → **15** (**hardware Checkpoint B/final**).

**Enforce stop conditions:**

- If Task 03 finds no provably safe immutable model class, **do not fabricate one**. Continue optimizing verified repeated vertex/state work and finish with a documented bounded result. Phase B can be skipped rather than corrupt the engine.
- If Task 04 improves a sampled counter but not end-to-end work, **revert**. If a per-object cache only avoids copies while full FIFO/NNS traversal remains, **do not expand it**; revise the boundary once, then stop if still ineffective.
- If a candidate changes a DS test result, image hash, animation, window/stencil order, audio, map residency, or fails an overflow/teardown test, **revert first and investigate second**.
- If Phase A has no real hardware gain, do not burn time polishing its tiny improvements. Keep only safe changes with independent value and direct effort to the structural Phase B opportunity.
- If Phase B requires a second full renderer, a custom PICA backend, global gameplay reordering, or a cache too large for Old 3DS, **stop and redesign a smaller class**, not expand the scope.
- Do not request more than **two** planned sustained hardware A/B checkpoints from the user. An optional final correctness smoke may coincide with Checkpoint B. Use host/LOTUS for the dozens of fast local correctness checks and reserve hardware for decisions that justify it.

**Every commit/task report must use this template:**

```text
Task / commit / exact source revision:
What actual work was avoided (not only a 'hit' counter):
What state and resources remain live / why equivalent:
Correctness tests and deterministic capture hashes:
Normal ELF hot-function sizes and memory high-water:
LOTUS host-side workload comparison (not O3DS time):
Real-device checkpoint result, if this is a checkpoint:
New or remaining regression risks:
Decision: KEEP / REVERT / DEFER — and why:
Next bounded task:
```

## Explicitly deferred from this pass

Stereo 3D rendering, 60 Hz interpolation, a new shading system, universal animated-GPU-mesh caching, cinematic/title correctness features, the native text renderer, WideArt authoring, SaveStore work, audio architecture migration to core 1, direct PICA command-list rewriting, global draw reordering, new toolchain optimisation experiments, and 100%-story gameplay validation. Do not let the implementer absorb these into a performance repair. **The only preparation for stereo now is retaining reusable object-space geometry, correct lifetimes, fast CPU preparation, and enough headroom that two-view rendering is realistic later.**

## Source index

- Kohjoh, pinned investigated branch: [`abb32f5`](https://github.com/estyseesghosts/kohjoh/tree/abb32f53212c1d2d8beed0ead577e220ff00904e); [G3 engine](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_g3.c), [G3 retained definitions](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_g3_dl_internal.h), [G3 store](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_g3_dl_store.c), [G3 frame ABI](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_bridge.h), [PICA backend](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/graphics/g3d/g3d.c), [renderer](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/graphics/renderer.c), [frame bridge](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/runtime/kj_frame.c), [audio](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/audio/audio.c), [DMA](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/src/compat/nitro/src/port_dma.c).
- Historical exact-source evidence: [cleanup-4 LOTUS investigation](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/docs/cleanup-4-lotus-investigation.md), [prior hardware cut analysis](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/docs/worklog/2026-11-15-hardware-cuts.md), [field scaling and residency](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/docs/engineering/hgss-remaster/FIELD_SCALING.md), [cleanup acceptance and symbol sizes](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/docs/code-cleanup-acceptance.md), [testing rules](https://github.com/estyseesghosts/kohjoh/blob/abb32f5/docs/testing.md).
- Coffeepot: [C style guide](https://github.com/estyseesghosts/coffeepot/blob/main/c-style-guide.md), [ARM11 CPU](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/cpu-optimization.md), [PICA renderer architecture](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/PICA200/renderer-architecture.md), [frame pacing](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/PICA200/frame-pacing.md), [memory and GPU coherency](https://github.com/estyseesghosts/coffeepot/blob/main/ctr/engineering/memory-and-cache.md).
