# Task 09 — cache one real immutable map model at the producer: GATED

## Task / commit / exact source revision

Task 09, `perf-repair` at `b58cef2...`. No patch-stack or producer hook changes.

## What actual work was avoided

None. The gate (Task 03) is a precondition: "Implement it only for a proven
immutable class". The only candidate was one loaded-cell terrain list,
classified **B, unproven**; its invalidation contract (cell slot +
`matrixIndex`, field-view generation, word `memcmp`, full `dl_key`, `dl_exit`
continuation, inter-cell order) can be stated, but vertex/index immutability
and absence of interleaved BOX_TEST cannot be proved from the available source
and log.

## What state and resources remain live

All producer state, map-cell order and game-visible tests stay on the baseline
path. No hook was added to `patches/pokeheartgold` or `patches/NitroSystem`;
no observe-only producer bypass was installed, because even an observe-only
hook would need a generation signal the producer does not currently expose.

## Correctness tests

Not applicable: no behaviour changed. The existing `g3_capture_test.c`,
`g3_cull_test.c`, `check_hotpaths.py` and LOTUS captures remain the regression
sentinels for any future attempt.

## Normal ELF sizes / memory high-water

Unchanged.

## LOTUS host-side workload comparison

No A/B candidate. Note the prior A/B's warning: a cached list that still emits
the same FIFO words and rebuilds the same CPU vertices has not met the
architectural goal; a copy-only cache must not be expanded.

## Real-device checkpoint

Not run — LOTUS only.

## New or remaining regression risks

Moving one cell mesh can change alpha/depth interactions (`g3d.c:566-600`,
`cleanup-5.md:228`); 1× cull differences already exist and must not be worsened.

## Decision

**DEFER — and why:** no provable immutable class and no generation-aware
producer contract; caching animations or scenery would be forbidden.

## Next bounded task

Task 10 is gated by the same precondition; defer.
