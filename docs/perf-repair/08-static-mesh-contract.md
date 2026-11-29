# Task 08 — static-mesh cache contract: GATED, NOT IMPLEMENTED

## Task / commit / exact source revision

Task 08 of `docs/cleanup-5.md`, `perf-repair` at `b58cef2...`. No code written.

## What actual work was avoided

None. Task 03's gate found **no provably immutable class** from the available
evidence (`docs/perf-repair/02-hot-model-inventory.md`), and Task 08 explicitly
requires a proven class before allocating anything.

## Contract that would be required (specified, not implemented)

- **Cached payload:** immutable object-space `kj_g3_vertex` (16 bytes,
  `kj_bridge.h:110-116`), index topology, bounded material-group metadata,
  proven-immutable attribute/texture identity, source generation and a typed
  validity key. Never final screen positions or the 1× projection.
- **Dynamic payload:** current clip matrices, per-instance transform, live
  texture generation/lighting values, stencil/window/depth, draw order.
- **Ownership:** one renderer-owned store with bounded capacity; no global
  pointers into `s_buf[2].verts`/`indices`; entries own buffers until GPU
  completion, with a documented eviction/shutdown path.
- **Key:** resource identity **and generation** plus map unload/reload, changed
  model bytes/layout, morph/shape animation, texture animation that affects
  UVs, lighting/material dependency changes, GPU object invalidation. Unknown
  dependency ⇒ baseline path.
- **Game-visible operations:** explicit shadow-state replay/continuation for
  BOX_TEST, POS/VEC_TEST and matrix-stack reads; otherwise producer bypass is
  prohibited.
- **Stereo readiness:** one object-space mesh, two independent view matrices;
  no eye-specific cached vertices/scissor/clipping.
- **Failure:** arithmetic checks, `count <= capacity` after every append,
  32-byte alignment and flush, transactional create/evict/destroy, no
  per-frame malloc, deterministic fallback.

## Correctness tests required before any model uses it

Host tests for allocation failure, overflow, generation reuse, stale content,
missing resources and shutdown; GPU synchronization/retirement test. None were
written because no implementation is allowed by the gate.

## Normal ELF sizes / memory high-water

Unchanged. No capacity is reserved on speculation; Old 3DS has ~30 MiB
application heap and 32 MiB linear heap minus code, targets, textures and
audio, so a fixed resident budget must come from measured free memory.

## LOTUS host-side workload comparison

None; no candidate.

## Real-device checkpoint

Not run — LOTUS only.

## New or remaining regression risks

A cache keyed on raw pointers, without generation, would render stale geometry
after map reload — the exact failure the contract forbids.

## Decision

**DEFER — and why:** Task 03's gate requires a proven immutable class; none
exists. Implementing a store now would violate the document's non-negotiable
rule 5 (reversible, evidence-backed changes) and rule 2 (stereo readiness).

## Next bounded task

Task 09 — likewise gated; return to verified CPU work (already done in Tasks 02/06).

## Template record

- **Task / commit / exact source revision:** Task 08; DEFERRED, no new commit.
- **What actual work was avoided (not only a 'hit' counter):** None; an immutable class was not proven, so no static mesh was fabricated.
- **What state and resources remain live / why equivalent:** Everything remains live per picture; no new owned buffers or lifetimes.
- **Correctness tests and deterministic capture hashes:** No new code; native suite unchanged and passing.
- **Normal ELF hot-function sizes and memory high-water:** No change from Task 06 sizes.
- **LOTUS host-side workload comparison (not O3DS time):** Not applicable; no candidate binary for this task.
- **Real-device checkpoint result, if this is a checkpoint:** Not run.
- **New or remaining regression risks:** Fabricating immutability would bake live lighting/matrices into stale geometry.
- **Decision: KEEP / REVERT / DEFER - and why:** DEFER - Task 03 gate not met.
- **Next bounded task:** Task 09 producer-cache decision.
