# Resource failure and teardown boundaries (cleanup-3 Task 16)

## Verified contracts

- `kj_renderer_init()` sets each readiness flag only after its stage succeeds
  (`renderer.c:127/131/147/153/157`), and `kj_renderer_exit()` calls each
  destructor only under its own flag (`renderer.c:184-204`). A failed C3D init
  returns before any flag is set. Targets, G3-storage, G2D and G3D failures
  unwind exactly the stages that succeeded; child `exit()` functions are
  individually NULL/flag guarded.
- `renderer_free_g3_storage()` (`renderer.c:72-83`) nulls every pointer it
  frees, so the allocator's own partial-failure cleanup plus the caller's
  `kj_renderer_exit()` pass cannot double-free. The renderer keeps ownership;
  `kj_g3_shutdown()` only clears the borrow (`kj_g3.c`).
- All GPU-visible resources are destroyed after the `C3D_FrameBegin`/`FrameEnd`
  wait in `kj_renderer_exit()` (`renderer.c:178-204`); `C3D_Fini()` is last.
  In the frame loop the wait precedes `renderer_complete_previous_queue()`,
  preparation and drawing (`renderer.c:510-522`); the skip path returns before
  the wait and frees nothing.
- Optional degradation is preserved: native-text atlas failure keeps the
  legacy renderer, missing wide art keeps side fills, and missing G3 join
  scratch falls back to direct batch rendering.

## Change made

The audit found one literal ownership gap left by Task 08: the retained
wide-art `band` was allocated in `g2d.c` but freed by
`kj_g2d_layer_cache_reset()` in `g2d_retained.c`. `kj_g2d_band_alloc()` now
lives in the retained module alongside `kj_g2d_cache_alloc()` and is declared
in `g2d_internal.h`; the compositor only calls it. Both the allocation and the
release of that field now have one owner. No cache field is freed in `g2d.c`.

## Not changed

The renderer's G3D failure branch remains defensive even though
`kj_g3d_init()` currently always returns true. Repeated renderer init remains
unsupported: `kj_g3_init()` refuses a second init, so no restart path was
invented. `kj_field_view_reset()` is called unconditionally at teardown; its
implementation is outside the audited sources and was not modified.

## Tests

- `test_g2d_retained.py` now extracts `kj_g2d_cache_alloc()`,
  `kj_g2d_band_alloc()` and `kj_g2d_layer_cache_reset()` and injects linear
  allocation failures: a failed allocation leaves a NULL field, and repeated
  resets free each allocation exactly once.
- `test_renderer_storage.py` extracts the real G3 buffer allocator/free and
  fails each of the four allocations in turn, proving every successful
  allocation is freed once and a second cleanup pass frees nothing.
- Existing wide-art, retained-snapshot and arena fault tests already cover
  optional loader failure and allocation recovery.

A full `kj_renderer_init()/exit()` failure harness and real GPU-coherency
testing need citro3d/hardware and remain out of scope. No O3DS evidence is
claimed.
