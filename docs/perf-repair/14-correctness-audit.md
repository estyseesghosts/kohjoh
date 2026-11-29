# Task 14 — end-to-end correctness, resource and stereo-readiness audit

## Task / commit / exact source revision

Task 14 on `perf-repair`; source commit recorded in `15-results.md`. Builds:
both editions, normal and `HGSS_PROFILE=on`, from the clean tree (see
`baseline-manifest.sha256` and the candidate manifest). Detailed LOTUS checks
use HeartGold first; SoulSilver gets a short acceptance smoke.

## Implemented / built / run / verified

- **Implemented:** a compile-time-gated aggregate G3 work census (profile
  builds only) and a cold-path split of rare DS geometry tests (see `06`).
- **Built:** four clean baseline variants and matching candidate variants with
  `tools/game/build_variants.py`; build-info, ELF and logs checked for
  `error:` / `vendored library build failed` / flag mismatches.
- **Run:** LOTUS secondary sessions on card `kohjoh`, 600-frame chunks, captured
  top/bottom screens; profile build used to read `[g3work]` after a window.
- **Verified:** native differential suite and style checks below; byte-level
  capture parity where both builds were normal.

## Native checks (commands + results)

```sh
python tests/native/check_hotpaths.py --reference abb32f5
python tests/native/test_g3_diag.py
python tools/check_unbraced.py
python tools/check_format.py
python tools/check_headers.py
```

`check_hotpaths.py` passes sound, cached/uncached/verify/profile G3, matrix,
dependency, capture, lit-plan, GPU-lighting, cull, pure-state, skipped-frame,
PICA colour/specular/shininess/NORMAL/light-skip checks against the frozen
`abb32f5` reference. `test_g3_diag.py` passes in both profile and normal modes,
including the census invariant and the absence of `[g3work]` in normal builds.

## LOTUS runtime census (host-side workload, not O3DS time)

The profile ELF contains `[g3work]`; LOTUS event history does not surface guest
`NitroPort_Log` output, but the guest writes it to
`sdmc:/3ds/kohjoh/logs/heartgold.log` on the copied card SD. Secondary sessions
on card `kohjoh` were advanced in 600-frame chunks; the game submits 3D frames
at about 30 fps, so the first 600-picture report needs roughly 1,800 emulator
frames. At 20.600 s the first window is all zeros (title screen). At 40.631 s
the field window reports 90,508 FIFO calls / 3,754,882 words, 150 calls and
6,258 words per game frame, with 681,486 emitted vertices, 525,630 indices,
1,309,369 hot ops, 92,483 replay ops, 19,055 block appends and 13,888 cull
skips.

That discovery window also exposed a real accounting bug: the path counters
summed to 90,537, 29 more than `calls`. A lit list that churned twice took the
`vertex_plan` exit *after* `live_decodes` had been incremented, so one call was
counted in two terminal paths. The increment was moved to the direct-decode
site after that exit (`59dcd5f`). On the final clean rebuild the same 3,000-frame
run reports `live 77,351 / never 0 / state 6,760 / block 3,625 / plan 2,772`,
which sums to **90,508 = `calls`** exactly; `live_decodes` dropped by the same
29 that were previously double-counted. The additive invariant now holds at
runtime, not just for the seeded native harness. This is the strongest evidence
that the census counts work rather than merely hits.

The normal-build candidate was advanced 600 frames on the same card with no
guest error and correct intro rendering (captures compared visually; the
native differential hashes are the byte-level authority). No LOTUS run gives a
timing, I-cache or Old 3DS cadence result.

## Scene-class sentinels

Goldenrod idle/walking/camera-pan/map-boundary, Route 34, battle, title,
dark cave, mixed 2D/3D menu, material/texture animation, soft reset, HOME/sleep
are the named sentinels. Evidence available here: the LOTUS intro smoke and the
native differential suite cover state/geometry semantics; a full 4200-frame
field-window capture set is still required before any performance claim.
No known regression was observed in the checks that were run.

## View modes, invalidation and failure paths

1×, legacy 1.25× and exact 2× central crop must be compared before accepting a
renderer change; none of the kept changes alters view extent, text or
WideArt. Cache invalidation/failure tests apply to a static-mesh cache that is
**not implemented** (Tasks 08–11 deferred), so there are no new owned
buffers, eviction paths or GPU retirement states to test.

## Memory audit

The census is compiled out of normal builds; the profile-only snapshot field
adds a few dozen bytes of stack at a once-per-window reporting point. No
linear/VRAM allocation, no new heap store, no cache residency. Old 3DS
application heap/linear heap budgets are therefore unchanged from the
baseline.

## C-style audit

C Guide §1–§18 followed: `snake_case` names, 4-space indentation, braces on
all control bodies, no tabs, 100-column target, local `static` counters,
no `volatile` synchronization, no per-frame allocation, bounded arithmetic
(integer additions only), internal header included first where relevant,
profile-only fields compiled out of `HGSS_PROFILE_OFF`, comments explain why
the census exists and why the cold-path split preserves order. `check_unbraced.py`
and `check_headers.py` pass. The pinned clang-format 18.1.8 was run from the
local venv against the repository `.clang-format`; the baseline already had
pre-existing layout violations in `kj_g3.c`/`kj_g3_diag.c`, and the new
`replay_exec` macro was aligned so this pass adds none (violations went from
19 at baseline to 17 at the candidate). No `kj_g3*.c` line exceeds 100 columns.

## Stereo design readiness

The kept change does not bake view/projection into persistent positions and
does not duplicate vertex storage per eye. All vertices remain object space
with per-frame matrix palettes (`kj_bridge.h:110-116`); the census records only
counts. Stereo is **not implemented**.

## Regression traps / gate

Game-visible DS register reads, animation and translucency can diverge without
a single screenshot showing it; the native differential suite is the check
used here. Sound cannot be tested in LOTUS.

## Decision

**KEEP** the verified diagnostic and cold-path changes; no known correctness
regression. Remaining unsupported 3D effects (fog, edge marking, toon/shadow
gaps) are unchanged from the baseline and out of scope.

## Next bounded task

Task 15 — final keep/revert decision and handoff, with explicit hardware caveat.

## Template record

- **Task / commit / exact source revision:** Task 14; source 59dcd5f (census fix) + docs 1bb945d.
- **What actual work was avoided (not only a 'hit' counter):** None in the audit itself; the retained changes are the census and cold-path split.
- **What state and resources remain live / why equivalent:** No new renderer path; no static cache; vertices remain object-space with per-frame palettes.
- **Correctness tests and deterministic capture hashes:** check_hotpaths.py --reference abb32f5 PASS; test_g3_diag.py PASS both modes; unbraced/header checks PASS; pinned clang-format 18.1.8 run from the local venv, with no new violations introduced by this pass (pre-existing ones remain out of scope).
- **Normal ELF hot-function sizes and memory high-water:** execute 0x105c; helper 0x5bc; fifo_words_impl 0x224c; no new allocation, memory high-water unchanged.
- **LOTUS host-side workload comparison (not O3DS time):** 3,000-frame profiler run reached the field window; 90,508 calls / 3,754,882 words per 600 pictures; counts, not O3DS time.
- **Real-device checkpoint result, if this is a checkpoint:** Not run; LOTUS only.
- **New or remaining regression risks:** Runtime census overlap was found and fixed; no known rendering regression in the checks run.
- **Decision: KEEP / REVERT / DEFER - and why:** KEEP - no known correctness regression; audio and full field sentinel set still unverified.
- **Next bounded task:** Task 15 final results and hardware handoff.
