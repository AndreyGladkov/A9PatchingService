#include <stdio.h>
#include <stdlib.h>

#include "../src/clear_shadow.h"

static int failures;

static void expect(int condition, const char *what) {
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", what);
        failures++;
    }
}

static void curve_matches_kernel_patch_points(void) {
    expect(clear_shadow_grey(0) == 0, "0 -> 0");
    expect(clear_shadow_grey(30) == 0, "30 -> 0");
    expect(clear_shadow_grey(43) == 15, "43 -> 15");
    expect(clear_shadow_grey(115) == 100, "115 -> 100");
    expect(clear_shadow_grey(199) == 198, "199 -> 198");
    expect(clear_shadow_grey(200) == 200, "200 -> 200");
    expect(clear_shadow_grey(255) == 255, "255 -> 255");
}

static void curve_never_brightens_and_keeps_order(void) {
    for (int g = 1; g < 256; g++) {
        expect(clear_shadow_grey((uint8_t)g) <= g, "no grey gets lighter");
        expect(clear_shadow_grey((uint8_t)g) >= clear_shadow_grey((uint8_t)(g - 1)),
               "curve is monotonic");
    }
}

static void near_black_lands_on_level_zero(void) {
    for (int g = 0; g <= 43; g++)
        expect(clear_shadow_grey((uint8_t)g) >> 4 == 0, "grey <= 43 becomes level 0");
}

static void apply_rewrites_every_pixel(void) {
    uint8_t frame[256];
    for (int g = 0; g < 256; g++) frame[g] = (uint8_t)g;
    clear_shadow_apply(frame, sizeof frame);
    for (int g = 0; g < 256; g++)
        expect(frame[g] == clear_shadow_grey((uint8_t)g), "apply uses the curve");
}

static void only_clear_mode_is_shaded(void) {
    expect(clear_shadow_applies_to(515), "Clear 0x203");
    expect(clear_shadow_applies_to(0x103), "Clear with the vendor's 0x100");
    expect(clear_shadow_applies_to(0xa03), "Clear with 0x800");
    expect(!clear_shadow_applies_to(513), "not Balanced");
    expect(!clear_shadow_applies_to(518), "not Smooth");
    expect(!clear_shadow_applies_to(521), "not Speed");
    expect(!clear_shadow_applies_to(2), "not GC16");
}

int main(void) {
    clear_shadow_init();
    curve_matches_kernel_patch_points();
    curve_never_brightens_and_keeps_order();
    near_black_lands_on_level_zero();
    apply_rewrites_every_pixel();
    only_clear_mode_is_shaded();
    if (failures) return EXIT_FAILURE;
    puts("clear_shadow_test: ok");
    return EXIT_SUCCESS;
}
