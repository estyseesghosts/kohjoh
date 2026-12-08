# Replay prefix snapshots, lazy cull snapshots, texgen source capture (2026-12-08)

Three replay/capture work-elimination changes, each host-gated and
LOTUS-screened. No hardware run was made; none of this is a hardware
performance claim.

## 1. Texgen source capture (`5e1404c`)

`hot_command`'s inline TEXCOORD fast case (texgen mode 0) returned before
the generic body recorded `s_texgen_pending`. A recorded list that saw a
mode-0 TEXCOORD therefore kept an older trigger's source - replay would
regenerate a wrong texcoord on a texture-matrix hit - or, with no earlier
trigger, marked the whole entry unbakeable (`texgen_bad`), so texm-only
churn rebaked identical geometry. Recorded mode-0 TEXCOORDs now go through
`execute()`; the non-recording fast path is unchanged.

New `tests/native/g3_texgen_test.c`: a mode-1 trigger, then a mode-0
TEXCOORD, then a vertex, resubmitted under two other texture matrices,
must replay to the raw bytes; and a mode-0 TEXCOORD before any trigger
must leave the entry `texgen_baked`. It fails on the old fast path
(asserted by stashing the source) and passes now.

## 2. Mixed-list leading-state prefix snapshots (`38fc366`, `c2d81c1`)

`dl_state_replay` already snapshots the pure prefix of state-only lists.
Mixed lists now do the same for their leading state run: `dl_pure_mask`
walks ops, proves every one is an absolute setter, and stops at the first
vertex-data command, returning its parameter offset as the prefix end
(the first LOTUS run showed a word-boundary rule refused everything:
`nosplit 3487`, `impure 0`, because the first vertex command shares a
packed word with the state commands before it). The retained words are
compared in full before `dl_state_apply` restores the end state with its
invalidations; events at or past the split keep executing on every hit.
`dl_pure_mask` now admits BEGIN/END (`PS_BEGIN`), and the snapshot carries
the live attribute and primitive assembly state they set.

## 3. Lazy cull snapshot (`4dc1c0e`)

D6 captured a `dl_state` at record time for every fixed-clip vertex list
and was reverted as an unproven release regression. The capture is now
taken at the end of a replay that already executed the list wholly
outside the view: zero record-time cost, and nothing for lists that stay
visible. A later wholly-culled replay restores the end state and skips
every event and block (`dl_cull_snap_mask` refuses matrix, light-vector,
SWAP and geometry-test events; open primitives keep their last block).

## LOTUS evidence

Frozen outdoor protocol (warped save at Goldenrod, scripted walk), prof
build, CITnLO, 12,000 frames per run:

| Counter per window | before (`828e327`) | after |
|---|---|---|
| prefix snaps / hits | 0 / 0 | 1-94 / 748-3486 |
| prefix nosplit / impure | 3487 / 0 | 0 / 0 |
| cull-list snaps / hits | - | up to 34 / up to 843 |
| replay ops (steady windows) | 128,960; 86,398 | 126,660; 75,958 |
| same_words_key_miss | 548; 616; 0 | 548; 616; 0 |

The texgen fix did **not** move `same_words_key_miss` in this protocol:
its misses are light-vector key changes on lit lists (the `[dlkey]`
first-diff lines), not texm on unbaked entries. That remaining 12k/window
rebake class needs its own attribution before another fix is attempted.

## Verification

- `python3 tests/native/run_host.py` PASS on every commit (host
  differential bit-identical, cached replay equals uncached oracles in all
  fixture modes).
- Release footprint: `decode_words_impl` 1428 -> 1468 B (the recorded
  TEXCOORD routing); `fifo_words_impl` 9936 -> 8512 B, with
  `dl_state_apply` (1324 B), `dl_state_capture` (644 B) and
  `dl_replay_tail_restore` (236 B) outlined.

## Still needs hardware

The 16 KiB I-cache and D-cache effects of all three are unmeasured here;
the PMU miss counts per picture from the release/prof build on an O3DS are
the acceptance gate, as with every prior replay change.
