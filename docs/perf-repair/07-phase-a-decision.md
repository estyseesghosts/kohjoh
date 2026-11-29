# Task 07 — Phase A checkpoint decision

## Task / commit / exact source revision

Task 07 of `docs/cleanup-5.md`. Baseline source `b58cef26145af45a1e73241f915c237ff5b13fdb`
(tag `perf-repair-baseline`); candidate is the same source plus the Task 02
compile-time census and the Task 06 cold-path split, committed on `perf-repair`.
Both editions, normal and profile, were built sequentially with
`tools/game/build_variants.py`; build-info reports `dirty: no` and the exact
SHA, and logs have no `error:` or `vendored library build failed`.

## One cumulative candidate

| Change | Kept? | Source-grounded reason |
| --- | --- | --- |
| Task 02 `g3work` census (profile builds only) | KEEP — with hardware checkpoint pending | Truthful work counts; no normal-build code or storage; native invariant test passes |
| Task 04 vertex-plan cut | REVERT/DEFER | Compact plan already exists; deeper caching would bake churning lighting/texgen |
| Task 05 state dedup | SUPERSEDED | Pure-prefix snapshot already exists; whole-state A/B showed no whole-frame gain |
| Task 06 rare-test cold split | KEEP — with hardware checkpoint pending | Removes inlined BOX/POS/VEC bodies from the common opcode switch; differential hashes unchanged |

## What actual work was avoided

Only the Task 06 code motion removes instructions from the hot switch body;
the Task 02 census eliminates no work and is retained for measurement only.
There is no reduction in vertex generation, FIFO words, copies or draw calls
yet: the core heavy-scene cost remains CPU-bound and unresolved.

## Real-device checkpoint result

**Not run.** This pass is restricted to LOTUS/MCP testing. Checkpoint A is a
user hardware action defined in `00-baseline.md`; no 30 fps or headroom claim
is made. The frozen hardware log is from a New 3DS held at 268 MHz, not an
Old 3DS, and from the `ce513d3-dirty-prof` binary, not `abb32f5`.

## Gate

The document's gate is "no unverified Phase A code crosses into Phase B".
Phase B is independently deferred by Task 03 (no provably immutable class),
so no code crosses. The normal editions remain byte-comparable to the baseline
in LOTUS captures at the smoke frames; see Task 14.

## Decision

The two kept changes are safe and local, but the Phase A performance bar is
**not demonstrated**. Hardware Checkpoint A is required before claiming any
speedup; otherwise the correct outcome is to keep only the diagnostic/cold-path
clarity changes and report the gap.

## Next bounded task

Tasks 08–12 are gated and deferred; Task 14 completes the correctness/resource
audit and Task 15 reports the bounded result and the missing hardware evidence.

## Template record

- **Task / commit / exact source revision:** Task 07; cumulative source 3e03645 (+ 59dcd5f census fix).
- **What actual work was avoided (not only a 'hit' counter):** Only Task 06 code motion removes hot instructions; the census removes no work.
- **What state and resources remain live / why equivalent:** No new renderer path; all DS state and geometry semantics unchanged.
- **Correctness tests and deterministic capture hashes:** Native differential suite and style checks referenced in 14-correctness-audit.md; hashes unchanged.
- **Normal ELF hot-function sizes and memory high-water:** execute 0x162c -> 0x105c; helper 0x5bc; fifo_words_impl 0x224c.
- **LOTUS host-side workload comparison (not O3DS time):** Smoke and census windows on card kohjoh; counts, not time.
- **Real-device checkpoint result, if this is a checkpoint:** Not run; Checkpoint A is a user hardware action.
- **New or remaining regression risks:** No tangible O3DS gain measured; only safe independent changes retained.
- **Decision: KEEP / REVERT / DEFER - and why:** KEEP safe changes; Phase A performance bar not demonstrated.
- **Next bounded task:** Tasks 08-12 deferred; Task 14 correctness audit.
