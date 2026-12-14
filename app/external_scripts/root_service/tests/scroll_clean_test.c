#include <assert.h>
#include <stdio.h>

#include "../jni/scroll_clean.h"

int main(void) {
    assert(scroll_clean_display_bits(0) == 0);
    assert(scroll_clean_display_bits(1) == 0x1000);
    assert(scroll_clean_display_bits(2) == 0x3000);
    assert(scroll_clean_display_bits(3) == 0x4000);
    assert(scroll_clean_display_bits(4) == 0x4000);
    assert(scroll_clean_display_bits(5) == 0 && scroll_clean_display_bits(-1) == 0);
    assert(after_scroll_for(0) == AFTER_SCROLL_BRIDGE_AND_REPAINT);
    assert(after_scroll_for(1) == AFTER_SCROLL_REPAINT && after_scroll_for(2) == AFTER_SCROLL_REPAINT);
    assert(after_scroll_for(3) == AFTER_SCROLL_CLEAN);
    assert(after_scroll_for(4) == AFTER_SCROLL_CLEAN_SOFTLY);
    assert(after_scroll_for(7) == AFTER_SCROLL_BRIDGE_AND_REPAINT);
    puts("scroll_clean_test: ok");
    return 0;
}
