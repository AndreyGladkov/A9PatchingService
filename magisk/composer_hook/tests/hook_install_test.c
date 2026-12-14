#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/hook_install.h"

enum { IMAGE_SIZE = 0x4ca000, HOOK_SLOT = 0x4c9190, ORIGINAL_LOOKUP_TABLE = 0x1e7e20 };

static int fake_hook(uint8_t *frame, int mode, const uint16_t *pairs) {
    (void)frame, (void)pairs;
    return mode;
}

static uint8_t *load_image(const char *path) {
    uint8_t *image = calloc(1, IMAGE_SIZE);
    FILE *f = fopen(path, "rb");
    assert(f);
    fread(image, 1, IMAGE_SIZE, f);
    fclose(f);
    return image;
}

static lookup_table_fn slot_of(uint8_t *image) {
    lookup_table_fn slot;
    memcpy(&slot, image + HOOK_SLOT, sizeof slot);
    return slot;
}

static void installs_into_patched_composer(const char *patched) {
    uint8_t *image = load_image(patched);
    lookup_table_fn original = NULL;
    assert(hook_install(image, fake_hook, &original) == HOOK_INSTALLED);
    assert(slot_of(image) == fake_hook);
    assert((uint8_t *)original == image + ORIGINAL_LOOKUP_TABLE);
    free(image);
}

static void refuses_composer_without_trampoline(const char *unpatched) {
    uint8_t *image = load_image(unpatched);
    lookup_table_fn original = NULL;
    assert(hook_install(image, fake_hook, &original) == HOOK_SITE_NOT_PATCHED);
    assert(slot_of(image) == NULL && original == NULL);
    free(image);
}

static void refuses_other_binary(const char *patched) {
    uint8_t *image = load_image(patched);
    image[0x320] ^= 1;
    lookup_table_fn original = NULL;
    assert(hook_install(image, fake_hook, &original) == HOOK_WRONG_COMPOSER);
    assert(slot_of(image) == NULL);
    free(image);
}

int main(int argc, char **argv) {
    assert(argc == 3);
    installs_into_patched_composer(argv[1]);
    refuses_composer_without_trampoline(argv[2]);
    refuses_other_binary(argv[1]);
    puts("hook_install_test: ok");
    return 0;
}
