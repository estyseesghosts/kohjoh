#ifndef HGSS_PROFILE_OFF
/*
 * perf.c: bounded in-memory frame profiler.
 *
 * Every publish records its stage ticks into a 600-publish window; at the
 * end of each window one aggregate (p50/p95/p99/max per stage, publish
 * interval in V-blanks, deadline misses) goes to the log ring, which is
 * written to SD off the hot path. A deadline miss is a publish more than two
 * refreshes after the previous one (the 30 FPS contract).
 *
 * Two intervals are kept. "emulated" counts DS V-blanks between publishes
 * and is 2 by construction under the pacing lock. "real" counts physical
 * V-blanks (C3D_FrameCounter) between submissions: a cadence proxy, not
 * confirmed LCD changes. A submission interval other than 2 is logged;
 * empty queues and asynchronous swaps can differ from LCD cadence. The
 * first hitches of each window are logged with their game frame so a
 * stutter can be located in a scripted run.
 */

#include "diagnostics/perf.h"

#include "diagnostics/log.h"

#include <3ds.h>
#include <citro3d.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WINDOW 600u
#define TICKS_PER_US (SYSCLOCK_ARM11 / 1000000u)

static uint32_t s_samples[KJ_PERF_STAGE_COUNT][WINDOW];
static uint32_t s_frame_stage[KJ_PERF_STAGE_COUNT];
static uint32_t s_interval[WINDOW];
static unsigned s_n;
static uint32_t s_game_logic[WINDOW];
static uint32_t s_game_active[WINDOW];
static unsigned s_game_n;
static uint64_t s_vblank_start, s_publish_start, s_logic_start;
static uint32_t s_vblanks_since_publish, s_misses, s_windows;
static bool s_any_publish;
static uint32_t s_real_interval[WINDOW];
static uint32_t s_last_real;
static uint64_t s_last_submit;
static uint32_t s_frame_time[WINDOW];
#define MAX_HITCH_LOG 12u
static uint32_t s_hitch_frame[MAX_HITCH_LOG], s_hitch_len[MAX_HITCH_LOG];
static uint32_t s_scene_serial, s_hitch_scene[MAX_HITCH_LOG];
static uint32_t s_hitch_logic[MAX_HITCH_LOG], s_hitch_g2d[MAX_HITCH_LOG],
    s_hitch_g3d[MAX_HITCH_LOG];
static uint32_t s_hitches, s_skipped;
uint32_t kj_perf_counts[KJ_COUNT_COUNT];
static uint32_t s_hitch_counts[MAX_HITCH_LOG][KJ_COUNT_COUNT];

uint64_t kj_perf_now(void) {
    return svcGetSystemTick();
}

/* CAPTURE is sampled on 1/16 of game frames (hot-path Defect 3): at ~552
 * FIFO calls per hardware frame, two tick reads per outermost call cost
 * more than the stage is worth on every frame. The stride advances once
 * per game frame in record_game_logic (called by both publish_end and
 * present_skipped), and the latch records whether this frame sampled, for
 * publish_end to tag the window slot. The stride is a PRNG tested on its
 * top nibble (xorshift low bits are weak), like the coarse FIFO sampler in
 * kj_g3.c, so the sample cannot lock to periodic frame cycles. Sampled
 * frames necessarily carry the full tick-read overhead the other 15/16
 * skip -- that overhead, not sampling bias, is what the gate removes from
 * unsampled frames' logic time (LOTUS A/B, hot-path results). */
static uint32_t s_capture_seq = 0x6d2b79f5u;
static bool s_capture_sampled_frame = true;
static bool s_frame_capture_sampled;
static bool s_capture_in_window[WINDOW];

bool kj_perf_capture_sampled(void) {
    s_frame_capture_sampled = s_capture_sampled_frame;
    return s_frame_capture_sampled;
}

void kj_perf_add(enum kj_perf_stage stage, uint64_t ticks) {
    s_frame_stage[stage] += (uint32_t)ticks;
}

void kj_perf_vblank_begin(void) {
    s_vblank_start = svcGetSystemTick();
    if (s_logic_start != 0) {
        kj_perf_add(KJ_PERF_LOGIC, s_vblank_start - s_logic_start);
    }
}

