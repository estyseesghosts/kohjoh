# Task 04 — repeat vertex-plan construction: bounded decision

## Task / commit / exact source revision

Task 04 on `perf-repair`, source `b58cef26145af45a1e73241f915c237ff5b13fdb`.
Hot path established by Task 02: `vertex_plan()` (`kj_g3.c:3496-3559`), reached
from `kj_g3.c:3633` (GPU-lit entries) and `:3812` (second lighting-key miss).

## What actual work was avoided

No new code was kept in this task. The escalating prototypes were evaluated
against the source and the existing implementation:

1. **(a) Compact cached operation sequence — already present.** `compile_vertex_plan`
   (`kj_g3.c:3449-3494`) expands each opcode once into `e->events` (state ops)
   and `e->coords` (vertex coordinates), and `vertex_plan` checks the inherited
   coordinate with `e->coord_key`. Repeated opcode parsing and coordinate
   reconstruction from raw FIFO words are therefore already eliminated on a
   hit. There is no second prototype to add at this level.
2. **(b) Reuse completed vertices/index topology — not provably safe.** A hit
   still calls `fast_vertex()`/`submit_vertex()` for every vertex and
   `hot_command()` for every state event (`kj_g3.c:3543-3553`). The generated
   16-byte vertex depends on live `s_slot_idx`/`s_cur_gmtx`/`s_clip_version`,
   `s_color_gpu ? s_normal_high : s_color_rgba`, `s_color_rgba`, `s_texcoord`
   and `s_attr` alpha (`kj_g3.c:1799-1809`). `vertex_plan` is selected precisely
   when lighting churns (`e->gpu_lit`, second key miss) and is therefore
   deliberately **not** gated by the full `dl_key` (which is what would have to
   match to prove those bytes reusable). Caching them would store baked
   lighting/colour/texture-generation results — explicitly forbidden by
   `cleanup-5.md:125,127`. The existing `e->coords` cache is the safe part and
   is already reused.
3. **(c) GPU-lit path — already in use.** Vertices stay in object space and
   carry a matrix/lighting index (`kj_g3.c:14-16`, `fast_vertex` at
   `:1800-1808`); the PICA shader applies the matrix palette and lighting
   (`g3d.c`). No CPU position bake exists to remove.

The `dl_key` (`kj_g3_dl_internal.h:24-36`, built at `kj_g3.c:2420-2467`) does
cover material, lighting, texgen/`texm`, viewport, incoming colour/coord and
attribute state. That key is used for the **retained-block** path, not for the
GPU-lit plan path. Moving a churning list onto the retained-block path would
require baking per-frame lighting into vertices, which is the opposite of the
stereo-readiness requirement (`cleanup-5.md:37`).

## What state and resources remain live / why equivalent

Nothing changed. Live matrix palette, material/light/texgen state and primitive
continuation remain in `kj_g3.c` exactly as before; the existing GPU-lit
packing (`s_normal_high`, `s_normal_low`, `s_current_light_id`) is untouched.

## Correctness tests and deterministic capture hashes

Coverage was verified, not assumed: `dl_plan_test.c`, `g3_lighting_test.c`,
`dl_key_test.c` and `check_hotpaths.py` already compare cached/uncached,
CPU-lighting/GPU-lighting and verification modes with mutated `texm`, camera,
material, normal and colour. The new `g3work` census (`01-g3-path-census.md`)
provides the missing per-path work counts: on a plan hit, `emitted_verts` and
`hot_ops` increase; the retained-block path increases `block_appends` and
`emitted_indices` instead. A future candidate must show a *drop in those
counts*, not only a lower sampled replay tick figure.

## Normal ELF hot-function sizes and memory high-water

No change from baseline; no new entry storage was added.

## LOTUS host-side workload comparison (not O3DS time)

No candidate build was kept, so no A/B run was justified. Per the gate in
`cleanup-5.md:127`, a sampled-tick drop alone would not have been accepted.

## Real-device checkpoint result

Not run — LOTUS only. Even if a candidate had passed local tests, the document
requires an end-to-end workload improvement before it is carried forward, and
LOTUS cannot supply O3DS timings.

## New or remaining regression risks

The risk of "optimising" this path is silent corruption of lit colour or texgen:
a baked `s_color_rgba`/`s_texcoord` would be wrong as soon as vector matrices or
lights change. No such shortcut is present.

## Decision

**DEFER — and why:** prototype (a) is already implemented, (b) would require
baking churning lighting/texture state into vertices (unsafe and contrary to
stereo readiness), and (c) is already the design. There is no safe effective
result to keep, so no neutral experiment is carried forward.

## Next bounded task

Task 05 — check whether the already-optimised state-only path has a safe
narrow deduplication left; Task 06 — audit the real hot instruction footprint.
