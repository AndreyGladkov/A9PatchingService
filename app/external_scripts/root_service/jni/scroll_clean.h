#pragma once

typedef enum {
    AFTER_SCROLL_NOTHING,
    AFTER_SCROLL_BRIDGE_AND_REPAINT,
    AFTER_SCROLL_REPAINT,
    AFTER_SCROLL_CLEAN,
    AFTER_SCROLL_CLEAN_SOFTLY,
} after_scroll;

enum { SCROLL_CLEAN_VARIANTS = 5 };

int scroll_clean_display_bits(int variant);

after_scroll after_scroll_for(int variant);
