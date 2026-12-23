/*
 * kj_g3_cull.h: classify an object-space box against the picture's side
 * planes. Private to src/runtime; it references no live G3 state, so the
 * host tests can compare it with a plain corner test.
 */
#ifndef KJ_G3_CULL_H
#define KJ_G3_CULL_H

#include "kj_g3_matrix.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct kj_g3_planes {
    int64_t wide[4][4]; /* plane p: wide[p] . (x, y, z, 1) >= 0 is inside */
    /* The same planes and their absolute xyz, valid when `narrow`: the
     * products are then single 32x32 multiplies. */
    bool narrow;
    int32_t coef[4][4];
    int32_t magnitude[4][3];
} kj_g3_planes;

/* Fill the narrow form from `wide`. */
static inline void kj_g3_planes_prepare(kj_g3_planes *planes) {
    planes->narrow = true;
    for (unsigned p = 0; p < 4; ++p) {
        for (unsigned i = 0; i < 4; ++i) {
            const int64_t v = planes->wide[p][i];
            if (v > INT32_MAX || v < -INT32_MAX) {
                planes->narrow = false;
                return;
            }
            planes->coef[p][i] = (int32_t)v;
            if (i < 3) {
                planes->magnitude[p][i] = (int32_t)(v < 0 ? -v : v);
            }
        }
    }
}

/* -1: the box is wholly outside one plane; 1: wholly inside all four;
 * 0: it straddles. Exact integer maxima/minima over the box's corners
 * (centre value plus or minus the absolute extent), doubled to stay
 * integral: the same answer as testing all eight corners. */
static inline int kj_g3_planes_classify(const kj_g3_planes *planes, const int16_t lo[3],
                                        const int16_t hi[3]) {
    const int32_t c0 = lo[0] + hi[0], c1 = lo[1] + hi[1], c2 = lo[2] + hi[2];
    const int32_t e0 = hi[0] - lo[0], e1 = hi[1] - lo[1], e2 = hi[2] - lo[2];
    bool inside = true;
    for (unsigned p = 0; p < 4; ++p) {
        int64_t centre, extent;
        if (planes->narrow) {
            const int32_t *a = planes->coef[p];
            const int32_t *m = planes->magnitude[p];
            centre = (int64_t)a[0] * c0 + (int64_t)a[1] * c1 + (int64_t)a[2] * c2 +
                     (int64_t)a[3] * (2 * KJ_G3_FX_ONE);
            extent = (int64_t)m[0] * e0 + (int64_t)m[1] * e1 + (int64_t)m[2] * e2;
        } else {
            const int64_t *a = planes->wide[p];
            centre = a[0] * c0 + a[1] * c1 + a[2] * c2 + a[3] * (2 * KJ_G3_FX_ONE);
            extent = (a[0] < 0 ? -a[0] : a[0]) * e0 + (a[1] < 0 ? -a[1] : a[1]) * e1 +
                     (a[2] < 0 ? -a[2] : a[2]) * e2;
        }
        if (centre + extent < 0) {
            return -1;
        }
        inside = inside && centre - extent >= 0;
    }
    return inside ? 1 : 0;
}

#endif