void kj_perf_vblank_end(void) {
    const uint64_t now = svcGetSystemTick();
    kj_perf_add(KJ_PERF_VBLANK_WAIT, now - s_vblank_start);
    s_logic_start = now;
    ++s_vblanks_since_publish;
}

void kj_perf_publish_begin(uint32_t scene_serial) {
    s_scene_serial = scene_serial;
    s_publish_start = svcGetSystemTick();
    if (s_logic_start != 0) {
        kj_perf_add(KJ_PERF_LOGIC, s_publish_start - s_logic_start);
    }
}

static int cmp_u32(const void *a, const void *b) {
    const uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y;
}

/* This window counts every game frame, including skipped pictures. */
static void record_game_logic(void) {
    s_capture_seq ^= s_capture_seq << 13;
    s_capture_seq ^= s_capture_seq >> 17;
    s_capture_seq ^= s_capture_seq << 5;
    s_capture_sampled_frame = (s_capture_seq >> 28) == 0;
    s_game_logic[s_game_n] = s_frame_stage[KJ_PERF_LOGIC];
    s_game_active[s_game_n] = s_frame_stage[KJ_PERF_LOGIC] + s_frame_stage[KJ_PERF_PUBLISH];
    ++s_game_n;
    if (s_game_n == WINDOW) {
        qsort(s_game_logic, WINDOW, sizeof(s_game_logic[0]), cmp_u32);
        kj_log("[gamecpu] 600 game frames, logic us p50 %lu p95 %lu p99 %lu max %lu (includes "
               "preemption; excludes V-blank wait)",
               (unsigned long)(s_game_logic[WINDOW / 2] / TICKS_PER_US),
               (unsigned long)(s_game_logic[WINDOW * 95 / 100] / TICKS_PER_US),
               (unsigned long)(s_game_logic[WINDOW * 99 / 100] / TICKS_PER_US),
               (unsigned long)(s_game_logic[WINDOW - 1] / TICKS_PER_US));
        s_game_n = 0;
        qsort(s_game_active, WINDOW, sizeof(s_game_active[0]), cmp_u32);
        kj_log("[gamecpu] active logic+publish us p50 %lu p95 %lu p99 %lu max %lu "
               "(includes skipped pictures and GPU wait; excludes V-blank wait; stages overlap)",
               (unsigned long)(s_game_active[WINDOW / 2] / TICKS_PER_US),
               (unsigned long)(s_game_active[WINDOW * 95 / 100] / TICKS_PER_US),
               (unsigned long)(s_game_active[WINDOW * 99 / 100] / TICKS_PER_US),
               (unsigned long)(s_game_active[WINDOW - 1] / TICKS_PER_US));
    }
}

/* Main-thread PMU window (hot-path Defect 10). Audio already programs
 * its core with REG_0 = instruction-cache miss, REG_1 = data-cache read
 * miss and the cycle counter (audio.c pmu_begin); this reuses those same
 * event selections on this thread's counters and never resets or
 * disables them: PERFCOUNTEROP_RESET from here would zero the shared
 * counters audio's [sndpmu] windows read. Enable once, then read-only
 * GET_VALUE deltas at window reports, so there is no per-frame SVC cost.
 * The hardware counters are 32-bit and wrap at 2^32 (cycles every ~16 s
 * at 268 MHz); a 600-publish window is ~29 s, so it contains exactly one
 * cycle-counter wrap, and the delta adds 2^32 when the value goes
 * backwards -- exact for windows under 32 s (two wraps). The miss
 * counters are far from wrapping at all. Programming is best-effort: audio
 * init already enabled the counters, and a second ENABLE from this
 * thread fails on hardware (hg-04 run 5: [sndpmu] healthy, this line
 * absent) -- availability is proven by the baseline GET_VALUE below,
 * not by ENABLE. A failed baseline (LOTUS/CITnLO does not implement
 * the SVC) logs one unavailable line with the result code and prints
 * no window lines -- no faked zeros; an all-zero delta (emulator stub)
 * is likewise suppressed. The first window only establishes the
 * baseline. */
