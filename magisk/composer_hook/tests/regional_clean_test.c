#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/regional_clean.h"

enum { GL16_TABLES = 0x2b793, GC16_TABLES = 0x8895f, BALANCED_TABLES = 0xe5b2b, SPEED_TABLES = 0x1313df };

static uint32_t rng = 12345;
static uint8_t random_byte(void) {
    rng = rng * 1103515245u + 12345u;
    return (uint8_t)(rng >> 16);
}

static void packing_matches_lookup_table_layout(void) {
    uint8_t *frame = calloc(1, FRAME_BYTES), *vendor = calloc(1, FRAME_BYTES);
    uint8_t codes[PANEL_WIDTH];
    for (int y = 0; y < PANEL_HEIGHT; y++) {
        for (int x = 0; x < PANEL_WIDTH; x++) codes[x] = random_byte() % 3;
        pack_frame_pixels(frame, 0, y, PANEL_WIDTH, codes);
        uint8_t *row = vendor + (size_t)(y + FRAME_BLANK_ROWS) * FRAME_ROW_BYTES;
        for (int g = 0; g < PANEL_WIDTH / 4; g++)
            row[g * 4] = (uint8_t)(codes[4 * g] << 6 | codes[4 * g + 1] << 4 | codes[4 * g + 2] << 2 |
                                   codes[4 * g + 3]);
    }
    assert(memcmp(frame, vendor, FRAME_BYTES) == 0);
    free(frame), free(vendor);
}

static void composer_tables_have_logged_frame_counts(const char *composer_path) {
    FILE *f = fopen(composer_path, "rb");
    assert(f);
    static uint8_t image[0x200000];
    fread(image, 1, sizeof image, f);
    fclose(f);
    struct waveform gc16 = waveform_at_temperature(image + GC16_TABLES, 0x6a, 257, 10);
    struct waveform gl16 = waveform_at_temperature(image + GL16_TABLES, 0x6a, 257, 10);
    struct waveform speed = waveform_at_temperature(image + SPEED_TABLES, 0x1e, 257, 10);
    assert(gc16.frames == 30 && gl16.frames == 30 && speed.frames == 7);
    assert(waveform_code(&speed, 0x0f, 0) == 2 && waveform_code(&speed, 0xf0, 0) == 1);
    assert(waveform_code(&speed, 0x70, 0) == 0);
    assert(waveform_code(&gl16, 0xff, 5) == 0 && waveform_code(&gc16, 0xff, 9) != 0);
    assert(waveform_code(&gl16, ANTIGHOST_PAIR, 18) != 0);
    struct waveform balanced = waveform_at_temperature(image + BALANCED_TABLES, 0x38, 257, 10);
    assert(balanced.frames == 14 && waveform_code(&balanced, 0x70, 1) == 1);
}

enum { CLEAN_FRAMES = 3, CATCH_UP_FRAMES = 4, FAKE_STRIDE = 8, IDLE = 4 };
static uint8_t fake_tables[WAVE_KINDS + 1][1 + 257 * FAKE_STRIDE];

static struct waveform fake_waveform(int kind, int frames) {
    uint8_t *t = fake_tables[kind];
    t[0] = (uint8_t)frames;
    for (int pair = 0; pair < 257; pair++)
        for (int k = 0; k < frames; k++) t[1 + pair * FAKE_STRIDE + k] = (uint8_t)((pair + k + kind) % 3);
    return (struct waveform){.table = t, .pair_stride = FAKE_STRIDE, .frames = frames};
}

struct scene {
    uint8_t *drawn, *levels;
    uint16_t *pairs;
    struct update_input in;
    struct regional_clean rc;
};

static void scene_init(struct scene *s) {
    s->drawn = malloc(PANEL_PIXELS);
    s->levels = malloc(PANEL_PIXELS);
    s->pairs = malloc(PANEL_PIXELS * sizeof *s->pairs);
    s->in = (struct update_input){
        .levels = s->levels, .pairs = s->pairs, .drawn = s->drawn, .active = true,
        .waves = {[WAVE_CLEAN] = fake_waveform(WAVE_CLEAN, CLEAN_FRAMES),
                  [WAVE_CATCH_UP] = fake_waveform(WAVE_CATCH_UP, CATCH_UP_FRAMES)},
    };
    assert(regional_clean_init(&s->rc, IDLE));
}

static void scene_free(struct scene *s) {
    free(s->drawn), free(s->levels), free(s->pairs), free(s->rc.wave_pairs);
}

