# Task 03 — resolve the real producers and classify immutable vs dynamic assets

## Task / commit / exact source revision

Task 03 on `perf-repair`, sources at `b58cef26145af45a1e73241f915c237ff5b13fdb`
(pinned `abb32f53212c1d2d8beed0ead577e220ff00904e`). Evidence: the patch stack
(applied 109/109), `src/compat/nitro/src/port_dma.c`, `src/runtime/kj_g3.c`,
`src/graphics/world_view.c`, `src/graphics/g3d/g3d.c`, and the prior LOTUS A/B.
The `heartgold-2.log` itself is not in this checkout, and the new-log addresses
in `cleanup-5.md:97` were **not** resolved against a matching ELF: there is no
ELF from the `ce513d3-dirty-prof` build here, and the existing profiled ELF is a
different build. Therefore **no new function name is assigned to those
addresses**. Prior names are suggestions only (`cleanup-4-lotus-investigation.md:18-23`).

## What actual work was avoided

None in this task — it is an inventory and a gate decision.

## Producer path (source- and patch-grounded)

| Stage | Exact hook | Role |
| --- | --- | --- |
| Field render producer | `patches/pokeheartgold/2007-...patch:54-64` (`FieldMap_Render3D` gate before `Thunk_G3X_Reset`) | render-only producer can be skipped while billboard retirement still advances; the gate refuses mid-scene (`kj_g3.c:643-669`) |
| Map-cell traversal | `patches/pokeheartgold/2013-...patch:25-39` (`MapLoadManager_RenderLoadedMaps`, `MAP_LOAD_NUM_SLOTS` loop) | logs slot, `matrixIndex`, tile/quadrant; controls call order of four resident cells — read-only trace, not a render change |
| NNS global state | `patches/NitroSystem/0306-...patch:46-65` (`NNS_G3dGlbFlushP`, `NNS_G3dGeBufferOP_N`) | 63-word projection/camera/light/material/viewport state, sent as one FIFO call when safe |
| NNS SBC / bulk send | same patch `:16-28` (`NitroPort_GxFifoWord`, `MIi_CpuSend32`) and `port_dma.c:4-12` | SBC handlers emit commands into the DMA/CPU FIFO shim |
| DMA bridge | `port_dma.c:61-118` (`Transfer`), `:132-174` (`NitroPort_DmaStart`) | bulk fixed-destination FIFO writes go to `NitroPort_GxFifoWords` |
| kohjoh capture | `kj_g3.c:3967-3995`, `:3561-3748`, `:3279-3330` | classified paths: live bypass, state-only, retained blocks, GPU-lit plan, never-list |
| Frame consumption | `kj_g3.c:1312-1339` (`swap_buffers`), `g3d.c:639-687` / `:566-637` / `:433-451` | one `kj_g3_frame` per DS swap; PICA draws batches in DS order |

The hot lists come from the game's NNS G3D command stream entering through the
DMA shim — not from kohjoh replay code. A FIFO **data/source** address is not a
function address: in the prior build `0x18b5cf8` was field-overlay data
(`gMapLoadPrimaryBuffers+199368`), `0x6b52f0` was `.bss`
(`OSi_VFrameCount+0`), while callers such as `0x58d990`/`0x56f140` resolved to
`Transfer+512`/`NNS_G3dGlbFlushP+92`. Those numeric addresses are not identity
proof: the new 63-word source at `0x6b52f0` has a different caller
(`0x570098`) in the new log.

## Eligibility table (classes A/B/C/D from Task 03)

Dependency keys: **ID/G** model identity + generation, **VB/I** immutable vertex
and index bytes, **CL** command layout, **M** matrices, **MP** material/palette,
**NL** NORMAL/lighting, **TG** texgen/texm, **VP** viewport, **AO** alpha/shadow
and order, **PC** primitive continuation, **ST** game-visible state/tests.

