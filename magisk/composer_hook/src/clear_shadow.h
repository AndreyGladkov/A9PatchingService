#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void clear_shadow_init(void);

uint8_t clear_shadow_grey(uint8_t grey);

void clear_shadow_apply(uint8_t *grey, size_t pixels);

bool clear_shadow_applies_to(uint32_t display_mode);
