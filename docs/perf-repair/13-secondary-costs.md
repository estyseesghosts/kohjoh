# Task 13 — secondary CPU headroom: DEFERRED

## Task / commit / exact source revision

Task 13, `perf-repair` at `b58cef2...`. No audio or texture changes.

## What actual work was avoided

None. The task is conditional: "only if the major geometry work is correct,
demonstrably faster, yet the heavy scene still misses the target". No geometry
candidate was proven faster (Tasks 04–12), so there is no measured remaining
gap attributable to non-geometry costs that this bounded pass could close.

The frozen hardware log shows zero 2D atlas lookups/conversions in heavy
Goldenrod, so palette masks, G2D tile conversion and 2D retention cannot help
that window and are explicitly out of scope. Coffeepot's measured cost of a
whole-linear-heap flush is about 90 µs per frame on an Old 3DS, and the
audio mixer refill about 1.8–2.1 ms; neither is the missing ~15–20 ms. A
"narrow flush" would trade GPU coherence for a bounded 90 µs, which the
document defers.

## What state and resources remain live

Audio thread, priority, queue depth, DSP buffers, texture cache comparisons and
VRAM invalidation are unchanged. No bit-exactness risk was introduced.

## Correctness tests

Existing `sound_arm.py`, `check_hotpaths.py`, and texture differential tests are
the sentinels; no new candidate to test.

## Normal ELF sizes / memory high-water

Unchanged.

## LOTUS host-side workload comparison

No candidate. LOTUS mutes audio and does not implement the guest PMU, so it
cannot supply the mixer counters this task would need.

## Real-device checkpoint

Not run — LOTUS only.

## New or remaining regression risks

Moving audio to core 1, changing queue depth or replacing exact comparisons
with hashes would risk underruns or stale textures. None was attempted.

## Decision

**DEFER — and why:** the conditional precondition is not met, and the
theoretical ceiling of the named secondary levers is far below the observed
gap; no bounded, proven change is available.

## Next bounded task

Task 14 — end-to-end correctness and resource audit of what actually changed.
