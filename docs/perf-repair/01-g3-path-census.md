# Task 02 — truthful G3 accounting and exact hot-path classification

## Task / commit / exact source revision

Task 02 on `perf-repair` from `b58cef26145af45a1e73241f915c237ff5b13fdb`
(pinned source `abb32f53212c1d2d8beed0ead577e220ff00904e`). Source inspected from
`src/runtime/kj_g3.c`, `kj_g3_diag.c`, `kj_g3_diag_internal.h`,
`kj_g3_dl_internal.h`, `kj_frame.c`.

## What actual work was avoided (not only a hit counter)

No algorithm changed in this task. The existing `s_dl_hits` counter conflated
four different actions. This task makes the accounting truthful so the next
task can eliminate a specific kind of work. The only new work added is a
compile-time-gated integer census; it is absent from normal builds (no storage,
no branches, no log lines) — see the normal/profile size table below.

## What `s_dl_hits` actually counts

All increment sites, from source (not from sampled timings):

| Site | Function / condition | What happens on this "hit" | Denominator |
| --- | --- | --- | --- |
| `kj_g3.c:3273` | `dl_verify`, only with `KJ_DL_VERIFY`; live decode matched the recording | **Nothing eliminated** — the list was decoded live, then compared | list calls |
| `kj_g3.c:3513` | `vertex_plan`, `hit` = compiled plan + coord key match | Plan reused, but **every event is walked**: `fast_vertex()` regenerates each vertex and `hot_command()` executes each state op. No block copy (`copy_bytes == 0`). | list calls; words at `3515` |
| `kj_g3.c:3642` | `fifo_words_impl`, no vertex data + `dl_state_layout_same` | `dl_state_replay`: on inner snapshot hit, `replay_apply` restores matrices/lights/material/flags and only the tail words execute. No vertices, indices, copies or FIFO writes. Counted even when the inner snapshot missed and the prefix re-executed. | list calls; words at `3643` |
| `kj_g3.c:3740` | `fifo_words_impl`, recorded key match + capacity OK | `dl_replay`: retained blocks are **copied** and rebased, state events execute via `replay_exec`, exit state restored. Whole-list reuse at `2860-2865` executes commands but copies no vertices. | list calls; words at `3743` |

Additional hit-looking counters that are **not** cache hits:

- `[dltop] hits` (`kj_g3.c:2602`) counts 1/64 **sampled** calls whose replay tick
  delta was nonzero. `dl_replay`, `dl_state_replay`, `dl_decode_never` and
  `vertex_plan` all advance that timer, so `hits=16` cannot identify a path.
- `[dlplan] plan_calls` (`kj_g3.c:3399`) increments **only** in
  `dl_decode_never`'s command-plan reuse. It does **not** count `vertex_plan`:
  `vertex_plan` increments `s_dl_hits`/`s_dl_cov` at `3513-3515` and never
  touches `s_dl_plan_calls`. Therefore `dlplan == 0` does **not** prove no
  GPU-lit vertex plan executed — the warning in `cleanup-5.md:79` is correct.
- `copy_bytes == 0` excludes the retained-block path only when no block was
  appended; it is the normal result for state-only and vertex-plan paths and
  also occurs when retained blocks are all culled.

### The 1,046 / 1,065-word entries (`hits=16`, `copy_bytes=0`)

**Classification: undetermined among state-only, vertex-plan, command-plan-only
and fully culled block replay.** The deciding condition is runtime-only:
`e->gpu_lit` (`kj_g3.c:3630-3635`, set at `3870-3876`/`3953-3958`, cleared at
`3670-3672`) and `e->never` (`3646`, `3693`). Neither the words nor those flags
for those source pointers appear in the available log or source, and the new-log
addresses were not resolved against a matching ELF in this checkout. In a
`KJ_G3_CPU_LIGHTING` build both `vertex_plan` call sites compile out, so the
answer also depends on the build's lighting define. **Do not assume these lists
run `vertex_plan` or that they are static**; the census below classifies them
by actual path in a matching build.

## The `g3work` census (compile-time gated, profile builds only)

Fields are added to `kj_g3_diag` only when `HGSS_PROFILE_OFF` is not defined;
`kj_g3.c` keeps one `static kj_g3_work s_work` in the same guard. All increments
are integer additions at decision points — no syscall, tick read, hash, or
per-vertex call. `kj_g3_diag_note_window(game_frames, pictures)` is called once
before capture from the existing `kj_frame.c:227-232` ordering; capture copies,
reset zeroes once, then the cold formatter logs.

| Counter | Meaning (units) | Where incremented |
| --- | --- | --- |
| `calls`, `words` | FIFO calls and words in the window | top of `fifo_words_impl` |
| `live_decodes` | calls that ran the live decoder (bypass, no slot, capture disabled, record miss) | terminal paths in `fifo_words_impl` |
| `never_decodes` | uncacheable lists that ran `dl_decode_never` (may reuse a command plan) | both `s_dl_uncacheable` sites |
| `state_hits` | state-only lists taking the snapshot/tail path | `fifo_words_impl` after `dl_state_replay` |
| `block_hits` | recorded geometry lists taking retained-block replay | key-match branch |
| `plan_calls`, `plan_hits` | GPU-lit vertex-plan calls, and calls with a matching coord key | `vertex_plan` |
| `verify_hits` | `KJ_DL_VERIFY` matches after a live decode (subset of live work) | `dl_verify` |
| `emitted_verts`, `emitted_indices` | vertices regenerated by a plan or copied by retained blocks; indices appended | `vertex_plan` event loop, `dl_replay_impl` after `dl_append_block` |
| `hot_ops`, `replay_ops` | `hot_command` / `replay_exec` operations executed | `hot_command`, `replay_exec` macro |
| `block_appends`, `block_cull_skips` | successful retained block copies; blocks skipped by conservative culling | `dl_replay_impl` |
| `whole_list_reuse` | state-only whole-list replay with no vertex-data exit | early return in `dl_replay_impl` |
| `same_words_key_miss` | large lists (>=512 words) whose command bytes are byte-identical to the recorded copy but whose dependency key missed: geometry rebuilt for state churn, not new content | `fifo_words_impl`, reusing the existing `memcmp` |
| `game_frames`, `pictures` | denominators supplied once per window: H-blank walks and the 600-submission window | `kj_frame.c` before capture |