static void set_pixel(struct scene *s, size_t p, uint8_t panel, uint8_t vendor_new) {
    s->pairs[p] = (uint16_t)(panel << 4 | vendor_new);
    s->drawn[p] = vendor_new;
    s->levels[p] = vendor_new;
}

static void set_block(struct scene *s, int block, uint8_t panel, uint8_t vendor_new) {
    int x0 = (block % BLOCKS_X) * BLOCK_SIZE, y0 = (block / BLOCKS_X) * BLOCK_SIZE;
    for (int y = y0; y < y0 + BLOCK_SIZE; y++)
        for (int x = x0; x < x0 + BLOCK_SIZE; x++) set_pixel(s, (size_t)y * PANEL_WIDTH + x, panel, vendor_new);
}

static struct update_summary update(struct scene *s, bool active, int block, uint8_t panel,
                                    uint8_t vendor_new) {
    for (int i = 0; i < PANEL_PIXELS; i++) set_pixel(s, i, 15, 15);
    if (block >= 0) set_block(s, block, panel, vendor_new);
    s->in.active = active;
    return regional_clean_begin_update(&s->rc, &s->in);
}

static size_t pixel_of(int block) {
    return (size_t)(block / BLOCKS_X) * BLOCK_SIZE * PANEL_WIDTH + (block % BLOCKS_X) * BLOCK_SIZE;
}

static uint8_t frame_code(const uint8_t *frame, size_t pixel) {
    int x = (int)(pixel % PANEL_WIDTH), y = (int)(pixel / PANEL_WIDTH);
    uint8_t byte = frame[(size_t)(y + FRAME_BLANK_ROWS) * FRAME_ROW_BYTES + (x / 4) * 4];
    return (byte >> (6 - 2 * (x % 4))) & 3;
}

static void draw_frames(struct scene *s, int count) {
    uint8_t *frame = calloc(1, FRAME_BYTES);
    for (int i = 0; i < count; i++) regional_clean_draw(&s->rc, frame);
    free(frame);
}

static void speed_marks_redrawn_blocks_dirty_and_leaves_pairs(void) {
    struct scene s;
    scene_init(&s);
    const int scrolled = 500;
    update(&s, true, scrolled, 15, 0);
    assert(s.rc.state[scrolled] == BLOCK_MOVING && s.rc.state[scrolled + 1] == BLOCK_UNTRACKED);
    assert(regional_clean_dirty(&s.rc) && !regional_clean_pending(&s.rc));
    assert(s.pairs[pixel_of(scrolled)] == 0xf0);
    update(&s, true, -1, 0, 0);
    assert(s.rc.state[scrolled] == BLOCK_MOVING && regional_clean_dirty(&s.rc));
    scene_free(&s);
}

static int idle(struct scene *s, int frames) {
    int started = 0;
    for (int i = 0; i < frames; i++) started += regional_clean_idle_frame(&s->rc);
    return started;
}

static void dirty_blocks_are_cleaned_once_app_mode_updates_settle(void) {
    struct scene s;
    scene_init(&s);
    const int scrolled = 500;
    const size_t p = pixel_of(scrolled);
    update(&s, true, scrolled, 15, 0);
    assert(!regional_clean_waiting_for_idle(&s.rc));
    update(&s, false, scrolled, 0, 7);
    assert(s.pairs[p] == 0x07 && s.rc.state[scrolled] == BLOCK_MOVING);
    assert(regional_clean_waiting_for_idle(&s.rc));
    assert(idle(&s, IDLE - 1) == 0);
    update(&s, false, scrolled, 7, 7);
    assert(idle(&s, IDLE - 1) == 0 && idle(&s, 1) == 1);
    assert(s.rc.state[scrolled] == BLOCK_DRIVING && s.rc.wave_pairs[p] == 0x77);
    assert(!regional_clean_waiting_for_idle(&s.rc) && !regional_clean_dirty(&s.rc));

    uint8_t *frame = calloc(1, FRAME_BYTES);
    for (int k = 0; k < CLEAN_FRAMES; k++) {
        memset(frame, 0, FRAME_BYTES);
        regional_clean_draw(&s.rc, frame);
        assert(frame_code(frame, p) == (0x77 + k + WAVE_CLEAN) % 3);
        assert(frame_code(frame, pixel_of(scrolled + 1)) == 0);
    }
    free(frame);
    assert(!regional_clean_pending(&s.rc) && s.rc.state[scrolled] == BLOCK_UNTRACKED);
    scene_free(&s);
}

