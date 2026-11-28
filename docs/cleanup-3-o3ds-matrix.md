# Old 3DS performance and gameplay matrix (cleanup-3 Task 19)

## Status: PENDING — no Old 3DS attached

This task is evidence-only. No physical Old 3DS was available to this
worktree, so **no before/after hardware measurements, p50/p95 figures, frame
interval distributions or gameplay results were collected**. Nothing here is
estimated from host, emulator or windowed runs; those are not O3DS evidence.
Emulator, windowed and scripted-input checks also require explicit user
permission before running, which was not given.

Acceptance for this task is therefore **not met** until the matrix below is
run on hardware. It is recorded as pending rather than marked passed.

## Required protocol

- One physical Old 3DS, the same edition, input trace, render configuration and
  **normal-build** flags for every before/after pair.
- At least 600 displayed pictures per performance run, ideally three matching
  runs where practical.
- The profile build may explain a bottleneck, but must never be compared
  directly against normal-build frame times.
- Flag a repeatable p50 or p95 regression over 5%, any new sustained 30 Hz
  deadline failure, new presentation skips, or new visual corruption.
  Investigate and repeat before accepting a result as noise.
- Do not disable rendering, drop geometry, change field settings, raise clocks
  or substitute New 3DS measurements.
- Establish whether each failure exists in the original baseline; list
  pre-existing versus newly introduced issues separately.

## Scenario matrix — all pending

| Scenario | Primary risks | Status |
| --- | --- | --- |
| HeartGold intro and Ho-Oh | Lit geometry, W-buffer, frame submission, audio | pending |
| SoulSilver intro and Lugia | Edition-specific geometry, animation, textures | pending |
| Goldenrod idle | G3 cache-hit efficiency, retained 2D reuse | pending |
| Goldenrod walking | Changed display lists, palette snapshots, invalidation | pending |
| Route 34 and grass | Producer capture, scene changes, 3D culling | pending |
| Wild and trainer battles | BG/OBJ priorities, blending, native text, transitions | pending |
| Field menus, bag, party and PC | Retained layers, OAM, text, screen switching | pending |
| Fly and dark-cave effects | Window/scissor/brightness correctness | pending |
| Native 1× and 2× field modes | Offscreen state restoration and scaling | pending |
| HOME, suspend, close and restart | Resource lifetime, GPU completion, audio | pending |
| Whirl Islands Lugia event | Existing hardware crash regression tracking | pending |
| Pokémon deposit | Existing functional failure regression tracking | pending |

## Metrics to collect per performance scene

Game-logic p50/p95; active CPU time; frame interval distribution; skipped
presentations; GPU wait and submission time; G3 FIFO calls/words; retained-list
hits/misses; texture uploads and comparison work; G2D reuse/rebuild counts;
command-buffer usage; available memory. The wide-art key cost counters added in
Task 10 (`docs/cleanup-3-wideart-measurement.md`) are read in the profile build
only and are likewise unmeasured on hardware.

## What this worktree can and cannot establish

Host differential gates prove that cached, uncached and verified geometry agree
and that the four variants build. They do not prove frame-budget neutrality for
the cross-translation-unit lookup introduced in Task 11, nor any O3DS visual or
timing property. Those questions remain open until the matrix is run.
