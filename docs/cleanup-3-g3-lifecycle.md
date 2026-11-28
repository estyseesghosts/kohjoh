# G3 lifecycle audit (cleanup-3 Task 13)

## Supported lifecycle

`kj_g3_init()` is valid exactly once per process, before gameplay (the renderer
calls it from `kj_renderer_init()` after its own linear storage is ready).
`kj_g3_shutdown()` is repeatable and terminal. There is **no supported restart**:
the DS geometry engine is live state, not a reconstructible object. The one-way
`s_lifecycle_used` gate refuses a second `kj_g3_init()` with a log message and
leaves the engine invalid rather than allowing a caller to reuse stale state.
The application never re-initialises; terminate calls `kj_renderer_exit()` once
and exits.

## Audit of mutable state

| State | Fresh-process value | Established where | Survives shutdown? |
| --- | --- | --- | --- |
| Borrowed vertex/index pointers | NULL | `kj_g3_init()` | No — cleared on shutdown; renderer owns the buffers |
| Projection/position/vector/texture matrices | identity | `kj_g3_init()` | Irrelevant — no restart; not reset mid-frame |
| Light half vectors | half of zero direction | `kj_g3_init()` | Irrelevant — no restart |
| Derived matrix products | built once | `kj_g3_init()` via `make_products()` | Irrelevant |
| Packed colour | resolved | `kj_g3_init()` via `update_color_rgba()` | Irrelevant |
| Build/display indexes and frame counters | zero | C static storage | Irrelevant — no restart |
| `s_capture_requested` / `s_capture_scene` | `true` | explicit declarator initialiser | Irrelevant |
| `s_have_display` | `false` | C static storage | Irrelevant |
| Matrix stack pointers and `s_mtx_mode` | zero | C static storage | Irrelevant |
| Primitive/BEGIN state (`s_in_begin`, `s_fifo_need`, `s_prim_*`) | zero/false | C static storage | Irrelevant |
| Recording state `s_rec` | zero | C static storage | Irrelevant |
| Cache entries and arena | empty / NULL | `kj_g3_dl_store.c` | No — `kj_g3_dl_store_shutdown()` clears both |
| Diagnostic counters | zero | C static storage | Irrelevant — no restart |

The non-zero defaults that matter (`true` capture flags, `UINT32_MAX` slot
sentinel, light half vectors, identity matrices, derived products, resolved
colour) are all set explicitly. Everything else starts at C static zero and
remains valid for the single supported init. The audit deliberately does **not**
zero live geometry state at shutdown or soft reset: that would change
game-visible DS semantics and is outside the supported lifecycle.

## Ownership boundary

The renderer allocates both vertex/index buffer pairs with `linearAlloc` and
keeps them until `kj_renderer_exit()` calls `renderer_free_g3_storage()`.
`kj_g3_init()` borrows the pointers; `kj_g3_shutdown()` only clears the borrow.
The display-list arena, its entries, and its replacement state are G3-owned and
released by `kj_g3_dl_store_shutdown()`.

## Tests

`tests/native/test_g3_lifecycle.py` includes the real `kj_g3.c` with the same
DS stubs as the differential harness and checks: init with valid borrowed
buffers and fresh-state defaults; shutdown clearing the borrow, cache entries
and arena; repeated shutdown; refusal of re-init; and that the caller still
owns the buffers afterwards.