| Asset | Class | Dependencies that must be stable | Rejected / unknown — why |
| --- | --- | --- | --- |
| Field map terrain (5,201/5,204-word scenery, new sources unresolved) | **D** (best case tightly bounded **B**, unproven) | ID/G (cell `matrixIndex`, field-view generation, four slots), VB/I, CL, M, MP, NL (1,736 normals in the old 5,204-word list), TG, VP, AO, PC | Producer/model bodies not in the source of record; new-log identity unresolved; pointer reuse on unload/reload; BOX_TEST/state can be interleaved (`kj_g3.c:2736-2737`); every hit re-validates words and the full key (`kj_g3.c:3675`, `:3704-3748`) |
| Map props | **C** | ID/G (prop slot + translation), ST (game-visible BOX_TEST), M, MP, AO, VP | A broad prop-visibility bypass changes signs/fountain imagery (`FIELD_SCALING.md:157-178`); a retained mesh cannot replace the test |
| Animated characters / billboards / title models | **C** | ID/G including animation seq/frame, M, NL, TG, MP, VP, AO, PC | seq/frame/transform change each tick; caching animation as scenery is forbidden (`cleanup-5.md:105,226`) |
| Camera/state setup (`NNS_G3dGlbFlushP`, 63 words) | **C** | Writes projection, camera-derived light vectors, material, polygon attrs, viewport, light colours, base SRT, texture params (`kj_g3.c:2908-2919`) | Already has a pure-prefix snapshot (`kj_g3.c:3167-3215`); source equality is not state equality; last command word varies per model |
| BOX_TEST / POS_TEST / VEC_TEST | **C** | Live clip matrix, field-view extents, GXSTAT, frame counters, VEC result (`kj_g3.c:1208-1308`) | Game-visible reads/writes must mutate exactly as before |
| Transient effects / weather / Flash | **D** (treat as C) | No stable resource identity traced; temporal state, M, MP, NL, TG, VP, AO | Spot-check evidence only; unsupported fog/edge-marking are counted (`g3d.c:663-671`) |

## Why 1× exposes more geometry

`src/graphics/world_view.c:25-51` uses a 400×240 surface at `scale = 1.0` for
1× (visible DS x `-72..328`, y `-24..216`) versus 1.25× for legacy (`-32..288`,
`0..192`) and a 200×120 crop for 2× (`28..228`, `36..156`). The wider frustum
is desired content, not a bug: the controlled A/B measured +10.5% batches,
+11.9% draws, +11.1% triangles and a cull rate drop from 68% to 47% in 1×.
Patch 2013 confirms four resident cells (`MAP_LOAD_NUM_SLOTS`); residency and
call order must not be changed to reach 30 fps.

## Selected first candidate and gate decision

**None is provably immutable from the available source/log evidence.** Per the
explicit stopping rule (`cleanup-5.md:100,356`), Phase B must not fabricate a
class or cache animations/scenery on a guess. The narrowest *observe-only*
boundary would be one loaded-cell terrain list, classified **B**, with an
invalidation contract of cell slot + `matrixIndex` + field-view generation +
exact word `memcmp` + full `dl_key` (including `texm`, NORMAL, material,
incoming coord) + `dl_exit` primitive continuation + order relative to other
cells and translucent batches. This is a probe boundary, not certification.

**Decision: DEFER Phase B (Tasks 08–12) and continue with verified repeated
vertex/state work (Task 04).** A static-mesh cache requires a provable A or
tightly bounded B class; this evidence does not supply one. The safer lever is
the `vertex_plan` path, where the census shows vertices are regenerated on
every hit even though the plan was cached.

## Correctness tests and deterministic capture hashes

No code changed here. Source citations above were checked by direct reads; no
address was guessed from a single source pointer.

## Normal ELF hot-function sizes and memory high-water

Unchanged by this task.

## LOTUS host-side workload comparison (not O3DS time)

The prior A/B (different build) supplies the 1×/legacy/2× geometry deltas cited
above; they are emulator workload counts, not timings. No new LOTUS run is
needed for an inventory decision.

## Real-device checkpoint result

Not run — LOTUS only.

## New or remaining regression risks

The unresolved new-log addresses could later prove one class static; until a
matching ELF and per-entry flags exist, that remains an open question, not a
permission to cache.

## Decision

**DEFER Phase B — and why:** no immutable class is provable, so the gate at
`cleanup-5.md:107,356` forbids implementation; continue with Task 04.

## Next bounded task

Task 04 — reduce repeated vertex-plan work on the path actually proven hot,
with both lighting modes tested.

## Template record

- **Task / commit / exact source revision:** Task 03; source 2d1652b + Task 06 cold split in 3e03645.
- **What actual work was avoided (not only a 'hit' counter):** None; inventory only. No immutable model class was proven, so no static retention was fabricated.
- **What state and resources remain live / why equivalent:** All game/draw state remains live per picture; vertices stay object-space with per-frame palettes.
- **Correctness tests and deterministic capture hashes:** check_hotpaths.py --reference abb32f5 PASS; no capture hash changed.
- **Normal ELF hot-function sizes and memory high-water:** Hot body execute 0x162c -> 0x105c; helper 0x5bc; fifo_words_impl 0x224c.
- **LOTUS host-side workload comparison (not O3DS time):** Title/field counts recorded; no timing.
- **Real-device checkpoint result, if this is a checkpoint:** Not run.
- **New or remaining regression risks:** Assuming a class is immutable when lighting or matrix state changes; gate defers Phase B.
- **Decision: KEEP / REVERT / DEFER - and why:** KEEP inventory; DEFER Phase B static retention.
- **Next bounded task:** Task 04 vertex-plan decision.
