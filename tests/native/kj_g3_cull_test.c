/*
 * kj_g3_cull_test.c: the box classification against all eight corners in
 * 128-bit arithmetic, for planes on both sides of the 32-bit limit.
 */
#include "kj_g3_cull.h"

#include <stdio.h>
#include <stdlib.h>

static uint32_t s_seed = 1;

static uint32_t next_random(void) {
    s_seed = s_seed * 1664525u + 1013904223u;
    return (s_seed >> 16) | (s_seed << 16);
}

static int corner_reference(const kj_g3_planes *planes, const int16_t lo[3], const int16_t hi[3]) {
    int result = 1;
    for (unsigned p = 0; p < 4; ++p) {
        unsigned outside = 0;
        for (unsigned corner = 0; corner < 8; ++corner) {
            __int128 d = (__int128)planes->wide[p][3] * KJ_G3_FX_ONE;
            for (unsigned i = 0; i < 3; ++i) {
                d += (__int128)planes->wide[p][i] * ((corner >> i) & 1u ? hi[i] : lo[i]);
            }
            outside += d < 0;
        }
        if (outside == 8) {
            return -1;
        }
        if (outside != 0) {
            result = 0;
        }
    }
    return result;
}

int main(void) {
    unsigned seen[3] = {0}, narrow = 0, wide = 0;
    for (unsigned n = 0; n < 400000; ++n) {
        kj_g3_planes planes;
        const unsigned shift = n % 34u; /* coefficient width: 2 to 35 bits */
        for (unsigned p = 0; p < 4; ++p) {
            for (unsigned i = 0; i < 4; ++i) {
                const uint64_t bits = ((uint64_t)next_random() << 32) | next_random();
                planes.wide[p][i] = (int64_t)bits >> (62u - shift);
            }
            if (n % 3u == 0) { /* bias towards boxes in front of every plane */
                planes.wide[p][3] = llabs(planes.wide[p][3]) * 8;
            }
        }
        if (n % 1000u == 0) {
            planes.wide[n % 4u][n % 3u] = n % 2000u ? INT32_MAX : -(int64_t)INT32_MAX - 1;
        }
        kj_g3_planes_prepare(&planes);
        planes.narrow ? ++narrow : ++wide;
        int16_t lo[3], hi[3];
        for (unsigned i = 0; i < 3; ++i) {
            const int16_t a = (int16_t)next_random(), b = (int16_t)next_random();
            lo[i] = a < b ? a : b;
            hi[i] = n % 5u == 0 ? lo[i] : (a < b ? b : a);
        }
        const int got = kj_g3_planes_classify(&planes, lo, hi);
        const int want = corner_reference(&planes, lo, hi);
        if (got != want) {
            fprintf(stderr, "FAIL case %u: got %d, want %d (narrow %d)\n", n, got, want,
                    planes.narrow);
            return EXIT_FAILURE;
        }
        ++seen[want + 1];
    }
    if (seen[0] == 0 || seen[1] == 0 || seen[2] == 0 || narrow == 0 || wide == 0) {
        fprintf(stderr, "FAIL: a result or coefficient width was never exercised\n");
        return EXIT_FAILURE;
    }
    puts("PASS kj_g3_cull: same class as testing the corners");
    return EXIT_SUCCESS;
}
