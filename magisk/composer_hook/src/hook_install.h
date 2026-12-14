#pragma once

#include <stdint.h>

typedef int (*lookup_table_fn)(uint8_t *frame, int mode, const uint16_t *pairs);

enum hook_install_result {
    HOOK_INSTALLED,
    HOOK_WRONG_COMPOSER,
    HOOK_SITE_NOT_PATCHED,
};

enum hook_install_result hook_install(uint8_t *composer_base, lookup_table_fn hook,
                                      lookup_table_fn *original);
