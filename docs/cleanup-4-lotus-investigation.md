# LOTUS investigation of `docs/cleanup-4.md` (1× Goldenrod)

## Scope and method

All emulator runs used **LOTUS v0.1.4 / CITnLO over MCP only**, on the card
`kohjoh-prof` (same save, same staged `script.txt`, same `kj2-gold-prof`
build from `build/gold-prof/`). For each view mode the session was created
paused, advanced 4200 guest frames in 600-frame chunks, and the profiler's
600-frame window 3 (the settled field scene) was read from the session's
guest log. Symbols were bound with `load_symbols` against
`kj2-gold-prof-elf`; LOTUS verified `.text` and `.rodata` byte-for-byte from
guest memory (`mapping: verified_bytes`, 31313 symbols, load bias 0).

This is **emulator-only evidence**. LOTUS does not implement the DS
`ControlPerformanceCounter` SVC, and guest time is not O3DS timing authority.
No hardware frame rate or CPU budget is claimed here.

## 1. Call sites in `cleanup-4.md` are resolved

Symbolized with the verified ELF (addresses from the older log, resolved in
this build — names are plausible but re-check against the exact build that
produced those logs before treating them as authoritative):

| Address in `cleanup-4.md` | Resolves to | Source |
| --- | --- | --- |
| `0x56fea8` (63-word list caller) | `releaseMdlTex_Internal_ +96` | `libraries/hgss_nns/g3d_mdl_bind.c:57` |
| `0x40e138` / `0x40e130` | `ReadMsgDataIntoU16Array +4` / `MsgDataGetCount +84` | game message-data code |
| `0x572afc` | `NNSi_G3dFuncSbc_BBY +796` | `libraries/hgss_nns/g3d_sbc.c:648` |
| `0x18b5cf8` (5204-word list) | `gMapLoadPrimaryBuffers +199368` | `ovl_bss_field`, i.e. a **data** address in the field overlay |
| `0x6b52f0` (63-word list) | `OSi_VFrameCount +0` | `.bss`, i.e. a **data** address |

Fresh `dltop` callers from the 1× run, symbolized in the same verified build:

| Caller | Function | Character |
| --- | --- | --- |
| `0x58d990` | `Transfer +512` (`src/compat/nitro/src/port_dma.c:116`) | dominant source of cached display lists: the DMA shim |
| `0x56f140` (63-word list) | `NNS_G3dGlbFlushP +92` (`g3d_glb.c:68`) | NNS global-state flush, hit every time |
| `0x571d94` (6 words, 192 samples) | `NNSi_G3dFuncSbc_MAT_InternalDefault +1056` (`g3d_sbc.c:236`) | short material setter |
| `0x573288` (3 words, 171 samples) | `NNSi_G3dFuncSbc_POSSCALE +88` (`g3d_sbc.c:893`) | short scale setter |
| `0x572740` (18 words) | `NNSi_G3dFuncSbc_BB +680` (`g3d_sbc.c:580`) | billboard command |
| `0x40d3d0` (3 words) | `GF3d_RunBoxTest +92` | game box test |
| `0x56d798` / `0x56d670` | `NNSi_G3dSendJointSRTMaya +176` / `...SRTBasic +56` | joint SRT setters |
| `0x572384` / `0x5723d0` (1 word) | `NNSi_G3dFuncSbc_NODEDESC +840` / `+916` | node descriptors |
| `0x6b42f0`, `0x69f1f4`, `0xa3fc5c` | `NNS_G3dGlb` (`.bss`), `gBillboardCmd` (`.data`), `NitroPort_MainMem +250972` | list/storage data addresses |

**Conclusion:** the repeated FIFO producers are the game's NNS G3D command
stream (SBC handlers, `NNS_G3dGlbFlushP`) entering through kohjoh's `Transfer`
DMA shim. They are not kohjoh replay code. Batching them upstream would have
to recognize NNS SBC emission patterns; these commands mutate live DS state,
so merging across barriers/tests/unfinished primitives is unsafe.

## 2. Controlled view-mode comparison (same save, build, scene, window 3 / 600 frames)

| Counter | legacy | 1× | 2× |
| --- | --- | --- | --- |
| World projection reported by game | `legacy` | `1x` | `2x` (not a fallback — log line `world projection 2x`) |
| 3D batches | 16321 | **18027 (+10.5%)** | 15897 |
| Draws | 14321 | **16027 (+11.9%)** | 13897 |
| Triangles | 388184 | **431432 (+11.1%)** | 342604 |
| FIFO words / frame | 5170 | **5439 (+5.2%)** | 5170 |
| Commands / frame | 691 | 725 | 691 |
| Display lists replayed / decoded | 14529 / 269 | **15275 / 272** | 14529 / 269 |
| Sampled replay ticks (≈10 ms per picture at 268 MHz) | 2623354 | **2897689 (+10.5%)** | 2582918 |
| Sampled decode ticks | 1309755 | 1314579 | 1285658 |
| Sampled block-copy ticks | 201381 | **379706 (+89%)** | 171472 |
| Box tests culled | 1391 / 2033 | **963 / 2033** | 1391 / 2033 |
| `g3d` p95 / `publish` p50 (guest µs) | 3456 / 4205 | 3456 / 4205 | 3456 / 4205 |

