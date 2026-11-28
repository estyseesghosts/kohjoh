# G3 diagnostics boundary (cleanup-3 Task 12)

## Contract

The 600-frame report is now three explicit operations:

1. `kj_g3_diag_capture()` copies every counter into a private
   `kj_g3_diag` snapshot (including the ranked top-20 sampled calls). Capture
   does not log and does not reset.
2. `kj_g3_diag_reset()` zeroes the cumulative counters exactly once.
   Occupancy (`dl_bytes`) is current state, not a cumulative counter, so it is
   read but not reset; the flush count has separate read/reset operations in
   the display-list store.
3. `kj_g3_diag_log()` formats only the captured snapshot. It owns no counter
   and never reads live state.

`kj_g3_diag_internal.h` is subsystem-private: the snapshot type, units and
reset semantics live there, and nothing was added to `kj_bridge.h`. Counters
that hot loops increment stay in `kj_g3.c`; only the cold formatting moved to
`kj_g3_diag.c`. `kj_g3_dl_take_stats_and_log()` is gone.

`[dlwhy]` and `[dlcov]` are now guarded by the profile configuration. They
were previously emitted in normal builds even though their counters are
compiled out there, producing zero-valued report lines.

## Preserved behaviour

All report lines, their order, sampled attribution (`[dltop]` nested copy
inside replay, `[g3sample]` remainder), overflow counts, top-20 ranking with
lowest-index tie-break, cull and capture lines, and the 600-frame window are
unchanged. The differential fixtures still compile against the pre-split
reference through a small compatibility macro for the old profile-table reset
helper; cached/uncached/verify hashes are identical.

## Tests

`tests/native/test_g3_diag.py` compiles the real capture/reset functions from
`kj_g3.c` with stub counters and the real `kj_g3_diag.c` with a stub logger.
It checks field-by-field capture, that reset leaves the snapshot and occupancy
intact, that two consecutive windows are independent, that ranking copies
rather than mutates the profile table, and that profile builds emit
`[g3sample]`/`[dlwhy]`/`[dlcov]` while normal builds emit none of them.
