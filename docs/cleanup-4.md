## **What is keeping Kohjoh below 30 FPS?**

I cross-checked the latest `ce513d3-prof` sections of both uploaded logs against `cleanup-2`, particularly `kj_g3.c`, `g3d.c`, `renderer.c`, `kj_frame.c`, and the texture and G2D caches.

**The strongest finding is that Kohjoh is still spending too much CPU time translating and replaying DS geometry commands, even when nearly every display list is cached.** GPU submission adds another meaningful cost. The frame-skipping mechanism then prevents that overload from slowing the game's simulation, at the expense of visible frames.

### **The measured picture**

| Steady-state measurement                       | HeartGold    | SoulSilver   |
| ---------------------------------------------- | ------------ | ------------ |
| Picture submission rate                        | \~20.8 FPS   | \~22.3 FPS   |
| Active CPU p50, including publication          | \~45.7 ms    | \~43.4 ms    |
| G3 FIFO CPU time, sampled estimate per picture | \~30–35 ms   | \~28–32 ms   |
| CPU-side G3D drawing p50                       | \~5.9 ms     | \~5.4 ms     |
| Actual GPU drawing                             | \~3.7–4.0 ms | \~3.8–3.9 ms |
| GPU wait                                       | \~0.008 ms   | \~0.007 ms   |

The FIFO estimates are extrapolated from Kohjoh's random 1-in-64 call sampler, rather than direct full-frame measurements. They include sampling overhead and can include preemption. They are useful for locating the problem, not precise CPU budgets that can simply be added to the other medians.

## **Reason 1 — Cached geometry is still expensive to replay**

Highest priority