static void pmu_report_window(void) {
#ifdef __3DS__
    static bool tried;
    static bool ready;
    static uint32_t prev[3];
    u64 values[3];
    const unsigned regs[3] = {PERFCOUNTERREG_CORE_CYCLE_COUNTER, PERFCOUNTERREG_CORE_COUNT_REG_0,
                              PERFCOUNTERREG_CORE_COUNT_REG_1};
    if (!tried) {
        u64 unused;
        tried = true;
        /* Best-effort: audio init may already have enabled these, and a
         * second ENABLE fails on hardware. The baseline reads below are
         * the availability test. */
        svcControlPerformanceCounter(&unused, PERFCOUNTEROP_ENABLE, 0, 0);
        svcControlPerformanceCounter(&unused, PERFCOUNTEROP_SET_VIRTUAL_COUNTER_ENABLED, true, 0);
        svcControlPerformanceCounter(&unused, PERFCOUNTEROP_SET_EVENT,
                                     PERFCOUNTERREG_CORE_COUNT_REG_0,
                                     PERFCOUNTEREVT_CORE_INST_CACHE_MISS);
        svcControlPerformanceCounter(&unused, PERFCOUNTEROP_SET_EVENT,
                                     PERFCOUNTERREG_CORE_COUNT_REG_1,
                                     PERFCOUNTEREVT_CORE_DATA_CACHE_READ_MISS);
        svcControlPerformanceCounter(&unused, PERFCOUNTEROP_SET_EVENT,
                                     PERFCOUNTERREG_CORE_CYCLE_COUNTER,
                                     PERFCOUNTEREVT_CORE_CYCLE_COUNT);
        for (int i = 0; i < 3; ++i) {
            const Result rc = svcControlPerformanceCounter(&values[i], PERFCOUNTEROP_GET_VALUE,
                                                           regs[i], 0);
            if (R_FAILED(rc)) {
                kj_log("[perf] pmu unavailable rc %08lx reg %d (main-thread counters skipped)",
                       (unsigned long)rc, i);
                return;
            }
            prev[i] = (uint32_t)values[i];
        }
        ready = true;
        return;
    }
    if (!ready) {
        return;
    }
    u64 delta[3];
    bool any = false;
    for (int i = 0; i < 3; ++i) {
        if (R_FAILED(svcControlPerformanceCounter(&values[i], PERFCOUNTEROP_GET_VALUE, regs[i],
                                                  0))) {
            ready = false;
            return;
        }
        const uint32_t now = (uint32_t)values[i];
        /* One wrap fits in a window under 32 s: add it back, or the cycle
         * count is reported modulo 2^32 (hg-05: 3.52 G instead of 7.83 G). */
        delta[i] = kj_perf_counter_delta(now, prev[i]);
        prev[i] = now;
        any = any || delta[i] != 0;
    }
    if (any) {
        kj_log("[perf] pmu main cycles %llu icache_miss %llu dcache_read_miss %llu per window "
               "(read-only; audio counters never reset here)",
               (unsigned long long)delta[0], (unsigned long long)delta[1],
               (unsigned long long)delta[2]);
    }
#endif
}

