# Task 11 — early rejection of invisible static scenery: GATED

## Task / commit / exact source revision

Task 11, `perf-repair` at `b58cef2...`. No culling changes.

## What actual work was avoided

None. Task 11 is only valid "after Tasks 09/10 yields static models and exact
object bounds". Both are deferred, so there is no immutable mesh with a
conservative object-space bound to classify as visible / definitely outside /
unknown. The existing `replay_visibility` + `cull_planes` conservative path in
`kj_g3.c:2803-2848` and `box_visibility` remain the only culling, with the
effective 1× view and its guard margin.

## What state and resources remain live

All producer commands and DS tests execute on every call exactly as before.
No model is dropped before NNS production or FIFO translation.

## Correctness tests

The document requires moving-camera captures both directions across visible
edges and cell boundaries, foreground objects, props, billboards, shadows and
scene transitions. Not run: no new cull to validate. The hard warning stands:
`KJ_DEBUG_PROPVIS_BYPASS` changed signs/fountain imagery
(`FIELD_SCALING.md:157-178`), so a broad game-side bypass is not an option.

## Normal ELF sizes / memory high-water

Unchanged.

## LOTUS host-side workload comparison

No candidate. A triangle-count reduction alone would not count as success;
the required evidence is whole objects not traversed and CPU geometry commands
not generated.

## Real-device checkpoint

Not run — LOTUS only.

## New or remaining regression risks

An offscreen object can still affect another object's state/test or cast a
visible shadow; insufficient margin causes late appearance/disappearance. No
new rule was added, so these risks are unchanged.

## Decision

**DEFER — and why:** no static class or exact bounds exist; the gate requires
provable moving-camera correctness and a substantial CPU reduction.

## Next bounded task

Task 12 (retained-time grouping) also depends on Tasks 09/10; defer.