[Source: `src/runtime/kj_g3.c`](https://github.com/estyseesghosts/kohjoh/blob/cleanup-2/src/runtime/kj_g3.c?utm_source=chatgpt.com)

Your display-list cache has extremely high hit rates, but the current implementation does not simply reuse a complete, finished scene.

A cache hit in `fifo_words_impl()` can call `dl_replay()`, which still performs substantial work:

- Replays state commands in their original order.
- Updates matrices, lighting state and geometry batches.
- Checks retained blocks against the current view.
- Copies retained vertex/index data into the current frame's buffers.
- Rebuilds the matrix-palette associations needed to render the geometry.

The sampler estimates that **replay alone consumes roughly 11–15 ms per submitted picture**, before counting lookup, validation and other bookkeeping.

`dl_append_block()` at lines 2613–2669 is particularly interesting. It loops through vertices to copy their data, replace matrix indices and maintain per-vertex matrix associations. It also copies and rebases indices.

The profiler attributes roughly 2–3 ms per picture to block copying specifically. That is meaningful, but it also tells us something important: eliminating copies alone won't recover the whole 11–15 ms replay cost.

The larger question is whether some of the repeated state execution and per-block bookkeeping could be made cheaper without losing DS correctness.

**Investigation:** break replay cost down further between state commands, visibility checks, matrix-palette handling and retained-block assembly. The existing replay timer is too broad to identify which is most expensive.

## **Reason 2 — Millions of short and split FIFO words bypass the cache**

[Source: `fifo_words_impl()`, lines 3487–3526](https://github.com/estyseesghosts/kohjoh/blob/cleanup-2/src/runtime/kj_g3.c?utm_source=chatgpt.com#L3487-L3526)

A representative 600-picture window contains:

| Cache bypass                    | HeartGold | SoulSilver |
| ------------------------------- | --------- | ---------- |
| Short-list words                | 2,233,200 | 2,261,400  |
| Of which: too small             | 1,190,400 | 1,197,600  |
| Of which: split-command traffic | 1,042,800 | 1,063,800  |

These are word counts, not numbers of FIFO calls.

The corresponding code sends calls below `DL_MIN_WORDS`, or calls arriving while a command/primitive is unfinished, directly through `decode_words()`.

The sampled decoder costs another **roughly 7–10 ms per picture**. Short calls are a real component of that cost.

This is a plausible optimization opportunity because the same short command patterns occur repeatedly. But they cannot be blindly cached: some operate on live DS state, including geometry state that must be observable by the game.

**Investigation:** classify the frequent short commands by caller, opcode and whether they mutate persistent state. See whether repeated command dispatch can be simplified, or whether safe batching is possible upstream. Do not merge commands across barriers, tests or unfinished primitives.

### **The individual FIFO call sites worth investigating**

The `dltop` reports identify a few repeat offenders in both editions. Using window 7 as an example:

| FIFO source / caller                                   | HeartGold estimated cost | SoulSilver estimated cost |
| ------------------------------------------------------ | ------------------------ | ------------------------- |
| 63-word list `0x6b52f0`, caller `0x56fea8`             | 3.65 ms/picture          | 2.64 ms/picture           |
| 3-word calls, caller `0x40e138` (HG) / `0x40e130` (SS) | 2.18 ms                  | 1.82 ms                   |
| 6-word calls, caller `0x572afc`                        | 1.85 ms                  | 1.57 ms                   |
| 5,204-word list `0x18b5cf8`, caller `0x58e6f8`         | 1.45 ms                  | 1.44 ms                   |

These are sampled estimates, and the call-site addresses have not yet been resolved to named game functions.

The 63-word list is particularly interesting. It gets cache hits every time in these samples but remains the single largest individual contributor.

Kohjoh has a state-only replay optimization in `dl_state_replay()` (lines 3096–3141), which snapshots an unchanged prefix and reapplies its resulting state. However, `dl_state_apply()` still restores matrix/light/material state, performs invalidations, and executes the remaining commands.

I would start by resolving the 63-word caller, checking whether the prefix optimization is actually hitting, and measuring the cost inside `dl_state_apply()`.

## **Reason 3 — Preparing 3DS draw calls is another significant CPU cost**

[Source: `src/graphics/g3d/g3d.c`](https://github.com/estyseesghosts/kohjoh/blob/ce513d3/src/graphics/g3d/g3d.c?utm_source=chatgpt.com)

In the stable field, Kohjoh submits approximately:

- 107–108 3D batches per picture.
- 107–108 GPU draw calls per picture.
- 3,880 triangles per picture.
- Zero successfully joined batch groups.

This is relatively little geometry for the PICA200. The problem is preparing it.

`draw_batch_direct()` handles each batch individually: configuring rendering state, preparing matrices, binding geometry and issuing `C3D_DrawElements()`.

The current state filter is already eliminating hundreds of redundant state operations per picture. But it isn't reducing the number of draws because adjacent batches do not form eligible join groups.

The CPU-side `g3d` stage costs about **5–6 ms for the median submission**, sometimes over 8 ms. The GPU completes its work in under 4 ms.

I would investigate the cost of matrix-palette uploads, per-batch state setup and `C3D_DrawElements()` separately.

The absence of batch joins is not automatically a defect. `join_key_equal()` deliberately requires compatible state, and translucent geometry must preserve ordering. We need to determine *why* groups are ineligible before trying to merge them.

## **Reason 4 — Audio is consuming roughly 12% of the application CPU**

This is an important cost that the earlier analysis understated.

[Source: `src/audio/audio.c`](https://github.com/estyseesghosts/kohjoh/blob/ce513d3/src/audio/audio.c?utm_source=chatgpt.com#L1-L10)

Kohjoh's audio thread runs on **the same ARM11 application core as the game**, with higher priority.

The logs show approximately 1.8–2.1 ms spent rendering each 512-sample audio buffer. At 32,768 Hz, a new buffer is required every 15.625 ms.

That amounts to roughly 11.5–13.4% of the core's available time, which is consistent with the cumulative PMU readings.

The mixer isn't malfunctioning, but it is taking time away from geometry processing and game logic.

This matters because the game doesn't really have an uncontested 33.3 ms CPU budget. The audio thread can preempt the game during that period.

The existing `sndstage` counters would help identify whether ADPCM decoding, per-channel mixing or sample scaling accounts for the majority of this remaining cost. I would not change the audio thread's priority or timing to improve graphics. That would risk underruns and audio drift.

## **Reason 5 — The new 1× field view may be increasing the workload**

Plausible, not yet measured against legacy mode

[Source: `src/graphics/world_view.c`](https://github.com/estyseesghosts/kohjoh/blob/ce513d3/src/graphics/world_view.c?utm_source=chatgpt.com)

Both profiled runs use 1× mode.

Compared with the existing 1.25× presentation, it displays 25% more world horizontally and vertically. That potentially exposes more geometry and forces the renderer to process more visible objects.

The current G3 culling implementation deliberately expands its clip planes for 1×, and the logs show the engine rendering about 107 batches per picture even though most game `BOX_TEST` checks are culled.

This is worth testing, but the logs do not establish that 1× is slower than legacy mode. It may increase visible geometry without proportionally increasing the actual translation cost.

I would run the same saved field position in `legacy`, `1x` and `2x` modes and compare FIFO samples, retained-block culling, batches, triangles and CPU stage times. These should be matching normal/profile build pairs, not comparisons between different builds or consoles.

## **Why frame skipping isn't the root cause**

[Source: `renderer.c`](https://github.com/estyseesghosts/kohjoh/blob/ce513d3/src/graphics/renderer.c?utm_source=chatgpt.com#L92-L100)

The engine explicitly checks `kj_pacing_behind()`, skips building a picture when it falls behind by two V-blanks, and refuses to skip twice consecutively.

In the field, the logs show around 270 skipped pictures per 600 HeartGold submissions and 212 per 600 SoulSilver submissions.

That mechanism is doing what it was designed to do. Removing it would not recover the missing CPU time; it would likely make the existing overload more visible as game-speed problems or worse presentation pacing.

## **My priorities for the next investigation**

| Priority | Investigation                                                                                   | Why                                                            |
| -------- | ----------------------------------------------------------------------------------------------- | -------------------------------------------------------------- |
| 1        | Resolve the repeated FIFO call-site addresses, especially `0x56fea8`, `0x40e138` and `0x572afc` | Identify exactly which game commands are consuming the time    |
| 2        | Profile state replay, block copying, and matrix-palette handling separately                     | Find how to reduce the 11–15 ms replay cost                    |
| 3        | Profile CPU time per 3D draw batch and why joining fails                                        | Determine whether the \~5–6 ms publication cost can be reduced |
| 4        | Examine audio's remaining channel mixing and ADPCM costs                                        | Recover application-core time without compromising audio       |
| 5        | Compare legacy/1×/2× on identical hardware and scene                                            | Establish the actual performance penalty of wider visibility   |

For the first task, the actual build ELFs and symbol maps would be valuable. The profiler already records call-site addresses; we need to resolve them against the corresponding HeartGold and SoulSilver executables rather than guessing their identities. The addresses for these particular builds may also require the linked game/overlay map, not just the runtime's symbols.

**My current conclusion:** the engine is repeatedly reconstructing too much DS geometry state on the CPU. It has good cache hit rates, but a cache hit still entails meaningful work. GPU drawing preparation and a higher-priority audio mixer consume much of the remaining budget.

I'd tackle FIFO replay and short-command dispatch first. That's where the logs show the largest costs and the most concrete opportunities for further investigation. I would not start another broad architectural cleanup or attempt speculative GPU optimizations.
