# Task 01 — frozen reference, rollback, protocol and acceptance sheet

## Task / commit / exact source revision

Task 01 of `docs/cleanup-5.md`. Work branch `perf-repair`, created from the
inspected head `abb32f53212c1d2d8beed0ead577e220ff00904e` (`cleanup-2`). The
assignment document was committed as `b58cef26145af45a1e73241f915c237ff5b13fdb`
so every build stamp is clean. Rollback tag: `perf-repair-baseline` (that SHA).
Tools and state recorded at freeze time:

| Item | Value |
| --- | --- |
| Branch / tree | `perf-repair`, clean before each build |
| Inspected source SHA | `abb32f53212c1d2d8beed0ead577e220ff00904e` |
| Build source SHA | `b58cef26145af45a1e73241f915c237ff5b13fdb` (document-only commit) |
| decomp pin | `8cbb4a19ab781611ff1767035dcaea6b47baeded` |
| Patch stack | 109/109 applied, 0 missing (`python tools/game/check_patches.py`) |
| Toolchain | devkitARM r68-1, gcc 16.1.0, binutils 2.46.0, newlib 4.6.0; libctru 2.7.1-1, citro3d 1.7.1-2, citro2d 1.7.0-1, 3dstools 1.3.1-3 |
| Edition / config | HeartGold and SoulSilver, `field_scale=1x`, legacy text |
| Device / mode | Reference log from New 3DS held at Old 3DS 268 MHz; **not** an O3DS certificate. Application mode: normal 64 MiB; no L2, no CPU speedup |
| Test target | LOTUS v0.1.4 / CITnLO over MCP only, Old 3DS profile, muted audio, guest ticks — correctness and *host-side workload counts* only |

## What actual work was avoided

None. This task freezes evidence; no renderer change is permitted.

## Frozen evidence — the last hardware run

`heartgold-2.log` is not present in this checkout; its numbers are quoted verbatim
from `docs/cleanup-5.md` (last run, `ce513d3-dirty-prof`). They are **not** local
measurements and **not** measurements of `abb32f5`. The earlier `ce513d3-prof`
run is a comparison only. Windows 3–14 are the heavy field; window 17 is the light
control. Denominators matter: 600 submitted pictures span more than 600 game
frames.

| Counter | Heavy (w3) | Light (w17) |
| --- | ---: | ---: |
| `[gamecpu]` active logic+publish p50 | 46,258 µs | 27,546 µs |
| `[perf]` logic p50 | 35,485 µs | 18,217 µs |
| `[perf]` publish p50 | 11,389 µs | 8,028 µs |
| `[perf]` CPU G3D p50 | 5,954 µs | 4,200 µs |
| `[perf]` CPU G2D p50 | 1,450 µs | 1,446 µs |
| FIFO words / game frame | 35,096 | 16,758 |
| Display-list operations | 115,680 replays, almost all cache hits | much less |
| Draws / picture | ~110 | 88 |
| Triangles / picture | 3,918 | 2,166 |
| Presents skipped / 600 pictures | 274 | 0 |
| 2D atlas lookups / conversions | 0 / 0 | 0 / 0 |
| Completed GPU draw | ~4 ms | ~3 ms |

Interpretation carried forward: heavy Goldenrod is CPU limited; the atlas fix in
`abb32f5` cannot affect a window with zero atlas work; GPU completion wait is
effectively zero; present skipping is symptom management, not the cause. No LCD
scanout timing exists — `[frame]` is submission cadence.

## Immutable baseline package and rollback

Four variants are built sequentially from the clean tagged source with the
existing `tools/game/build_variants.py`, normals first:

```sh
C:/devkitPro/msys2/usr/bin/bash.exe -lc '
  cd /c/Users/terezi/workdir/nintendo-homebrew/kohjoh-cleanup-2
  python tools/game/build_variants.py --only gold-normal --only silver-normal -j 32
  python tools/game/build_variants.py --only gold-prof --only silver-prof -j 32'
```

The pre-existing `ce513d3` artifacts were preserved **before** rebuilding, at
`build/perf-repair-evidence/rollback-ce513d3/` (four full variant trees plus
their build logs). This matters: their `.build-info.txt` says `build: ce513d3`,
so they are a different binary from the dirty profiled run and from `abb32f5`.
Never mix them into an `abb32f5` measurement.

Artifact hashes, ELF sizes and build-info for the clean `abb32f5` baseline are
recorded in `baseline-manifest.sha256` and each `*.build-info.txt` under
`build/kj-<variant>/`. Build logs were scanned for `error:`,
`vendored library build failed`, and flag mismatches; results are in
`baseline-build-check.md`.

## Single hardware comparison protocol (for the two user checkpoints)

1. Same saved Goldenrod position/camera (the benchmark save used by the prior
   A/B), no scripted input (a script disables present skipping), no CPU speedup,
   `field_scale=1x`, legacy text, steady audio.
