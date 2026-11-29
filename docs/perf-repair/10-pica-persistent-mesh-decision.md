# Task 10 — PICA persistent mesh consumer: GATED

## Task / commit / exact source revision

Task 10, `perf-repair` at `b58cef2...`. No changes to `kj_bridge.h`, `g3d.c` or
`renderer.c`.

## What actual work was avoided

None. The single-frame ABI (`kj_bridge.h:110-171`) already keeps object-space
16-byte vertices, per-batch matrix palettes and a per-frame frame buffer;
`draw_batch_direct` (`g3d.c:433-451`) binds `f->indices`, reuses the palette
cache and issues one `C3D_DrawElements`, and `draw_joined` (`g3d.c:456-564`)
temporarily rebinds scratch buffers and restores `f->verts` (`:556-558`).
A persistent source would add a third bind state and a GPU-retirement path
before any producer had been proven static (Task 09 deferred). The Coffeepot
renderer page confirms the mechanism is valid but the gain is only a
hypothesis; the memory page requires clean, track ranges and reuse only after
`C3D_FrameBegin` completion.

## What state and resources remain live

The ordinary renderer remains fully functional with static retention disabled;
no new ownership, binding or eviction path was introduced.

## Correctness tests (required if implemented later)

Persistent → dynamic → persistent with two material states, translucent order,
alpha/mask, map reload, failed allocation, stale bind/palette/use-after-free,
explicit GPU completion/retirement, and host-only draw-source selection stub.
Not run: no implementation.

## Normal ELF sizes / memory high-water

Unchanged. No persistent VBO/IBO capacity was reserved.

## LOTUS host-side workload comparison

None. The prior join experiments reduced draws but raised `g3d` time and were
correctly reverted (`cleanup-4-lotus-investigation.md:189-195`); repeating them
without a static producer is explicitly forbidden.

## Real-device checkpoint

Not run — LOTUS only.

## New or remaining regression risks

A missed `C3D_BufInfo` restore draws stale addresses; lit matrix indices pack
lighting bits in `mtx` (`g3d.c:498-507`). Neither risk is present today.

## Decision

**DEFER — and why:** no persistent producer exists, so the consumer would add
bind/retirement complexity without eliminating vertex regeneration.

## Next bounded task

Task 11 (early culling) likewise requires exact object bounds from a static
class; defer.