1× genuinely costs more: ~10–12% more batches, draws and triangles, ~10.5%
more replay time, and nearly double the block-copy time. The cull rate drops
from 68% to 47% because the wider view legitimately exposes more objects.
Fresh 1× `dltop` entries contain copy-heavy cached lists (35,247 and 32,415
copy ticks, 21,888 and 20,064 copy bytes) that are absent from legacy/2× —
these are the newly visible models. 2× is a zoomed crop: it shows *less*
geometry, consistent with the user's observation that it looks blown up.

## 3. Where replay time actually goes

For the 1× field window: sampled total 5,929,797 ticks; decode 1,314,579
(22%); replay 2,897,689 (49%). The nested timers inside replay measure only
379,706 copy ticks (13% of replay) and 48,299 layout ticks (2%). **~85% of
replay time is un-instrumented.** `dltop` confirms it: the largest cached
lists show replay ticks of 59,060–67,196 with `copy=0` — the cost is
`execute()` of state commands plus per-block matrix-palette lookups, not
vertex copying. Removing copies alone cannot recover the replay budget, as
`cleanup-4.md` already suspected.

`display lists: 15275 replayed, 272 decoded, 0 uncacheable` confirms a ~98%
cache hit rate; the problem is the work done *on* a hit, not misses.

## 4. Claims in `cleanup-4.md` checked against this run

- **"Zero successfully joined batch groups" — not true in this scene/build.**
  Window 3 reports `join groups 560 joined 240 (batches 2240) declined 320`
  in legacy, 1× and 2×. Joining works; 320 groups are still declined. Before
  trying to merge more batches, find why those 320 fail `join_key_equal()`
  (translucent ordering and state compatibility are the intended guards).
- **Frame skipping** — `presents skipped 0` in all three windows, with a
  submission interval of 2 V-blanks (30 Hz). The emulator host is fast, so
  `kj_pacing_behind()` never fires; LOTUS cannot validate the hardware skip
  count. Coffeepot `ctr/engineering/PICA200/frame-pacing.md` documents the
  intended V-blank/`C3D_FrameRate` mechanism.
- **Audio** — LOTUS mutes audio and the profiled build's guest PMU reads fail
  here (`ControlPerformanceCounter` unimplemented), so the ~12% hardware
  mixer cost cannot be re-measured in LOTUS.
- **Draw cost** — `ctr/engineering/PICA200/pica200-command-pipeline.md`
  confirms `C3D_DrawElements()` only records register writes in a CPU-side
  command list; the PICA consumes it at frame end through GSP. The measured
  CPU-side draw preparation cost is therefore plausible, but its absolute
  value is hardware-only.

## 5. Priorities for locking 1× at 30 fps on O3DS

1. **Instrument replay internally** (state commands, visibility, matrix
   palette, block assembly) with a switch that is compiled out of normal
   builds. `KJ_G3_PROFILE` is too expensive (~390 ticks per command) and the
   docs warn against it for ordinary measurements. The coarse timers leave
   ~85% of replay unexplained; target that before changing algorithm.
2. **Reduce state-command replay on cached geometry lists.** `dl_state_replay`
   already snapshots a pure prefix for state-only lists (the 63-word
   `NNS_G3dGlbFlushP` case), but geometry-bearing cached lists still call
   `execute()` for every event. The source comment at `kj_g3.c:3044` records
   that NNS rewrites only the last command word per model while camera,
   lights and material stay fixed for a picture — a prefix snapshot for those
   lists is the most direct attack on the ~10.8 ms replay estimate.
3. **Fix the 320 declined join groups** before inventing new batch merging;
   preserve translucent ordering. Fewer `C3D_DrawElements()` calls reduce the
   CPU command-recording cost described in the PICA command pipeline page.
4. **1×-specific geometry**: the new copy-heavy lists are genuinely visible;
   do not cull them. If anything, review the 1/16 guard margin in
   `cull_planes()` only after visual A/B on hardware.
5. **Validate every candidate on O3DS with matching normal/profile builds**
   at the same field position. LOTUS is useful for deterministic regressions
   and symbolized call-site evidence, not for the 30 fps claim.

## 6. Refined replay instrumentation (implemented and measured)

