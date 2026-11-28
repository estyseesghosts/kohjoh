/*
 * kj_g3_diag_internal.h: private snapshot boundary between the live G3
 * engine, which owns the counters, and the cold reporting module, which only
 * formats captured values. Include only from src/runtime.
 *
 * No diagnostic counter is exposed as a mutable global: the engine copies
 * into this snapshot at the 600-frame boundary, resets its own counters once,
 * and hands the immutable snapshot to the formatter. Nothing here enters
 * kj_bridge.h, whose DS<->3DS layout is fixed.
 */
#ifndef KJ_G3_DIAG_INTERNAL_H
#define KJ_G3_DIAG_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Bounded attribution of sampled FIFO calls; stored by the engine. */
#define DL_PROFILE_SLOTS 512u
#define KJ_G3_DIAG_TOP 20u

typedef struct dl_profile {
    const uint32_t *source;
    uintptr_t caller;
    size_t words;
    uint32_t samples, hits, rejects, rechecks, normals, shade_misses;
    uint32_t first_swap, last_swap;
    uint64_t total, decode, replay, copy, copy_bytes, max_ticks;
} dl_profile;

/* Word coverage of the cache: short lists, a new slot, changed contents,
 * proven uncacheable, replayed, recorded but missed on the entry key. */
enum {
    DLC_SHORT,
    DLC_SMALL,
    DLC_BEGIN,
    DLC_BEGIN_FIRST,
    DLC_SPLIT,
    DLC_NEW,
    DLC_CHANGED,
    DLC_NEVER,
    DLC_HIT,
    DLC_KEY,
    DLC_COUNT
};

/* Units and reset semantics (all fields are cumulative for one 600-frame
 * window and reset exactly once, immediately after capture):
 *
 *   dl_hits/misses/uncacheable  list decisions (counts)
 *   dl_bytes                    arena bytes currently handed out (occupancy,
 *                               not cumulative; not reset)
 *   flushes                     wholesale arena/cache flushes (count)
 *   sample_n                    sampled FIFO calls, random 1/64 (count)
 *   sample_*_ticks              ARM11 system ticks; copy is nested in replay
 *   profile_top/top_count       top sampled calls by total ticks (snapshot)
 *   profile_overflow/omitted    samples and ticks omitted by the bounded table
 *   layout_*                    command-plan checks/steps/rebuilds (counts)
 *   plan_calls/words            live command plans: decode work, not hits
 *   cull_*                      retained blocks/vertices/triangles tested and
 *                               culled (counts)
 *   skipped_producers           producer calls skipped (count)
 *   skipped_producer_fifo       their FIFO words (count)
 *   captured/discarded_scenes   swapped scenes (counts)
 *   discarded_vertices/indices  discarded geometry (counts)
 *   why[6]                      unrecordable reasons (counts)
 *   cov[DLC_COUNT]              word coverage per bypass/hit category (words)
 */
typedef struct kj_g3_diag {
    uint32_t dl_hits, dl_misses, dl_uncacheable, dl_bytes, flushes;
    uint32_t sample_n;
    uint64_t sample_total, sample_decode, sample_replay, sample_copy, sample_layout;
    /* Populated only when KJ_G3_REPLAY_DIAG is compiled in. */
    uint64_t sample_state_ticks, sample_vis_ticks;
    uint64_t sample_palette_ticks, sample_tail_ticks;
    uint32_t sample_stage_counts[4];
    uint32_t sample_replay_calls, sample_replay_execs;
    dl_profile profile_top[KJ_G3_DIAG_TOP];
    uint32_t profile_top_count, profile_overflow;
    uint64_t profile_omitted_ticks;
    uint32_t layout_checks, layout_steps, layout_generic, layout_rebuilds, key_logs;
    uint32_t plan_calls, plan_words;
    uint32_t cull_tests, cull_blocks, cull_verts, cull_tris;
    uint32_t skipped_producers;
    uint64_t skipped_producer_fifo;
    uint32_t captured_scenes, discarded_scenes;
    uint64_t discarded_vertices, discarded_indices;
    uint32_t why[6];
    uint32_t cov[DLC_COUNT];
} kj_g3_diag;

/* Implemented in kj_g3.c, where the incremented counters live. Capture only
 * copies; reset only zeroes. Neither logs. */
void kj_g3_diag_capture(kj_g3_diag *out);
void kj_g3_diag_reset(void);

/* Implemented in kj_g3_diag.c. Formats an already captured snapshot; never
 * reads or resets a live counter. */
void kj_g3_diag_log(const kj_g3_diag *snap);

#endif
