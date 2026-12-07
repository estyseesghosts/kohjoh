#ifndef KJ_DIAGNOSTICS_PERF_H
#define KJ_DIAGNOSTICS_PERF_H

#include <stdbool.h>
#include <stdint.h>

/* Per-frame stage timing in ARM11 ticks. PUBLISH is the parent of G2D, G3D,
 * GPU_WAIT and SUBMIT: never add it to them. CAPTURE is a subset of LOGIC
 * (G3 FIFO capture/decode while a scene is being produced, measured in
 * NitroPort_GxFifoWords): never add it to LOGIC either. The PUB_* stages
 * are report-only subsets of PUBLISH (hot-path Defect 8) and the VB_*
 * stages subsets of LOGIC/VBLANK_WAIT (Defect 9): never added into their
 * parents either, and [gamecpu] active sums are unchanged. New stages
 * append before KJ_PERF_STAGE_COUNT only (perf_test indexes by name).
 * G2D is reported exclusive of G3D (the 3D draw is nested in the screen
 * draw). LOGIC excludes V-blank waits. */
enum kj_perf_stage {
    KJ_PERF_LOGIC,
    KJ_PERF_CAPTURE,
    KJ_PERF_VBLANK_WAIT,
    KJ_PERF_G2D,
    KJ_PERF_G3D,
    KJ_PERF_GPU_WAIT,
    KJ_PERF_SUBMIT,
    KJ_PERF_PUBLISH,
    KJ_PERF_PUB_PREPARE,
    KJ_PERF_PUB_DRAW,
    KJ_PERF_PUB_RECORD,
    KJ_PERF_VB_SERVICES,
    KJ_PERF_VB_UPDATE,
    KJ_PERF_STAGE_COUNT
};

/* Per-frame event counts, reported with each logged hitch. */
enum kj_perf_count {
    KJ_COUNT_TILE_CONV,  /* atlas tile conversions */
    KJ_COUNT_SPANS,      /* 2D spans drawn */
    KJ_COUNT_QUADS,      /* 2D quads built */
    KJ_COUNT_TEX_UPLOAD, /* 3D texture conversions */
    KJ_COUNT_TEX_BYTES,  /* 3D texture bytes compared */
    KJ_COUNT_COUNT
};
/* 32-bit hardware counters wrap; a window under 32 s holds at most one
 * wrap of the cycle counter (2^32 cycles = 16.0 s at 268 MHz). Shared by
 * the PMU window report and the host test that pins the arithmetic. */
static inline uint64_t kj_perf_counter_delta(uint32_t now, uint32_t prev) {
    const uint32_t diff = now - prev;
    return now < prev ? (uint64_t)diff + 0x100000000ull : diff;
}

#ifndef HGSS_PROFILE_OFF
extern uint32_t kj_perf_counts[KJ_COUNT_COUNT];
#define kj_perf_count(c, n) (kj_perf_counts[(c)] += (uint32_t)(n))

void kj_perf_vblank_begin(void);
void kj_perf_vblank_end(void);
/* Scene serial is the DS SWAP_BUFFERS identity, not proof of a changed pose. */
void kj_perf_publish_begin(uint32_t scene_serial);
/* game_frame: the published game frame (for locating hitches); call after
 * the frame is submitted. */
void kj_perf_publish_end(uint32_t game_frame);
/* A skipped picture: records its game CPU sample without a submission. */
void kj_perf_present_skipped(uint32_t game_frame);
uint64_t kj_perf_now(void);
void kj_perf_add(enum kj_perf_stage stage, uint64_t ticks);
/* CAPTURE timing gate (hot-path Defect 3): true on a PRNG-strided 1/16
 * of game frames, stable within a frame; the stride advances in
 * record_game_logic, which both the publish and present-skipped paths
 * share, so skipped pictures advance it exactly like published ones. */
bool kj_perf_capture_sampled(void);

#else
#define kj_perf_count(c, n) ((void)0)
#define kj_perf_vblank_begin() ((void)0)
#define kj_perf_vblank_end() ((void)0)
#define kj_perf_publish_begin(scene_serial) ((void)0)
#define kj_perf_publish_end(frame) ((void)0)
#define kj_perf_present_skipped(frame) ((void)0)
#define kj_perf_now() (0ull)
#define kj_perf_add(stage, ticks) ((void)0)
#define kj_perf_capture_sampled() (false)
#endif

#endif
