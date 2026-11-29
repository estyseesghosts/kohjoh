# Task 06 — audit and reduce the actual ARM11 hot instruction footprint

## Task / commit / exact source revision

Task 06 on `perf-repair`; clean baseline source `b58cef2...`, normal ELF
`build/kj-gold-normal/pokeheartgold-3ds.elf` SHA-256
`7e069842bfb6e06b342e32a29ee8b9ccb5dc99e6edb13910045e34d50df8c12f`.

## Before: hot-function sizes (`arm-none-eabi-nm -S --size-sort`, normal ELF)

| Symbol | Bytes | Hex |
| --- | ---: | --- |
| `fifo_words_impl` | 8780 | 0x224c |
| `execute` (contains inlined `execute_body`, BOX/POS/VEC tests) | 5684 | 0x162c |
| `decode_words_impl` | 1460 | 0x594 |
| `vertex_plan` | 1420 | 0x58c |
| `fast_vertex` | 1372 | 0x55c |
| `submit_vertex` | 1112 | 0x458 |
| `kj_g3d_draw` | 676 | 0x2a4 |
| `Transfer` (DMA bridge) | 544 | 0x220 |
| `draw_batch_direct` | 524 | 0x20c |
| `normal_color` | 1752 | 0x6d8 |
| `texgen` | 244 | 0xf4 |

`fifo_words_impl` + `execute` = 14,464 bytes (14.1 KiB), close to the Old 3DS
16 KiB I-cache. This is **not** a claim that both execute concurrently; the
Coffeepot I-cache cliff was measured with synthetic straight-line code, LOTUS
does not model the I-cache, and no Old 3DS PMU run is available in this pass.

## Source change: cold geometry tests out of the hot opcode switch

`BOX_TEST` (op 0x70), `POS_TEST` (0x71) and `VEC_TEST` (0x72) are the largest
inlined blocks in `execute_body` (`kj_g3.c:1208-1308`) but are rare relative to
replayed state/vertex commands (2,033 box tests versus 115,680 display-list
operations in the frozen window). They now live in one `noinline` helper called
only for those three opcodes. Their order, GXSTAT writes, `s_coord` mutation,
clip/vector matrix reads and frame counters are unchanged — the helper is a
pure code motion, not a semantic change.

## After: sizes and differential evidence

| Symbol | Before | After | Delta |
| --- | ---: | ---: | ---: |
| `execute` (hot switch) | 0x162c = 5,684 B | 0x105c = 4,188 B | **-1,496 B (-26%)** |
| `execute_geometry_tests` (cold, new) | — | 0x5bc = 1,468 B | +1,468 B |
| `fifo_words_impl` | 0x224c = 8,780 B | 0x224c = 8,780 B | 0 |
| `vertex_plan` / `fast_vertex` / `submit_vertex` / `decode_words_impl` | unchanged | unchanged | 0 |

The two functions together are 5,656 B versus 5,684 B before, so the cold
split also removed a little switch overhead; the important result is that the
**common** path now fetches 4,188 B instead of 5,684 B. `fifo_words_impl` +
hot `execute` is 12,968 B (12.7 KiB), down from 14,464 B (14.1 KiB), leaving
more margin below the 16 KiB I-cache cliff. This is a footprint measurement,
not an O3DS speed claim.

Candidate normal ELF: `build/kj-gold-normal/pokeheartgold-3ds.elf`, 13,695,992
bytes; `.3dsx` 5,958,016 bytes. Native differential hashes are unchanged from
the clean baseline (`check_hotpaths.py --reference abb32f5` PASS, including
cull `f88f16d21d934509` which exercises the moved BOX/POS/VEC code).

## Correctness tests

`python tests/native/check_hotpaths.py --reference abb32f5` passes with the
same output hashes as the baseline; `test_g3_diag.py`, `check_unbraced.py` and
`check_headers.py` pass. The pinned clang-format 18.1.8 was found at
`C:/Users/terezi/AppData/Local/Temp/opencode/clang312-venv/Scripts/clang-format.exe`
and run with the repository `.clang-format`: the baseline already had 19
layout violations in `kj_g3.c` (mainly the pre-existing 80-column `replay_timed`
macro). The new `replay_exec` macro alignment was adjusted to the 100-column
pinned style, leaving this change with **no new formatter violations** (17
remain, all pre-existing). No `kj_g3*.c` line exceeds 100 columns.
No `__aeabi_*div*` / `.f64` was
introduced; the change adds only a direct `bl` on a rare opcode and removes
instructions from the common switch body.

## LOTUS host-side workload comparison (not O3DS time)

Normal-build captures taken with the same save/frame protocol are compared
byte-for-byte; a footprint change is otherwise invisible in LOTUS, which does
not model the I-cache. No speed claim is made from it.

## Real-device checkpoint

Not run — LOTUS only. Hardware Checkpoint A (Task 07) remains a user action.

## New or remaining regression risks

Function order in the linker output can shift; the normal ELF and both editions
are rebuilt cleanly to avoid a stale-object mix. The helper's direct call is
predicted by the ARM11 return stack (`BL`/`BX lr`), unlike an indirect call.

## Decision

KEEP if the measured normal ELF shows a reduced `execute` body with unchanged
differential hashes and no code growth elsewhere; otherwise REVERT.

## Next bounded task

Task 07 — package the cumulative Phase A candidate for the hardware checkpoint.

## Template record

- **Task / commit / exact source revision:** Task 06; source 2d1652b, code 3e03645.
- **What actual work was avoided (not only a 'hit' counter):** Hot execute() body 5,684 -> 4,188 bytes (-26%); rare BOX/POS/VEC tests moved to a noinline helper; no command skipped.
- **What state and resources remain live / why equivalent:** GXSTAT writes, s_coord mutation and clip/vector reads still execute at the same point in the stream.
- **Correctness tests and deterministic capture hashes:** check_hotpaths.py --reference abb32f5 PASS; cull hash f88f16d21d934509 unchanged; test_g3_diag.py PASS.
- **Normal ELF hot-function sizes and memory high-water:** execute 0x162c -> 0x105c; helper 0x5bc; fifo_words_impl 0x224c; no new allocation.
- **LOTUS host-side workload comparison (not O3DS time):** Normal-build 600-frame smoke ran clean; LOTUS is not an I-cache authority.
- **Real-device checkpoint result, if this is a checkpoint:** Not run; hardware Checkpoint A pending.
- **New or remaining regression risks:** One extra direct call on ops 0x70-0x72 only; clean rebuild avoids stale objects.
- **Decision: KEEP / REVERT / DEFER - and why:** KEEP - real hot-footprint reduction with unchanged differential hashes.
- **Next bounded task:** Task 07 Phase A checkpoint decision.
