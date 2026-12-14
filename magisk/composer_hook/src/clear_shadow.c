#include "clear_shadow.h"

/*
 * Curve from hisense-a9-kernel patch 0050 (a9t_clear_ui_grey): near-black text goes to level 0,
 * greys from 200 up keep their bytes. Applied to the grey frame before the vendor's g16 lookup, it
 * gives the same levels as that patch's g16s table.
 */
enum {
    SHADOW_BLACK_MAX = 30,
    SHADOW_CURVE_END = 200,
    CLEAR_MODE = 3,
    MODE_NUMBER = 0xff,
};

static uint8_t shadow_lut[256];

uint8_t clear_shadow_grey(uint8_t grey) {
    if (grey <= SHADOW_BLACK_MAX) return 0;
    if (grey < SHADOW_CURVE_END)
        return (uint8_t)((grey - SHADOW_BLACK_MAX) * SHADOW_CURVE_END /
                         (SHADOW_CURVE_END - SHADOW_BLACK_MAX));
    return grey;
}

void clear_shadow_init(void) {
    for (int grey = 0; grey < 256; grey++) shadow_lut[grey] = clear_shadow_grey((uint8_t)grey);
}

void clear_shadow_apply(uint8_t *grey, size_t pixels) {
    for (size_t i = 0; i < pixels; i++) grey[i] = shadow_lut[grey[i]];
}

bool clear_shadow_applies_to(uint32_t display_mode) {
    return (display_mode & MODE_NUMBER) == CLEAR_MODE;
}
