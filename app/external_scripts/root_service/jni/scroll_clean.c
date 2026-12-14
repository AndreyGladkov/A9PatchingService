#include "scroll_clean.h"

/*
 * Read only by the lookUpTable hook in the composer's libReadingModeEngine.so replacement: blocks
 * drawn by Speed carrying 0x1000 are cleaned with GC16 (GL16 with 0x2000) after the scroll.
 */
#define DISPLAY_MODE_REGIONAL_CLEAN 0x1000
#define DISPLAY_MODE_REGIONAL_CLEAN_GL16 0x2000
/*
 * Also read only by that hook: Speed carrying 0x4000 leaves still tiles alone, and the hook records
 * the pixels it drew so the clean after the scroll covers those pixels only.
 */
#define DISPLAY_MODE_HOLD_STILL_TILES 0x4000

int scroll_clean_display_bits(int variant) {
    static const int bits[SCROLL_CLEAN_VARIANTS] = {
        0,
        DISPLAY_MODE_REGIONAL_CLEAN,
        DISPLAY_MODE_REGIONAL_CLEAN | DISPLAY_MODE_REGIONAL_CLEAN_GL16,
        DISPLAY_MODE_HOLD_STILL_TILES,
        DISPLAY_MODE_HOLD_STILL_TILES,
    };
    return variant >= 0 && variant < SCROLL_CLEAN_VARIANTS ? bits[variant] : 0;
}

after_scroll after_scroll_for(int variant) {
    static const after_scroll after[SCROLL_CLEAN_VARIANTS] = {
        AFTER_SCROLL_BRIDGE_AND_REPAINT,
        AFTER_SCROLL_REPAINT,
        AFTER_SCROLL_REPAINT,
        AFTER_SCROLL_CLEAN,
        AFTER_SCROLL_CLEAN_SOFTLY,
    };
    return variant >= 0 && variant < SCROLL_CLEAN_VARIANTS ? after[variant] : AFTER_SCROLL_BRIDGE_AND_REPAINT;
}