static void block_keeps_its_wave_when_later_updates_choose_another(void) {
    struct scene s;
    scene_init(&s);
    const int block = 600;
    update(&s, true, block, 15, 0);
    update(&s, false, block, 0, 0);
    assert(idle(&s, IDLE) == 1);
    s.in.waves[WAVE_CLEAN] = fake_waveform(WAVE_KINDS, CLEAN_FRAMES + 5);
    update(&s, false, -1, 0, 0);
    draw_frames(&s, CLEAN_FRAMES);
    assert(s.rc.state[block] == BLOCK_UNTRACKED);
    scene_free(&s);
}

static void speed_drives_gray_pixels_as_if_from_opposite_extreme(void) {
    struct scene s;
    scene_init(&s);
    const int block = 77;
    const size_t p = pixel_of(block);
    for (int i = 0; i < PANEL_PIXELS; i++) set_pixel(&s, i, 15, 15);
    set_pixel(&s, p, 7, 0);
    set_pixel(&s, p + 1, 9, 15);
    set_pixel(&s, p + 2, 0, 15);
    set_pixel(&s, p + 3, 7, 7);
    struct update_summary summary = regional_clean_begin_update(&s.rc, &s.in);
    assert(summary.from_gray == 1 && s.rc.state[block] == BLOCK_MOVING);
    assert(s.pairs[p] == 0xf0 && s.pairs[p + 1] == 0x0f && s.pairs[p + 2] == 0x0f && s.pairs[p + 3] == 0x77);
    scene_free(&s);
}

static void start_clean(struct scene *s, int block) {
    update(s, true, block, 15, 0);
    update(s, false, block, 0, 7);
    assert(idle(s, IDLE) == 1);
}

static void block_changed_during_clean_catches_up_after_it(void) {
    struct scene s;
    scene_init(&s);
    const int block = 9;
    const size_t p = pixel_of(block);
    start_clean(&s, block);
    update(&s, false, block, 7, 7);
    assert(!s.rc.stale[block]);
    struct update_summary scrolled_again = update(&s, true, block, 7, 15);
    assert(scrolled_again.stale == 1 && s.pairs[p] == 0x77 && s.drawn[p] == 7);

    draw_frames(&s, CLEAN_FRAMES);
    assert(s.rc.state[block] == BLOCK_DRIVING && s.rc.wave[block] == WAVE_CATCH_UP);
    assert(s.rc.wave_pairs[p] == 0x0f && s.drawn[p] == 15);
    draw_frames(&s, CATCH_UP_FRAMES);
    assert(s.rc.state[block] == BLOCK_MOVING && !regional_clean_pending(&s.rc));
    scene_free(&s);
}

static void block_changed_during_clean_in_app_mode_is_cleaned_again(void) {
    struct scene s;
    scene_init(&s);
    const int block = 10;
    const size_t p = pixel_of(block);
    start_clean(&s, block);
    update(&s, false, block, 7, 3);
    assert(s.rc.stale[block]);
    draw_frames(&s, CLEAN_FRAMES);
    assert(s.rc.wave[block] == WAVE_CLEAN && s.rc.wave_pairs[p] == 0x73);
    draw_frames(&s, CLEAN_FRAMES);
    assert(s.rc.state[block] == BLOCK_UNTRACKED);
    scene_free(&s);
}

static void antighost_marks_white_pixels_that_stay_white(void) {
    struct scene s;
    scene_init(&s);
    s.in.antighost_white = true;
    const int block = 42;
    update(&s, true, block, 0, 15);
    update(&s, false, block, 15, 15);
    assert(idle(&s, IDLE) == 1);
    assert(s.rc.wave_pairs[pixel_of(block)] == ANTIGHOST_PAIR);
    scene_free(&s);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    packing_matches_lookup_table_layout();
    composer_tables_have_logged_frame_counts(argv[1]);
    speed_marks_redrawn_blocks_dirty_and_leaves_pairs();
    dirty_blocks_are_cleaned_once_app_mode_updates_settle();
    block_keeps_its_wave_when_later_updates_choose_another();
    speed_drives_gray_pixels_as_if_from_opposite_extreme();
    block_changed_during_clean_catches_up_after_it();
    block_changed_during_clean_in_app_mode_is_cleaned_again();
    antighost_marks_white_pixels_that_stay_white();
    puts("regional_clean_test: ok");
    return 0;
}
