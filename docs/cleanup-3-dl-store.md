# Display-list storage boundary (cleanup-3 Task 11)

## What moved

`kj_g3_dl_store.c` is now the single owner of the 1024-entry `s_dl` array,
its eight-probe replacement policy, the flush count, and the relationship to
the bump arena. `kj_g3_dl_internal.h` is a subsystem-private header holding
only the retained-data types (`dl_key`, `dl_exit`, `dl_block`, `dl_state`,
`dl_entry`) and the storage contracts. It exposes no live geometry state:
matrices, lighting, primitive assembly, `s_rec` and FIFO state remain in
`kj_g3.c`.

The store's operations are `lookup`, `alloc`, `reserve`, `used`, `reset`,
`shutdown` and `take_flushes`. `dl_slot`, `dl_alloc` and `dl_reserve` remain as
thin static wrappers in `kj_g3.c` so the FIFO and recording code keeps its
existing call shape and the differential fixtures continue to see the same
static helpers.

Unchanged by design: pointer identity plus word count for lookup, first-empty
before victim scan, `<` (not `<=`) LRU tie-break, `DL_SLOTS` 1024,
`DL_MIN_WORDS` 16, the 6 MiB arena, storage reuse through `cap_*` fields, and
wholesale arena rewind on exhaustion. Replay, vertex planning and the live
FIFO decoder were not moved.

## Ownership and correctness notes

- `kj_g3_shutdown()` calls `kj_g3_dl_store_shutdown()` for the arena and
  entries, then clears only the borrowed renderer buffers in `kj_g3.c`.
- `dl_flush_all()` is a one-line call to `kj_g3_dl_store_reset()`. A flush
  zeroes every entry before rewinding the arena, so no entry can retain a
  pointer into reclaimed storage.
- The flush counter is captured and reset exactly once at the reporting
  boundary via `kj_g3_dl_store_take_flushes()`; `[dlwhy]` reports the same
  value as before.

## Generated-code comparison

Host `gcc -O2`, `-S`, both compiled against the same real `dl_entry` layout:

- Before (inline `dl_slot` body in the caller): 64 instructions.
- After (`kj_g3_dl_store_lookup` out of line): 83 instructions, plus one
  direct call at the single `fifo_words_impl` lookup site (`kj_g3.c`).

The algorithm and probe count are unchanged; the measurable difference is one
cross-translation-unit call per eligible list, not a change in the cache
policy. This is a host compiler comparison, not hardware timing.

**O3DS timing: pending — no Old 3DS was attached for this task.** The
cross-TU lookup cost relative to the frame budget is therefore not claimed
as neutral or significant on hardware.

## Tests

`tests/native/kj_g3_dl_store_test.c` links the real store against a small
stub arena and covers empty slots, identity+count hits, the same pointer with
a different count, eight-probe collisions, LRU and first-probe tie-break,
storage reuse across re-recordings, full-arena flush and re-recording,
bounded reserve failures, flush accounting and shutdown. Existing
cached/uncached/verify differential fixtures still run unchanged and pass.
