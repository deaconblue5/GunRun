// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../shared/slug_screen.h"

// A normal picture leaves at least one sprite strip free before the 512-pixel wrap.
// At 21:9 we draw the map beyond that ring, but each sprite still belongs to one side only.
static inline int slug_valid_width(int width) {
    return (width >= 320 && width <= 496 && !(width & 1)) || width == SLUG_ULTRA_WIDTH;
}

static inline int slug_screen_x(int x, int width) {
    const int side = (width - 320) / 2;
    if (width != SLUG_ULTRA_WIDTH) return (x + side) & 511;
    // Leave room at the right for the last strip's 15 remaining pixels.
    const int first = (SLUG_ULTRA_WIDTH - 512 - 16) / 2;
    return ((x + side - first) & 511) + first;
}
