# Task 05 — repeated NNS state work: bounded decision

## Task / commit / exact source revision

Task 05 on `perf-repair`, source `b58cef26145af45a1e73241f915c237ff5b13fdb`.
Path: the 63-word `NNS_G3dGlbFlushP` list through `fifo_words_impl` to
`dl_state_replay` (`kj_g3.c:3167-3215`), with the pure-prefix snapshot at
`kj_g3.c:2923-3033` and `dl_state_apply` at `:3036-3113`.

## What actual work was avoided

None added. The old repair is already present and is preserved untouched: the
flush is one FIFO call (`NitroSystem/0306-...patch:49-65`), the pure prefix is
detected by `dl_pure_mask`, and a matching list restores matrices, four light
vectors/colours, material/polygon attributes, viewport, texture parameters and
the transformed products through `replay_apply`, executing only the last
command word's tail. The census (Task 02) now separates `state_hits` from
`block_hits` and `plan_calls`, so the share can be read without a guessed
`dltop` extrapolation.

On a hit the remaining work is the prefix content check (`memcmp` of
`st->split * 4` bytes), `replay_apply` of the snapshot, the tail `replay_exec`
and the invalidation/state propagation. A no-op bypass would have to prove
that *every* output read by the next model or a game-visible test is unchanged:
clip/vector matrix generations, normals generation, material generation, light
colours/directions, texture matrix/plalette, viewport, colour, `s_stats.commands`
and the exit state. Source equality is not current-state equality, and the last
command word varies per model (`cleanup-5.md:137,145`).

## What state and resources remain live / why equivalent

All live state writes, DS register effects and test reads remain exactly as
before. No snapshot is restored from a stale entry.

## Correctness tests and deterministic capture hashes

`g3_state_test.c` and `check_hotpaths.py` cover a changing camera between two
identical command lists, active/pending lights, polygon attributes, incoming
colour and a test result read after the list, under cached, uncached,
CPU-lighting and verification modes. The new census test asserts that state
hits are counted as a separate terminal path. No new fixture was needed
because no behaviour changed.

## Normal ELF hot-function sizes and memory high-water

Unchanged. No new dirty fields or cache structures were added.

## LOTUS host-side workload comparison (not O3DS time)

No A/B candidate. Task 04 produced no proven end-to-end gain, and the prior
A/B showed removing **all** replay state execution changed whole-window p50 by
at most 3 µs while the sampled replay figure dropped 17% (`cleanup-4-lotus-investigation.md:170-187`). That is direct evidence that another state-saving pass here is not the lever, even before the missing hardware timing.

## Real-device checkpoint result

Not run — LOTUS only.

## New or remaining regression risks

A dedup keyed on source pointer or a partial flag subset would restore stale
lighting/matrix state and break later models or game-visible reads. No such
bypass was introduced.

## Decision

**SUPERSEDED / NO SAFE GAIN — and why:** the pure-prefix optimization is
already in place, the remaining work is required to restore externally visible
state, and the previous whole-state A/B showed no measurable whole-frame win.
Phase B is deferred (Task 03), so this path will not be eliminated by static
scene retention in this pass. Keep the working optimization; add nothing.

## Next bounded task

Task 06 — audit the actual hot instruction footprint, with no change unless a
concrete reduction is evidenced.