static void report(void) {
    static const char *const names[KJ_PERF_STAGE_COUNT] = {
        "logic",   "capture", "vbl_wait", "g2d",       "g3d",        "gpu_wait",
        "submit",  "publish", "pub_prep", "pub_draw",  "pub_rec", "vb_svc", "vb_upd",
    };
    static uint32_t sorted[WINDOW];

    for (int s = 0; s < KJ_PERF_STAGE_COUNT; ++s) {
        if (s == KJ_PERF_CAPTURE || s == KJ_PERF_VB_UPDATE) {
            /* Sampled-frame percentiles (hot-path Defects 3+9): only the
             * slots publish_end tagged as sampled carry a measurement;
             * the rest are structural zeros. VB_UPDATE (logic minus
             * capture) is only meaningful on those same sampled frames,
             * so it shares this branch. A percentile of sampled per-frame
             * values needs no x16 factor -- that factor would convert a
             * sampled sum into a full-window sum, which a percentile is
             * not. Every other stage is unchanged. */
            static uint32_t sampled[WINDOW];
            unsigned n = 0;
            for (unsigned i = 0; i < WINDOW; ++i) {
                if (s_capture_in_window[i]) {
                    sampled[n++] = s_samples[s][i];
                }
            }
            if (n == 0) {
                continue;
            }
            qsort(sampled, n, sizeof(sampled[0]), cmp_u32);
            kj_log("[perf] %-8s us p50 %5lu p95 %5lu p99 %5lu max %5lu", names[s],
                   (unsigned long)(sampled[n / 2] / TICKS_PER_US),
                   (unsigned long)(sampled[n * 95 / 100] / TICKS_PER_US),
                   (unsigned long)(sampled[n * 99 / 100] / TICKS_PER_US),
                   (unsigned long)(sampled[n - 1] / TICKS_PER_US));
            continue;
        }
        memcpy(sorted, s_samples[s], sizeof(sorted));
        qsort(sorted, WINDOW, sizeof(sorted[0]), cmp_u32);
        kj_log("[perf] %-8s us p50 %5lu p95 %5lu p99 %5lu max %5lu", names[s],
               (unsigned long)(sorted[WINDOW / 2] / TICKS_PER_US),
               (unsigned long)(sorted[WINDOW * 95 / 100] / TICKS_PER_US),
               (unsigned long)(sorted[WINDOW * 99 / 100] / TICKS_PER_US),
               (unsigned long)(sorted[WINDOW - 1] / TICKS_PER_US));
    }
    pmu_report_window();
    memcpy(sorted, s_interval, sizeof(sorted));
    qsort(sorted, WINDOW, sizeof(sorted[0]), cmp_u32);
    kj_log(
        "[perf] window %lu: %u publishes, emulated interval (vblanks) p50 %lu max %lu, misses %lu",
        (unsigned long)++s_windows, WINDOW, (unsigned long)sorted[WINDOW / 2],
        (unsigned long)sorted[WINDOW - 1], (unsigned long)s_misses);
    s_misses = 0;
    {
        uint32_t hist[5] = {0, 0, 0, 0, 0};
        for (unsigned i = 0; i < WINDOW; ++i) {
            const uint32_t v = s_real_interval[i];
            ++hist[v >= 4 ? 4 : v];
        }
        memcpy(sorted, s_frame_time, sizeof(sorted));
        qsort(sorted, WINDOW, sizeof(sorted[0]), cmp_u32);
        kj_log("[frame] submission interval (refreshes; LCD unobserved) 0:%lu 1:%lu 2:%lu 3:%lu "
               "4+:%lu; hitches %lu, "
               "presents skipped %lu; frame time us p50 %lu p99 %lu max %lu",
               (unsigned long)hist[0], (unsigned long)hist[1], (unsigned long)hist[2],
               (unsigned long)hist[3], (unsigned long)hist[4], (unsigned long)s_hitches,
               (unsigned long)s_skipped, (unsigned long)(sorted[WINDOW / 2] / TICKS_PER_US),
               (unsigned long)(sorted[WINDOW * 99 / 100] / TICKS_PER_US),
               (unsigned long)(sorted[WINDOW - 1] / TICKS_PER_US));
        const uint32_t shown = s_hitches < MAX_HITCH_LOG ? s_hitches : MAX_HITCH_LOG;
        if (shown > 0) {
            char line[640];
            int n = snprintf(line, sizeof(line),
                             "[frame] hitches, game frame(refreshes logic/g2d/g3d ms):");
            for (uint32_t i = 0; i < shown && n > 0 && n < (int)sizeof(line); ++i) {
                n += snprintf(line + n, sizeof(line) - (size_t)n, " %lu(%lu %lu/%lu/%lu)",
                              (unsigned long)s_hitch_frame[i], (unsigned long)s_hitch_len[i],
                              (unsigned long)(s_hitch_logic[i] / TICKS_PER_US / 1000u),
                              (unsigned long)(s_hitch_g2d[i] / TICKS_PER_US / 1000u),
                              (unsigned long)(s_hitch_g3d[i] / TICKS_PER_US / 1000u));
            }
            kj_log("%s", line);
            for (uint32_t i = 0; i < shown; ++i) {
                const uint32_t *k = s_hitch_counts[i];
                kj_log("[frame]   %lu scene %lu: tile conv %lu, spans %lu, quads %lu, tex uploads "
                       "%lu, "
                       "tex bytes compared %lu",
                       (unsigned long)s_hitch_frame[i], (unsigned long)s_hitch_scene[i],
                       (unsigned long)k[KJ_COUNT_TILE_CONV], (unsigned long)k[KJ_COUNT_SPANS],
                       (unsigned long)k[KJ_COUNT_QUADS], (unsigned long)k[KJ_COUNT_TEX_UPLOAD],
                       (unsigned long)k[KJ_COUNT_TEX_BYTES]);
            }
        }
        s_hitches = 0;
        s_skipped = 0;
    }
}

