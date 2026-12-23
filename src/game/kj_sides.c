/*
 * kj_sides.c: how the opening's and the tutorial's backdrops go on into the
 * wide screen's sides.
 *
 * These scenes have no screen of their own in kj_layouts.c, and each layer
 * needs its own treatment, so the rules name the layers themselves. The
 * hashes are printed by the program with `debug: 0x80` in script.txt
 * ("[wide art] engine E bg B tiles <hash>").
 */

#include "graphics/layout/side_rules.h"

static const kj_side_rule RULES[] = {
    /* The opening: the sky's arcs (their fall was measured on the layer),
     * the green wipe, the grass in front, and the village. The village is
     * drawn in columns 0-383 of its 512. */
    {.art = 0x663cf0cca930caddull, .kind = KJ_SIDE_BEND, .fall_top = 23, .fall_bottom = 30},
    {.art = 0x94ca23b3e3753df5ull, .kind = KJ_SIDE_MAP},
    {.art = 0xb2e0ff9293fceda8ull, .kind = KJ_SIDE_MAP},
    {.art = 0xb093e75aa122425full, .kind = KJ_SIDE_MIRROR, .left = 0, .right = 384},
    /* Professor Oak's introduction: the plain backdrop, and the ones that
     * show the control pad, A and B, and X and Y. */
    {.art = 0xa61c7b2d98d58f84ull, .kind = KJ_SIDE_EDGE},
    {.art = 0xedb1714415fd95aaull, .kind = KJ_SIDE_EDGE},
    {.art = 0x168a332e949a9869ull, .kind = KJ_SIDE_EDGE},
    {.art = 0xd1082aae2fc8a3baull, .kind = KJ_SIDE_EDGE},
};

const kj_side_rule *kj_side_rules(uint32_t *count) {
    *count = sizeof(RULES) / sizeof(RULES[0]);
    return RULES;
}
