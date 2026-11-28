# Renderer diagnostics (cleanup-3 Task 15)

## Structure

`kj_ctr_publish_frame()` still coordinates the frame; its phase order and
presentation skipping were not changed. The 600-picture report is now three
named operations:

- `renderer_diag_collect()` fills one plain `renderer_diag` snapshot from the
  module `take_*` helpers and the renderer-local counters. It also reads
  `C3D_GetDrawingTime()` at the same point as before — during collection, for
  the queue completed by `FrameBegin` — so completed-queue measurements remain
  attributed to the previous submitted frame. The GSP perf-log baseline,
  validity check and first-window discard logic are unchanged.
- `renderer_diag_reset_window()` clears renderer-local counters exactly once,
  after collection. The module `take_*` helpers keep their existing
  capture-and-reset contracts.
- `renderer_diag_log()` lives in `renderer_diag.c` and formats only the
  snapshot. It owns no counter and never touches a GPU queue.

No long positional counter lists remain: the snapshot is passed by pointer.

## Bounded `[probe]` formatting

`renderer_format_probe()` now clears the destination before formatting, stops
before computing a pointer past the end, handles negative `snprintf` returns,
uses a non-zero game-frame denominator even for a malformed snapshot, and
writes an explicit `...` marker when the line truncates. The buffer is 192
bytes (up from 160) so ordinary 11-slot lines still fit.

## Preserved report semantics

`[scene]`, `[gpu]`, `[ds]`, `[probe]`, `[pace]`, `[wide]` and `[gputime]` keep
their labels, field meanings, order and 600-picture boundaries. In normal
builds (`HGSS_PROFILE_OFF`) the counters and the collect/reset helpers remain
compiled out exactly as before; `kj_ctr_publish_frame` is still 0x1a8 bytes in
the frozen normal build.

## Tests

`tests/native/test_renderer_diag.py` compiles the real formatter against a stub
`kj_log` and checks zero, ordinary and maximum-width values, truncation
marking, NUL termination, no writes beyond the bound, and the presence of every
required label in each variant. All host and four-variant build gates pass.
Hardware instrumentation was not run; no O3DS timing is claimed.
