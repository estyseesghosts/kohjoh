# Remaining G3 core (cleanup-3 Task 14)

## Section map and justified coupling

`kj_g3.c` keeps one translation unit for the live DS geometry engine. The
sections and the state they consume are:

| Section | Lines (approx.) | State owner |
| --- | --- | --- |
| Matrix stacks, clip products | 66–305 | `s_proj/pos/vec/tex`, stacks, `s_clip*` |
| Fixed-point lighting, texgen, normal cache | 307–498 | `s_light_*`, `s_diffuse…`, `s_normal_cache`, products |
| Frame storage, batches, primitive assembly | 500–1074 | `s_buf[2]`, `s_batch*`, `s_palette_gid`, `s_prim_*` |
| Results registers and BOX/POS/VEC | 1076–1254 | NitroPort I/O registers, `s_box_*` |
| Swap / capture policy | 1256–1312 | `s_build`, `s_have_display`, `s_capture_*` |
| Command dispatch | 1314–1635 | all of the above; `execute()` stays here |
| Direct writes and word FIFO decoding | 1637–1712 | `s_fifo_*`, `s_direct_*` |
| Bulk decoder hot path | 1714–1932 | `fast_vertex`, `hot_command`, `fifo_command` |
| Recording state and counters | 1934–2006 | `s_rec`, `s_dl_hits/misses/...` |
| Recording helpers | 2019–2107 | `s_rec`, frame buffers |
| Retained validation / keys / layout | 2109–2458 | `s_param_count`, live colour/light/matrix state |
| Sampled profile table | 2512–2592 | `s_coarse_*`, `s_dl_profile[]` |
| Block append, culling, replay | 2594–2815 | `s_plane*`, frame/batch state |
| Pure state lists | 2817–3120 | matrix/lighting/material globals |
| Verification and bulk-decode boundary | 3122–3234 | `s_verify_logged`, `s_rec` |
| Command/vertex-plan compilation | 3236–3463 | `s_rec.events[]` as scratch, live clip/batch state |
| FIFO entry and record/replay decision | 3465–3871 | whole live state |
| Diagnostics boundary | 3873–3990 | `kj_g3_diag_capture/reset`, `kj_g3_take_profile` |

`fast_vertex()`, `hot_command()`, `fifo_words_impl()`, `execute()`,
`dl_replay()` and `vertex_plan()` read and mutate the same live state with no
context object. Moving them would require exporting that state or adding calls
per vertex/command, which the frozen baseline and the O3DS constraint do not
justify. The store owns only `s_dl[]`, the replacement policy and the arena;
the diagnostics module owns only formatting.

## Changes made

- Removed provably dead state: `s_dl_bytes` (never written or read), the
  `dl_entry.bytes` field (no reference after the store extraction) and the
  assigned-then-discarded `last_rel` local in the END-path recording branch.
- Extracted three cold bodies into named in-TU helpers without changing their
  order or return contracts: `note_vertex_drop()` (three drop sites),
  `note_block_reject()` (two recording reasons and the SWAP_BUFFERS reason),
  `lighting_context_overflow()` (the CPU-fallback branch). Generated code
  inlines all three, so no new call appears on the fast path.
- Established bounds before arithmetic: the retained-recording `nv`/`ni`
  underflow and multiplication guards now precede the subtractions, and
  `_Static_assert`s prove `KJ_G3_MAX_VERTS <= 65536`,
  `KJ_G3_MAX_MATRICES <= 65536` and
  `KJ_G3_MAX_INDICES <= UINT32_MAX - 3`, which the uint16 vertex/matrix
  narrowings and the `index_count + 3` test rely on.

Fixed-point matrix semantics, cache keys, the vertex ABI, `-fwrapv`, the
display-list algorithm and the producer-skip policy were not touched.

## Size and call structure against the frozen baseline

`arm-none-eabi-nm -S --size-sort` on `build/kj-gold-normal/pokeheartgold-3ds.elf`
compared with `docs/cleanup-3-baseline.md:79-101`:

- `NitroPort_GxFifoWords` 0x4, `kj_g3_mtx_identity` 0x30,
  `kj_g3_mtx_is_rotation_identity` 0x78, `kj_g3_mtx_mul` 0xa8,
  `kj_g3_mtx_mul_affine` 0x11c, `kj_ctr_publish_frame` 0x1a8,
  `kj_renderer_init` 0x1c4, `kj_tex_begin_frame` 0x21c, `kj_g3d_draw` 0x2a4,
  `kj_atlas_tile` 0x450, `fast_vertex` 0x55c, `kj_screen_draw` 0x7e8,
  `kj_tex_get` 0x8d0, `kj_text_frame` 0x9ac, `execute` 0x162c: **identical**.
- `fifo_words_impl` 0x2174 → 0x224c. The increase comes from the Task 06
  bounded reserve and the Task 11 store boundary, not from this task; this
  task reduced it from 0x22c4.

`objdump -d` on the same ELF shows no new cross-module call in `execute`,
`fast_vertex` or `dl_replay`. `fifo_words_impl` calls the store five times for
`reserve`, twice each for `reset` and `alloc`, and once for `lookup`; these are
the ownership calls introduced by Tasks 06 and 11. No O3DS timing was collected,
so the hardware cost of those calls remains unmeasured.

## Tests defending the remaining coupling

Cached/uncached/verify and reference-differential hashes (`check_hotpaths.py`),
matrix differential, CPU/GPU lighting oracles, capture, culling, lit plans,
pure-state lists, lifecycle, store/arena and diagnostics tests all pass.
Known gaps (no dedicated case): `DL_MAX_EVENTS` saturation, `count > 0xFFFFF`
and huge `size_t` counts, and injected drop/arena-full branches at the G3 call
sites. They are reasoned about and bounded above, but not exercised.