`KJ_G3_REPLAY_DIAG` is a new compile-time switch (off in every normal build)
in `src/runtime/kj_g3.c`, `kj_g3_diag.c` and `kj_g3_diag_internal.h`. It adds a
`[g3replay]` line beside `[g3sample]` splitting sampled replay ticks into state
commands, visibility tests, matrix/batch lookup, tail state restoration and
the existing copy timer. Because `svcGetSystemTick()` is expensive, it rotates
one timed stage per sampled FIFO call and reports the per-stage sample counts
and replay call/execute counts, so probe cost stays small. Repo style checks
(`check_unbraced.py`) pass; `clang-format 18.1.8` is not installed here.

Built with:
`HGSS_PROFILE=on python tools/game/hgss_game.py --root build/upstream --target 3ds --out build/gold-prof -j 32 --define KJ_G3_REPLAY_DIAG`

Measured in LOTUS at 1×, same save, 600-frame field window (window 3):

```
[g3sample] samples 1122 total_ticks 6265010 decode_ticks 1314579 replay_ticks 3228201
[g3replay] state 145810 visibility 82692 palette 42371 tail 10848 copy 331324
           remainder 2615156; stage samples 296/273/296/257 calls 219 execs 1265
```

Baseline build without the switch reported `replay_ticks 2897689` in the same
scene; the refined probes add only ~11% (earlier per-command probes added 46%
and were rejected). **~81% of replay ticks remain unattributed** even after
timing all four replay stages plus copies. Combined with the host's
`active logic+publish` p50 of ~4.8 ms, that confirms `cleanup-4.md`'s own
warning: the sampled replay figure is an extrapolated diagnostic, not a CPU
budget that can be added to stage medians. Do not optimize against it directly.

Next instrumentation step: compile-time A/B builds that remove one stage at a
time (no tick probes) and compare whole-window `perf`/`gamecpu` medians, or use
an O3DS PMU capture. A finer per-command tick probe is not viable on ARM11.

## 7. Compile-time stage A/B attribution (no tick probes)

Built four variants into `build/gold-prof` and ran each on the same 1×
Goldenrod save for 4200 frames (LOTUS MCP). Window 3 (600 frames):

| Variant | `active logic+publish` p50 | `g3d` p95 | `publish` p50 | sampled replay ticks | 3D batches / draws |
| --- | --- | --- | --- | --- | --- |
| baseline | 4838 µs | 3456 µs | 4206 µs | 2,889,112 | 18027 / 16027 |
| `KJ_G3_REPLAY_NO_STATE` | 4835 µs | 3475 µs | 4206 µs | 2,400,763 | 14011 / 12011 |
| `KJ_G3_REPLAY_NO_BLOCK` | 4838 µs | 3387 µs | 4206 µs | 2,251,363 | 13203 / 11203 |
| `KJ_G3_REPLAY_NO_TAIL` | 4838 µs | 3456 µs | 4206 µs | 2,885,438 | 18027 / 16027 |

Removing **all** replay state execution, **all** retained-block assembly, or
the tail restoration changes whole-window CPU p50 by at most 3 µs, and
`publish` not at all, even though the sampler's replay figure drops 17–22%.
The sampled replay number is therefore not a usable budget for the 1× CPU
cost. In this emulator the measurable CPU is `publish` p50 4206 µs, mostly
`g2d` p50 3414 µs; `gpu_wait` is 3 µs.

Two join optimisations were also implemented, built, measured and **reverted**:
- retrying a shorter prefix when `draw_joined` overflows: draws 16027 → 15947,
  `g3d` p95 3456 → 3932 µs (worse);
- capping join groups at the palette capacity: draws 16027 → 15547, `g3d` p95
  3456 → 4299 µs (worse).

Both added failed `draw_joined` remaps that cost more than the saved draws.
The baseline binary was restored from `build/gold-prof-baseline`.

**Implication for the 1× 30 fps target:** replay and joins are not the lever
the measurements point at. A targeted optimisation must be chosen and timed
on O3DS with matching normal/profile builds; LOTUS cannot supply that timing.
This is the remaining blocker: hardware access is required before any further
code change can be justified as an improvement.

## 8. The actual CPU lever: redundant atlas tile conversion

Section 7 showed that replay and joins are not measurable levers in LOTUS;
the dominant cost is `publish` p50 ~4.2 ms, of which `g2d` is p50 ~3.4 ms.
The next step attributed `g2d` before changing it.

### Attribution

A temporary `KJ_ATLAS_NO_CONVERT` switch keeps all atlas bookkeeping but skips
the per-texel conversion loops. On the same 1× field window (window 3, 600
frames) it moved `g2d` p95 from ~17,794 µs to ~13,848 µs, identifying tile
conversion as a large part of the `g2d` tail. The atlas counters explain why:
of 52,845 conversions in that window, 51,945 were caused by a palette version
bump alone and only 36 by changed tile bytes. Palettes bumped 455 times per
600 frames (~3.7 indices changed each), and almost every bump invalidated
every cached tile that used the palette even when the changed indices were
unrelated to that tile.

