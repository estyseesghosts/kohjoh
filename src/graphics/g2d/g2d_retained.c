/*
 * g2d_retained.c: retained-layer storage and exact snapshot comparison.
 *
 * A layer is reusable only when the bytes it consumed are identical: the
 * registers/palette/map snapshot plus the character-byte range and ext
 * palette. The orchestrator decides when to build and draw; this module owns
 * the caches, their persistent allocations and the comparisons.
 */

#include "graphics/g2d/g2d_internal.h"

#include "graphics/resources/atlas.h"

#include <stdlib.h>
#include <string.h>

kj_g2d_layer_cache kj_g2d_bg_cache[2][4];
kj_g2d_layer_cache kj_g2d_obj_cache[2];
kj_g2d_screen_memo kj_g2d_memo[2];
uint32_t kj_g2d_skipped_screens, kj_g2d_reused_layers, kj_g2d_rebuilt_layers;
uint32_t kj_g2d_char_bytes_compared;

bool kj_g2d_cache_alloc(kj_g2d_layer_cache *lc) {
    if (lc->quads == NULL) {
        lc->quads = linearAlloc(KJ_G2D_CACHE_QUADS * 4u * sizeof(kj_v2d));
    }
    return lc->quads != NULL;
}

void kj_g2d_layer_cache_reset(kj_g2d_layer_cache *lc) {
    /* chars is malloc'd; quads and band are PICA-visible linear memory.
     * Do not mix the allocator families. */
    free(lc->chars);
    if (lc->quads != NULL) {
        linearFree(lc->quads);
    }
    if (lc->band != NULL) {
        linearFree(lc->band);
    }
    memset(lc, 0, sizeof(*lc));
}

bool kj_g2d_chars_same(const kj_g2d_layer_cache *lc, const uint8_t *vram) {
#ifndef HGSS_PROFILE_OFF
    kj_g2d_char_bytes_compared += lc->char_len;
#endif
    return lc->char_len == 0 || memcmp(lc->chars, vram + lc->char_lo, lc->char_len) == 0;
}

void kj_g2d_chars_keep(kj_g2d_layer_cache *lc, const uint8_t *vram, uint32_t lo, uint32_t hi) {
    if (hi <= lo) {
        lc->char_len = 0;
        return;
    }
    const uint32_t len = hi - lo;
    if (len > lc->char_cap) {
        free(lc->chars);
        lc->chars = malloc(len);
        lc->char_cap = lc->chars != NULL ? len : 0;
    }
    if (lc->chars == NULL) {
        lc->valid = false;
        lc->char_len = 0;
        return;
    }
    memcpy(lc->chars, vram + lo, len);
    lc->char_lo = lo;
    lc->char_len = len;
}

/* A text BG's map is decoded with address & (vram_size - 1), so its logical
 * byte range can wrap. Split it before any pointer arithmetic: reading
 * vram + offset for the full length would leave the allocation. Validate the
 * lengths before subtracting them (Coffeepot §8). */
static bool map_segments(uint32_t vram_size, uint32_t offset, uint32_t length, uint32_t *first,
                         uint32_t *second) {
    if (vram_size == 0u || offset >= vram_size || length > KJ_G2D_MAP_MAX || length > vram_size) {
        return false;
    }
    if (length <= vram_size - offset) {
        *first = length;
        *second = 0u;
    } else {
        *first = vram_size - offset;
        *second = length - *first;
    }
    return true;
}

bool kj_g2d_map_matches(const kj_g2d_layer_cache *lc, const uint8_t *vram, uint32_t vram_size,
                        uint32_t offset, uint32_t length) {
    uint32_t first, second;
    if (!map_segments(vram_size, offset, length, &first, &second) || lc->map_off != offset ||
        lc->map_len != length) {
        return false;
    }
    if (memcmp(lc->map, vram + offset, first) != 0) {
        return false;
    }
    return second == 0u || memcmp(lc->map + first, vram, second) == 0;
}

void kj_g2d_map_keep(kj_g2d_layer_cache *lc, const uint8_t *vram, uint32_t vram_size,
                     uint32_t offset, uint32_t length) {
    uint32_t first, second;
    if (!map_segments(vram_size, offset, length, &first, &second)) {
        lc->valid = false;
        lc->map_off = 0u;
        lc->map_len = 0u;
        return;
    }
    memcpy(lc->map, vram + offset, first);
    if (second != 0u) {
        memcpy(lc->map + first, vram, second);
    }
    lc->map_off = offset;
    lc->map_len = length;
}