static void note_hitch(uint32_t game_frame, uint32_t refreshes) {
    if (s_hitches < MAX_HITCH_LOG) {
        s_hitch_frame[s_hitches] = game_frame;
        s_hitch_scene[s_hitches] = s_scene_serial;
        s_hitch_len[s_hitches] = refreshes;
        s_hitch_logic[s_hitches] = s_frame_stage[KJ_PERF_LOGIC];
        s_hitch_g2d[s_hitches] = s_frame_stage[KJ_PERF_G2D];
        s_hitch_g3d[s_hitches] = s_frame_stage[KJ_PERF_G3D];
        memcpy(s_hitch_counts[s_hitches], kj_perf_counts, sizeof(kj_perf_counts));
    }
    ++s_hitches;
}

void kj_perf_present_skipped(uint32_t game_frame) {
    ++s_skipped;
    (void)game_frame;
    kj_perf_add(KJ_PERF_PUBLISH, svcGetSystemTick() - s_publish_start);
    record_game_logic();
    s_frame_capture_sampled = false;
    memset(s_frame_stage, 0, sizeof(s_frame_stage));
    memset(kj_perf_counts, 0, sizeof(kj_perf_counts));
    s_logic_start = svcGetSystemTick();
}

void kj_perf_publish_end(uint32_t game_frame) {
    const uint64_t now = svcGetSystemTick();
    const uint32_t real = C3D_FrameCounter(0);
    const uint32_t real_interval = s_any_publish ? real - s_last_real : 2u;
    s_real_interval[s_n] = real_interval;
    s_frame_time[s_n] = s_any_publish ? (uint32_t)(now - s_last_submit) : 0u;
    s_last_real = real;
    s_last_submit = now;
    kj_perf_add(KJ_PERF_PUBLISH, now - s_publish_start);
    /* VB_UPDATE: non-capture logic on sampled frames (Defect 9). On
     * unsampled frames the stored value is the full logic stage and the
     * report's sampled branch excludes it. */
    {
        const uint32_t logic = s_frame_stage[KJ_PERF_LOGIC];
        const uint32_t capture = s_frame_stage[KJ_PERF_CAPTURE];
        s_frame_stage[KJ_PERF_VB_UPDATE] =
            s_frame_capture_sampled ? (logic > capture ? logic - capture : 0u) : logic;
    }
    /* kj_g3d_draw runs inside the screen draw: report g2d exclusive of it,
     * so logic + g2d + g3d + gpu_wait + submit is not double-counted. */
    {
        uint32_t *g2d = &s_frame_stage[KJ_PERF_G2D];
        const uint32_t g3d = s_frame_stage[KJ_PERF_G3D];
        *g2d = *g2d > g3d ? *g2d - g3d : 0u;
    }
    if (s_any_publish && real_interval != 2u) {
        note_hitch(game_frame, real_interval);
    }
    record_game_logic();
    memset(kj_perf_counts, 0, sizeof(kj_perf_counts));
    for (int s = 0; s < KJ_PERF_STAGE_COUNT; ++s) {
        s_samples[s][s_n] = s_frame_stage[s];
        s_frame_stage[s] = 0;
    }
    s_capture_in_window[s_n] = s_frame_capture_sampled;
    s_frame_capture_sampled = false;
    s_interval[s_n] = s_vblanks_since_publish;
    if (s_any_publish && s_vblanks_since_publish > 2) {
        ++s_misses;
    }
    s_any_publish = true;
    s_vblanks_since_publish = 0;
    if (++s_n == WINDOW) {
        s_n = 0;
        /* Profiler overhead, measured separately: this is not game or
         * render work and is deliberately logged after PUBLISH was closed. */
        const uint64_t report_start = svcGetSystemTick();
        report();
        kj_log("[perfrep] report %llu us per %u-submission window "
               "(profiler overhead, not game/render work)",
               (unsigned long long)((svcGetSystemTick() - report_start) / TICKS_PER_US),
               (unsigned)WINDOW);
    }
    s_logic_start = svcGetSystemTick();
}

#endif