**Additive invariant (one terminal path per FIFO call):**

```text
calls = live_decodes + never_decodes + state_hits + block_hits + plan_calls
verify_hits <= live_decodes          (only in KJ_DL_VERIFY builds)
words >= calls                       (word counts, not the same denominator as hits)
```

`plan_hits <= plan_calls`. A counted "hit" is therefore never used as a proof of
saved work; the emitted-vertex, op, append and cull counts are the work itself.
The log prints calls/words twice, once divided by game frames and once by
submitted pictures, so the two denominators are never conflated.

**Runtime validation caught a counting bug the seeded harness could not.** A
LOTUS profile window initially reported `calls 90508` but path counters summing
to 90537: the lit key-churn exit incremented `live_decodes` and then called
`vertex_plan`, counting one FIFO call in two terminal paths. The increment was
moved to the direct-decode site after that exit, so each call has exactly one
terminal path again. The seeded native test asserted the invariant on injected
values; only the real workload exercised the churn exit. This is why the
runtime census and the native test are both required.

## Correctness tests and deterministic capture hashes

`python tests/native/test_g3_diag.py` passes in both modes. The profile harness
asserts the additive invariant, emitted/op counts, both denominators, and that
two consecutive windows are independent; the normal harness asserts `[g3work]`
is absent. The existing differential fixtures that exercise each path are:
`g3_state_test.c` (state snapshot), `g3_diff.c` / `g3_cull_test.c` /
`g3_capture_test.c` (retained blocks), `dl_plan_test.c` / `g3_lighting_test.c`
(vertex and command plans), `dl_key_test.c` (dependency key). They assert
byte/state equality across cached, uncached, CPU-lighting and verify modes;
none previously asserted *which* site incremented `s_dl_hits`.

## Normal ELF hot-function sizes and memory high-water

The census is compiled out of `HGSS_PROFILE_OFF`; the test above proves no
`[g3work]` line exists in that mode. Measured on the clean normal HeartGold ELF
(`build/kj-gold-normal/pokeheartgold-3ds.elf`, SHA-256 in `candidate-manifest.sha256`,
sizes detailed in `06-hot-code-map.md`): `fifo_words_impl` 0x224c,
`execute` 0x162c before the Task 06 cold split (0x105c after),
`vertex_plan` 0x58c, `fast_vertex` 0x55c. The profile-only `kj_g3_work`
snapshot adds no normal-build storage; the only runtime use is a few dozen
bytes of stack at the once-per-600-picture reporting point, so the Old 3DS
linear/ordinary heap high-water is unchanged from the baseline.

## LOTUS host-side workload comparison (not O3DS time)

The census adds no observable state and no output change. A matching-build
LOTUS profile run will read `[g3work]` from window 3 to classify the hot lists
before Task 04 chooses a path; no timing claim is made from it.

## Real-device checkpoint result

Not run — LOTUS only. No checkpoint is due after a diagnostic-only change.

## New or remaining regression risks

Adding a field to an internal snapshot struct is safe only because
`kj_g3_diag_internal.h` is private to `src/runtime` and is not part of
`kj_bridge.h`; the shared bridge layout is unchanged. A stale incremental
object built against the old struct would be caught by clean-build checks.

## Decision

**KEEP** — the census is truthful, additive, compile-time gated and tested. It
does not claim a speed result. The ambiguous 1,046/1,065-word entries remain
classified as undetermined rather than guessed.

## Next bounded task

Task 03 — resolve real producers and classify immutable/dynamic assets (the
independent inventory is in `02-hot-model-inventory.md`; its gate defers Phase B).

## Template record

- **Task / commit / exact source revision:** Task 02; census code in 2d1652b, path-exclusivity fix in 59dcd5f.
- **What actual work was avoided (not only a 'hit' counter):** None (diagnostic); s_dl_hits paths are classified by actual work, not by hit count.
- **What state and resources remain live / why equivalent:** All DS state and rendering semantics unchanged; counters are profile-only and compiled out of normal builds.
- **Correctness tests and deterministic capture hashes:** test_g3_diag.py PASS in both modes; check_hotpaths.py --reference abb32f5 PASS; LOTUS window found and fixed a 29-call double count.
- **Normal ELF hot-function sizes and memory high-water:** Unchanged by the census: execute 0x162c, fifo_words_impl 0x224c; profile-only snapshot on the reporting stack.
- **LOTUS host-side workload comparison (not O3DS time):** Field window 90,508 calls / 3,754,882 words per 600 pictures; counts, not time.
- **Real-device checkpoint result, if this is a checkpoint:** Not run; LOTUS only.
- **New or remaining regression risks:** Counter overlap between terminal paths; fixed and validated at runtime.
- **Decision: KEEP / REVERT / DEFER - and why:** KEEP - truthful additive work counts with normal builds unaffected.
- **Next bounded task:** Task 03 hot-model inventory.
