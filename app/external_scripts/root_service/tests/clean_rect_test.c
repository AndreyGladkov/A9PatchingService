#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../jni/clean_rect.h"

static int value_for(const char *args, unsigned request, char *value) {
    return clean_rect_property_value(args, request, value, 92);
}

int main(void) {
    char value[92];
    assert(value_for("0 0 412 400", 7, value) && strcmp(value, "7 0 0 412 400") == 0);
    assert(value_for(" -5 10 30 40", 8, value) && strcmp(value, "8 0 10 25 40") == 0);
    assert(value_for("800 1600 100 100", 9, value) && strcmp(value, "9 800 1600 24 48") == 0);
    assert(!value_for("-2147483648 0 2147483647 10", 10, value));
    assert(value_for("-10 -10 2147483647 2147483647", 11, value) && strcmp(value, "11 0 0 824 1648") == 0);
    assert(!value_for("824 0 10 10", 1, value));
    assert(!value_for("0 1648 10 10", 1, value));
    assert(!value_for("0 0 412", 1, value));
    assert(!value_for("0 0 412 400 9", 1, value));
    assert(!value_for("0 0 0 400", 1, value));
    assert(!value_for("0 0 10 -1", 1, value));
    assert(!value_for("a b c d", 1, value));
    char tiny[6];
    assert(!clean_rect_property_value("0 0 412 400", 1, tiny, sizeof tiny));
    assert(clean_speed_area_property_value(12, 0, value, sizeof value) && strcmp(value, "12 speed") == 0);
    assert(clean_speed_area_property_value(13, 1, value, sizeof value) && strcmp(value, "13 soft") == 0);
    assert(!clean_speed_area_property_value(123, 0, tiny, 4));
    assert(clean_cancel_property_value(14, value, sizeof value) && strcmp(value, "14 cancel") == 0);
    puts("clean_rect_test: ok");
    return 0;
}
