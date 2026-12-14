#include "clean_rect.h"

#include <stdio.h>

enum { SCREEN_WIDTH = 824, SCREEN_HEIGHT = 1648 };

static long long clamp(long long value, long long low, long long high) {
    return value < low ? low : value > high ? high : value;
}

/*
 * The composer hook (magisk/composer_hook, reading_mode_shim.c) parses "request x y width height"
 * in screen pixels, or "request speed" for the pixels Speed drew since it was last entered ("request
 * soft" cleans them without the full clear's pass through black), or "request cancel" to drop a
 * clean that has not started. The
 * request number makes every value new: a property set to the value it already holds wakes no one
 * waiting on it.
 */
int clean_rect_property_value(const char *args, unsigned request, char *value, size_t size) {
    int x, y, width, height;
    char trailing;
    if (sscanf(args, "%d %d %d %d %c", &x, &y, &width, &height, &trailing) != 4) return 0;
    if (width <= 0 || height <= 0) return 0;
    long long left = clamp(x, 0, SCREEN_WIDTH), right = clamp((long long)x + width, 0, SCREEN_WIDTH);
    long long top = clamp(y, 0, SCREEN_HEIGHT), bottom = clamp((long long)y + height, 0, SCREEN_HEIGHT);
    if (left >= right || top >= bottom) return 0;
    int written = snprintf(value, size, "%u %lld %lld %lld %lld", request, left, top, right - left, bottom - top);
    return written > 0 && (size_t)written < size;
}

int clean_speed_area_property_value(unsigned request, int softly, char *value, size_t size) {
    int written = snprintf(value, size, "%u %s", request, softly ? "soft" : "speed");
    return written > 0 && (size_t)written < size;
}

int clean_cancel_property_value(unsigned request, char *value, size_t size) {
    int written = snprintf(value, size, "%u cancel", request);
    return written > 0 && (size_t)written < size;
}
