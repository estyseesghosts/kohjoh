# Wide-art key measurement (cleanup-3 Task 10)

Task 10 is measurement only. The `text_art_key()` algorithm, its inputs and
the retained-layer validity rule are unchanged.

## What is instrumented

`g2d.c` now counts, in profile builds only (`HGSS_PROFILE=on`):

- the number of `text_art_key()` calls per engine and BG, incremented only in
  `layer_bands()` (the retained-rebuild path);
- the logical bytes of map entries, character data and palette entries hashed
  during those calls;
- the ARM11 ticks spent inside `text_art_key()` itself.

`kj_g2d_take_stats()` transfers and resets those counters once per reporting
window, and `renderer.c` prints them in a `[wide]` line alongside `[gpu]`.
The timing is attributed to the key calculation, not to game logic or the
G2D frame total, and it is compiled out of the normal build.

`layer_bands()` is called only when a retained text BG misses its cache, so a
retained reuse does not re-run the key. That is a source-level property of the
call graph, not a benchmark result.

## Evidence status

No Old 3DS run was performed in this task, so there is no measured hardware
cost and no claim about its significance relative to G2D frame time. Emulator
and host results are not timing evidence. The counters are ready for the same
profile-build Goldenrod workload used in `docs/code-cleanup-acceptance.md`;
until that run exists, the result is **pending: no O3DS run**.
