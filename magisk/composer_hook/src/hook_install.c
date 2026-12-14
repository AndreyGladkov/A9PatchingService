#include "hook_install.h"

#include <string.h>

enum {
    BUILD_ID_OFFSET = 0x320,
    HOOK_SITE = 0x1d1690,
    CAVE = 0x1e7e10,
    ORIGINAL_LOOKUP_TABLE = 0x1e7e20,
    HOOK_SLOT = 0x4c9190,
};

static const uint8_t composer_build_id[16] = {
    0x28, 0x6c, 0x1b, 0x0d, 0x8c, 0x99, 0x3a, 0x17, 0xed, 0xe0, 0x2b, 0x45, 0xd6, 0x05, 0x3b, 0x62,
};

static const uint8_t branch_to_cave[4] = {0xe0, 0x59, 0x00, 0x14};

static const uint8_t cave_code[24] = {
    0x10, 0x17, 0x00, 0xd0, 0x10, 0xca, 0x40, 0xf9, 0x50, 0x00, 0x00, 0xb4,
    0x00, 0x02, 0x1f, 0xd6, 0xfd, 0x7b, 0xbe, 0xa9, 0x1c, 0xa6, 0xff, 0x17,
};

enum hook_install_result hook_install(uint8_t *composer_base, lookup_table_fn hook,
                                      lookup_table_fn *original) {
    if (memcmp(composer_base + BUILD_ID_OFFSET, composer_build_id, sizeof composer_build_id) != 0)
        return HOOK_WRONG_COMPOSER;
    if (memcmp(composer_base + HOOK_SITE, branch_to_cave, sizeof branch_to_cave) != 0 ||
        memcmp(composer_base + CAVE, cave_code, sizeof cave_code) != 0)
        return HOOK_SITE_NOT_PATCHED;
    *original = (lookup_table_fn)(composer_base + ORIGINAL_LOOKUP_TABLE);
    *(lookup_table_fn *)(composer_base + HOOK_SLOT) = hook;
    return HOOK_INSTALLED;
}
