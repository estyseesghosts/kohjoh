# Instrumentation rework (2026-12-07)

Corrects the PMU accounting and adds the missing validation around it. No
performance claim is made; this is the instrument, not a fix.

## Why

The old `[perf] pmu main` line read the 32-bit counters once per 600-publish
window (~29 s, ~7.8 G cycles) and guessed a wrap. A truncated pair cannot tell
3.5 G from 7.8 G, so the cycle totals were wrong in a phase-dependent way and
every stall share derived from them was an estimate. The counters are also
shared with the audio thread, and nothing validated that they measured what
the session assumed.

## What changed

- `perf.c`: counters are read at every frame boundary (vblank begin/end,
  publish begin/end), at most one frame apart. The low 32 bits of the
  difference are exact for any interval under one wrap, and are summed into
  64 bits. Three buckets are kept: logic work, V-blank wait, publish.
  A span that disagrees with its full 64-bit difference sets `invalid`.
- The back-to-back cost of a read triple is measured once per window and
  subtracted (a lower bound; boundary reads run cold).
- `[sndpmu]`'s cumulative totals are sampled at the same boundaries and
  subtracted from the window report (`audio.c kj_audio_pmu_totals`, torn-read
  guarded).
- Boot self-test (`[pmuprobe]`): 4 KiB and 32 KiB straight-line ARM loops of
  known size. Expected shape: 4 KiB ~0 misses/call, 32 KiB ~1024
  misses/call and a much higher cycles/insn. If the shape is absent, the
  run's PMU numbers are not usable.
- `--define KJ_PMU_STALL`: reg 1 counts fetch stalls instead of D-cache read
  misses; audio does not program the counters in this variant.
- `--define KJ_MEASURE`: prof stages + PMU + census without the sampled
  capture timing (the prof build's most expensive probe).
- `script.c`: `note: <vblank> <label>` logs the wall tick at that V-blank,
  and the script file's FNV-1a hash is logged at load. A stale or diverged
  script is now visible in the log.
- `perf.h`: `kj_perf_counter_delta` (the wrap guess) is removed.

## New log lines

```
[perf] pmu buckets: reg0 icache_miss, reg1 <event>, cycle counter
[perf] pmu buckets raw cyc/ic/<event>: logic C/I/R wait C/I/R publish C/I/R
[perf] pmu window N raw cyc C ic I <event> R | audio cyc C ic I dc D |
       net cyc C ic I <event> R | probe C/I/R x READS | invalid F
[pmuprobe] 4k loop: C cycles/call, M icache misses/call, X mcyc/insn ...
[pmuprobe] 32k loop: ...
[script] ... 7 notes ... hash 9a3f0a5f31b363e7
[script] note vblank 460 menu-inputs-done tick ...
```

`raw` is everything the counters saw in the window (including audio and the
probe reads); `net` is raw minus the measured probe cost and the audio
delta. Buckets are raw and tile the window.

## Validation

- Host gate PASS (normal and profile differential modes); `perf_test` pins
  the exact span across a wrap and the probe-subtraction clamp.
- `nm -S`: `kj_pmu_loop_4k` = 0x1004 (4100 B), `kj_pmu_loop_32k` = 0x8004
  (32772 B) - exactly 1024/8192 `add`s plus `bx lr`.
- LOTUS (CITnLO, prof build): boots, parses the 7 notes and the hash, runs
  the self-test and two full 600-publish windows, logs the bucket lines with
  zeroed counters (the emulator stubs the PMU), no crash. Release build also
  boots and parses the script.
- Release footprint: `.text` +600 B, all in `kj_script_load` /
  `kj_script_input`; no PMU or audio-PMU symbols in the release ELF.

## Still needs hardware

Whether `GET_VALUE` returns true 64-bit virtual counters, the actual miss
shape of the self-test loops, and the per-stage miss split. One prof run
answers all three; the self-test says in the log whether the run's numbers
are trustworthy.
