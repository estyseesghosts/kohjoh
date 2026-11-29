# Task 15 — final results and bounded handoff

## Outcome

This bounded pass produced a truthful G3 work census and a small hot-path code
motion, both verified locally. It did **not** demonstrate the 30 pictures/s
cadence or the 25 ms p95 / 30 ms p99 headroom target on Old 3DS hardware,
because the pass was restricted to LOTUS/MCP testing and LOTUS is not a timing
authority. No core geometry producer was removed: Task 03 found no provably
immutable class, so Phase B was correctly deferred rather than fabricated.

## Source / build identifiers

- Inspected source: `abb32f53212c1d2d8beed0ead577e220ff00904e`.
- Clean baseline commit: `b58cef26145af45a1e73241f915c237ff5b13fdb` (tag `perf-repair-baseline`).
- Candidate commits: `2d1652b` (baseline + census, Tasks 01–05),
  `3e03645` (Task 06 cold split), `59dcd5f` (census path-exclusivity fix).
  All four variants were rebuilt from the clean tip `59dcd5f` into freshly
  emptied output directories; exact ELF/`.3dsx`/build-info SHA-256 values are
  recorded in `candidate-manifest.sha256`. Build logs contain no `error:` or
  `vendored library build failed` and each build-info reports `dirty: no`.
- Toolchain: devkitARM r68-1 / gcc 16.1.0, libctru 2.7.1, citro3d 1.7.1.
- Patch stack: 109/109 applied, 0 missing.

## Work eliminated by category

| Category | Result |
| --- | --- |
| State execution | unchanged (pure-prefix snapshot already present) |
| CPU vertex generation | unchanged (vertex-plan cut deferred as unsafe) |
| Attribute generation / FIFO words / copies / draw calls | unchanged |
| Hot instruction footprint | rare BOX/POS/VEC code moved out of the common switch body |
| Diagnostic work | one aggregate `g3work` census, compiled out of normal builds |

## p50 / p95 / p99, cadence, skips, GPU, audio, memory

- HeartGold heavy field (frozen quoted hardware log, `ce513d3-dirty-prof`,
  N3DS-underclock): active logic+publish p50 46,258 µs; logic p50 35,485 µs;
  publish p50 11,389 µs; G3D p50 5,954 µs; 35,096 FIFO words/game frame;
  274 presents skipped / 600 pictures; GPU draw ~4 ms. p95/p99 of active work:
  **unavailable** in the supplied quote.
- Candidate hardware p50/p95/p99: **unavailable — no hardware run** (LOTUS only).
- LOTUS captures establish correctness/workload counts, not cadence or FPS.
- Audio underruns and peak memory: **unavailable** in LOTUS (audio muted); no
  new allocation, so the Old 3DS memory budget is unchanged from baseline.
- 25 ms p95 / 30 ms p99 headroom target: **not demonstrated**; the gap remains
  the entire CPU-bound heavy scene.

## LOTUS workload evidence (counts only)

A 3,000-frame profile run on the final clean build reached the heavy field
window and reported (per 600 pictures): 90,508 FIFO calls / 3,754,882 words,
150 calls and 6,258 words per game frame, 681,486 emitted vertices, 525,630
indices, 1,309,369 hot ops, 92,483 replay ops, 19,055 block appends and 13,888
cull skips. Path counts 77,351 + 0 + 6,760 + 3,625 + 2,772 equal `calls`
exactly. This is the measured shape of the remaining CPU-bound work, not a
duration. An earlier run caught a 29-call double count that the seeded native
test could not; `59dcd5f` restores the additive invariant. The normal candidate
ran 600 frames with no guest error and correct intro rendering.

## Keep / revert / deferred, commit-level

| Task | Decision | One-sentence reason |
| --- | --- | --- |
| 01 baseline | KEEP | Clean SHA, tag, patch/toolchain record and protocol established. |
| 02 census | KEEP | Truthful additive work counts, normal builds unaffected, test passes. |
| 03 inventory | KEEP | No immutable class is provable; gate defers Phase B. |
| 04 vertex plan | DEFER | Compact plan already exists; deeper caching would bake live lighting. |
| 05 state work | SUPERSEDED | Existing pure-prefix path plus prior whole-state A/B showed no win. |
| 06 cold split | KEEP | Real instruction motion out of the hot switch with unchanged hashes. |
| 07 checkpoint A | PENDING USER HARDWARE | No hardware run in this pass. |
| 08–12 Phase B | DEFER | Gated on a proven immutable class that Task 03 did not find. |
| 13 secondary costs | DEFER | Conditional precondition unmet; theoretical ceiling far below the gap. |
| 14 correctness | KEEP | Differential suite, style checks and LOTUS smoke pass; no known regression. |
| 15 final | KEEP | Reports the gap and the hardware caveat instead of claiming success. |

## Stereo implications

Vertices remain object-space with per-frame matrix palettes; no eye-specific
data is cached. GPU headroom is ample but CPU preparation and draw-command
count are unchanged, so two-view rendering is not yet realistic at the target.

## Next bounded target (only if substantial work remains)

The remaining gap is the CPU-bound heavy field. A future pass should first
perform the user hardware Checkpoint A with matching normal builds; if the
census shows `plan_calls` dominating, revisit the lighting key contract with a
matching ELF and per-entry flags before attempting any static retention.
No speculative micro-optimisation list is attached.

## Evidence caveat

A completed plan without a meaningful hardware result is not a success claim.
This report explicitly records `O3DS_UNTESTED` and `N3DS_UNDERCLOCK_QUOTED_ONLY`.

## Template record

- **Task / commit / exact source revision:** Task 15; final tip 1bb945d on perf-repair.
- **What actual work was avoided (not only a 'hit' counter):** Hot switch footprint only; no geometry producer, state execution or draw call was eliminated.
- **What state and resources remain live / why equivalent:** All DS state, geometry and lighting remain live; no eye-specific or static data cached.
- **Correctness tests and deterministic capture hashes:** Native differential suite, G3 diag test and style checks PASS; hashes in 14-correctness-audit.md.
- **Normal ELF hot-function sizes and memory high-water:** execute 0x162c -> 0x105c; helper 0x5bc; fifo_words_impl 0x224c; memory budget unchanged.
- **LOTUS host-side workload comparison (not O3DS time):** Field window counts recorded (calls/words/verts/ops); no cadence or timing evidence.
- **Real-device checkpoint result, if this is a checkpoint:** Not run; O3DS_UNTESTED and N3DS_UNDERCLOCK_QUOTED_ONLY.
- **New or remaining regression risks:** 30 fps cadence and 25/30 ms tails remain unmeasured on hardware; Phase B deferred.
- **Decision: KEEP / REVERT / DEFER - and why:** KEEP bounded safe changes; report the failed/unproven performance goal honestly.
- **Next bounded task:** User hardware Checkpoint A; no further speculative micro-optimisation.