2. Warm up, then record at least **three settled 600-submission windows** in the
   heavy field, plus one lighter-field control window.
3. Record the actual model. N3DS-underclock is a useful proxy but is not an O3DS
   certificate. Record application memory mode, clock/L2 and build SHA.
4. Normal build is the speed test; a cadence-only diagnostic may add aggregate
   counts. `HGSS_PROFILE=on` is for attribution only.
5. At each checkpoint record: submission intervals, skipped presents, p50/p95/p99
   where available, audio underruns, crashes, peak memory, and visual state.

## Acceptance sheet

Baseline medians are from the quoted hardware log only; LOTUS supplies workload
counts and exact captures, never O3DS time. Invented normal-build timings are
forbidden; an unavailable field is written `unavailable`.

| Metric | Heavy baseline (hardware, quoted) | LOTUS workload proxy | Target / gate |
| --- | ---: | ---: | --- |
| Active logic+publish p50 | 46,258 µs | unavailable (emulator) | — |
| Active logic+publish p95 / p99 | unavailable in quote | unavailable | ≤25 ms / ≤30 ms stretch |
| Submission cadence | skips 274/600 | measured via captures/state | sustained 2-refresh, no steady skips |
| FIFO words / game frame | 35,096 | counted in profile builds | reduction from eliminated work |
| Active G3D CPU | 5,954 µs | unavailable | reduction from eliminated work |
| Presents skipped | 274 / 600 | not representative in LOTUS | zero in steady field |
| Audio underruns | not in quote | audio muted in LOTUS | zero on hardware |
| Peak memory | not in quote | host-side only | within Old 3DS 64 MiB budget |

Candidates are compared at whole-frame level with identical build flags, edition,
1× mode, pack and save. A sampled counter drop without a work or stage reduction
is not a result.

## One-command smoke / documented commands

- Native differential suite: inside devkitPro MSYS2,
  `python tests/native/check_hotpaths.py --reference abb32f5`.
- LOTUS smoke: create a secondary session from card `kohjoh` with asset
  `kj2-gold-normal`, advance 600 frames in one `lotus_run_until`, capture both
  screens with `lotus_capture_image`, and read the guest log with
  `lotus_debug {operation:"logs"}`. This was executed successfully during Task 01.

## Correctness tests and deterministic capture hashes

LOTUS Task 01 smoke: session `4500000000000000606c87f4f259ec18`, asset
`kj2-gold-normal`, card `kohjoh`, 600 frames, source hash
`64883d2940e01a4fc0a636274511dd6239598616`, CITnLO worker
`c8417f0e3a3b357896d3f9b914cfd6ef493a22ed8c7aecc232b19a657c63c437`. The guest
booted the Game Freak splash (top and bottom captures inspected); no guest error.
The `kohjoh-prof` card is broken on this host (missing files), so it is not used.

## Normal ELF hot-function sizes and memory high-water

Recorded before edits in Task 06; none changed here.

## LOTUS host-side workload comparison (not O3DS time)

No A/B candidate exists yet.

## Real-device checkpoint result

Not run: this pass is restricted to LOTUS/MCP testing. Checkpoints A and B are
user hardware actions defined by the protocol above.

## New or remaining regression risks

`heartgold-2.log` is unavailable locally, so the frozen baseline numbers cannot
be independently re-derived; they are attributed, not invented. The `ce513d3`
builds are a different binary from `abb32f5`.

## Decision

**KEEP** — clean source SHA, tag, patch freshness, toolchain and protocol are
established; no renderer change was made.

## Next bounded task

Task 02 — truthful G3 work census and exact hot-path classification.

## Template record

- **Task / commit / exact source revision:** Task 01; baseline commit b58cef26145af45a1e73241f915c237ff5b13fdb (tag perf-repair-baseline).
- **What actual work was avoided (not only a 'hit' counter):** None; this is the frozen baseline and measurement protocol.
- **What state and resources remain live / why equivalent:** All DS state, geometry, lighting and primitive semantics unchanged; only evidence files added.
- **Correctness tests and deterministic capture hashes:** check_hotpaths.py --reference abb32f5 PASS on the frozen source; native hashes in 00-baseline.md.
- **Normal ELF hot-function sizes and memory high-water:** fifo_words_impl 0x224c, execute 0x162c, vertex_plan 0x58c; no new allocation.
- **LOTUS host-side workload comparison (not O3DS time):** Boot smoke only; counts, not O3DS time.
- **Real-device checkpoint result, if this is a checkpoint:** Not run; hardware protocol defined but no checkpoint executed.
- **New or remaining regression risks:** Stale-object/file-handle contamination; controlled by clean rebuilds and stopping LOTUS sessions.
- **Decision: KEEP / REVERT / DEFER - and why:** KEEP - clean SHA, tag, patch/toolchain record and protocol.
- **Next bounded task:** Task 02 path census.
