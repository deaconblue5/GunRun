// SPDX-License-Identifier: GPL-3.0-only
// Screen shape is stored by index in settings.ini. Keep the first three choices in their original order.
#pragma once

#define SLUG_SHAPE_ULTRA 3
// 3440 x 1440 is 43:18. Round the 224-line Neo Geo picture to an even width for equal sides.
// The extra scenery is for display only. Keep the board's Full width rules at their 16:9 limits.
#define SLUG_ULTRA_WIDTH 536
#define SLUG_ULTRA_SIDE ((SLUG_ULTRA_WIDTH - 320) / 2)

static inline int slug_screen_width(int shape) {
    if (shape == SLUG_SHAPE_ULTRA) return SLUG_ULTRA_WIDTH;
    return shape == 0 ? 400 : shape == 1 ? 360 : 320;
}

static inline const char *slug_screen_label(int width) {
    if (width == SLUG_ULTRA_WIDTH) return "21:9";
    return width == 400 ? "16:9" : width == 360 ? "16:10" : "4:3";
}
