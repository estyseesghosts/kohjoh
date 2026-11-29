# Task 12 — cheaper static draws: NO GAIN DECISION

## Task / commit / exact source revision

Task 12, `perf-repair` at `b58cef2...`. No renderer changes.

## What actual work was avoided

None. This task is explicitly forbidden to start unless Tasks 09/10 lowered
CPU work; both were deferred. Independently, the prior A/B already tried two
runtime joins — retrying a shorter prefix when `draw_joined` overflows
(draws 16027 → 15947, `g3d` p95 3456 → 3932 µs) and capping join groups at
palette capacity (draws → 15547, `g3d` p95 → 4299 µs) — and **both were
reverted** because the failed remaps cost more than the saved draws
(`cleanup-4-lotus-investigation.md:189-195`). Repeating either would waste the pass.

The existing `join_key_equal` / `draw_joined` state filter (`g3d.c:270-315`,
`:456-564`) already joins state-compatible consecutive batches while
preserving polygon attributes, texture, viewport, lit shader/lighting context,
shadow handling, palette capacity and the high lighting bits in `mtx`.

## What state and resources remain live

Translucent order, depth/stencil and shadows remain untouched; no global draw
reordering, no hand-emitted PICA registers, no per-frame rebuilt "cached" join.

## Correctness tests

The native PICA source tests (specular inputs, shininess, NORMAL contexts,
per-draw light skips) and `check_hotpaths.py` remain green at baseline. No new
grouping path exists, so no new visual A/B is required.

## Normal ELF sizes / memory high-water

Unchanged.

## LOTUS host-side workload comparison

No candidate. Draw-call count is not a target in itself; the gate is whole-frame
CPU work.

## Real-device checkpoint

Not run — LOTUS only.

## New or remaining regression risks

Reintroducing a runtime join would repeat a known regression (higher `g3d`
time); prejoining without a static producer would add resident memory and
initialization cost for no frame saving.

## Decision

**DEFER / NO SAFE GAIN — and why:** upstream static retention was not proven,
and the two runtime join variants were already measured and reverted as slower.
The original `draw_pass` path is retained unchanged.

## Next bounded task

Task 13 — secondary CPU costs, only if a major geometry gap remains. It does
not: no geometry cut was proven, so Task 13 is also deferred.
