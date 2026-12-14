#pragma once

#include <stddef.h>

#define CLEAN_RECT_PROPERTY "vendor.display.a9_clean_rect"

int clean_rect_property_value(const char *args, unsigned request, char *value, size_t size);

int clean_speed_area_property_value(unsigned request, int softly, char *value, size_t size);

int clean_cancel_property_value(unsigned request, char *value, size_t size);