### Rejected variants

- **Epoch per palette index.** A slot stored the maximum epoch of the indices
  its tile used; a bump only invalidated slots whose indices actually changed.
  Conversions fell ~80%, but window timing did not improve: the 64/32-entry
  walk on the bump path costs as much as the conversion it avoids. Reverted.
- **Palette-level used mask.** One monotonic "indices used by any slot" mask
  per palette avoided most bumps but was too conservative (442 bumps instead
  of 455; conversions stayed ~52,845). Reverted.

### Adopted: per-slot index mask + short palette change history

`slot_info` stores a `used_idx[8]` mask of indices present in the tile (index 0
is transparent and omitted). Each `kj_palette` records the indices changed by
its most recent bump. When a cached slot is exactly one version behind, the
lookup tests that mask against the slot's own mask with eight word ANDs; a
slot further behind always reconverts. Therefore the fast path can skip work
but can never retain stale texels. A tile's bytes are still compared every
lookup, so a VRAM write the renderer did not see cannot produce stale tiles.
The new masks are required for correctness and are kept in normal builds; the
new counters are compiled out with `HGSS_PROFILE_OFF`. No write tracking or
hashing of live memory is used.

Window 3 (same save, build, field position, 600 frames):

| Counter | Baseline | Optimized (one-version history) |
| --- | --- | --- |
| Atlas lookups | 1,101,728 | 1,101,728 |
| Conversions | 52,845 | **19,153 (−64%)** |
| Palette bumps | 455 | 455 |
| `conv pal-only` | 51,945 | 18,253 |
| `g2d` p50 / p95 (guest µs) | 3,422 / 17,794 | 3,422 / **16,139** |
| `publish` p50 / p95 (guest µs) | 4,203 / 21,870 | 4,203 / **20,435** |
| `active logic+publish` p50 (guest µs) | ~4,838 | 4,835 |

`check_unbraced.py` passes on every modified source. The temporary A/B-only
switches (`KJ_ATLAS_NO_CONVERT`, `KJ_G2D_NO_QUADS`,
`KJ_G3_REPLAY_NO_STATE/BLOCK/TAIL`) were then removed; the retained switches
are `KJ_G3_REPLAY_DIAG` (documented instrumentation, off in normal builds) and
`KJ_ATLAS_NO_SKIP` (reproduces the visual A/B above). A profile-off build
exposed and fixed one gating bug (`nchanged` was referenced only by profiler
counters). Final builds from the cleaned sources both exit 0: profile-on
`build/gold-prof/pokeheartgold.3dsx` (5,988,424 bytes) and normal
`build/final-normal-check/pokeheartgold.3dsx` (5,980,032 bytes). The final
profile build was re-run in LOTUS for 4200 frames and its raw captures are
again byte-identical (`6555f9b7` / `ec153d4d`) with the window-3 counters
above unchanged.

Visual identity was checked rather than assumed. The same source was built
twice, with and without `KJ_ATLAS_NO_SKIP`, and both runs advanced 4200 frames
on the same save before raw BGRA screen captures were taken from LOTUS. The
captures are **byte-identical**: FNV-1a `6555f9b7` (top, 384,000 bytes) and
`ec153d4d` (bottom, 307,200 bytes) in both builds.

A two-version history variant (`change_hist[2][8]`) was built and run on the
same save. It produced **exactly the same 19,153 conversions** — in this scene
a cached slot is never more than one version behind, because every slot is
looked up every frame — and was marginally slower (`g2d` p95 16,233 µs vs
16,139 µs; `publish` p95 20,664 µs vs 20,435 µs). Its captures were also
byte-identical (`6555f9b7` / `ec153d4d`). It adds a history shift and an extra
OR per lookup for no benefit, so it was reverted; the one-version result above
is the retained behaviour.

## Artifacts

- Session: `kj2-gold-prof` on card `kohjoh-prof`, 4200 frames per mode.
- Final ELF: `build/gold-prof/pokeheartgold-3ds.elf`, sha256
  `c6ca98df44fa5fade656618035f012e60a511842c29c0bfa802727814b633b41`.
  (The view-mode comparison in §2 predates the atlas change; its ELF sha256
  was `8ff7f92c26c54c49a24310a8060b2ae2bc05af1691616975300032f05402dc3c`.)
- Guest logs: `lotus-data/citnlo/sessions/cards/kohjoh-prof/sdmc/3ds/kohjoh/logs/heartgold.log`
  (the last three `[app] starting the game` blocks are legacy, 1×, 2×).
