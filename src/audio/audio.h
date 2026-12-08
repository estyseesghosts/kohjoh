#ifndef KJ_AUDIO_AUDIO_H
#define KJ_AUDIO_AUDIO_H

#include <stdbool.h>
#include <stdint.h>

/* Start NDSP output fed by the DS sound chip model (compat port_snd.c). */
bool kj_audio_init(void);
/* Per-V-blank bookkeeping on the game thread (cheap). */
void kj_audio_service(void);
void kj_audio_exit(void);
/* Cumulative ARM11 PMU totals of the mixer windows (prof builds; zeros
 * when unavailable). perf.c subtracts the window delta from its own. */
void kj_audio_pmu_totals(uint64_t *cycles, uint64_t *icache, uint64_t *dcache);

#endif
