#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/clean_mask.h"

static uint8_t code_at(const uint8_t *frame, int x, int y) {
    uint8_t byte = frame[(size_t)(y + FRAME_BLANK_ROWS) * FRAME_ROW_BYTES + (x / 4) * 4];
    return (byte >> (6 - 2 * (x % 4))) & 3;
}

static void screen_rect_maps_to_rotated_panel(void) {
    struct panel_rect top_left = panel_rect_from_screen(0, 0, 100, 40);
    assert(top_left.x == 0 && top_left.y == PANEL_HEIGHT - 100);
    assert(top_left.width == 40 && top_left.height == 100);
    struct panel_rect bottom_right = panel_rect_from_screen(SCREEN_WIDTH - 10, SCREEN_HEIGHT - 20, 10, 20);
    assert(bottom_right.x == PANEL_WIDTH - 20 && bottom_right.y == 0);
    assert(bottom_right.width == 20 && bottom_right.height == 10);
}

static void only_rects_on_the_screen_fit(void) {
    assert(screen_rect_fits(0, 0, 824, 1648));
    assert(screen_rect_fits(800, 1600, 24, 48));
    assert(!screen_rect_fits(800, 1600, 25, 48));
    assert(!screen_rect_fits(-1, 0, 10, 10));
    assert(!screen_rect_fits(0, 0, 0, 10));
    assert(!screen_rect_fits(10, 10, 2147483647, 10));
    assert(!screen_rect_fits(10, 10, 10, 2147483647));
}

static void union_covers_both_rects(void) {
    struct panel_rect u = panel_rect_union((struct panel_rect){10, 20, 5, 5}, (struct panel_rect){30, 2, 10, 4});
    assert(u.x == 10 && u.y == 2 && u.width == 30 && u.height == 23);
}

static void mask_keeps_codes_inside_only(void) {
    uint8_t *frame = malloc(FRAME_BYTES);
    memset(frame, 0xff, FRAME_BYTES);
    struct panel_rect keep = {.x = 5, .y = 2, .width = 5, .height = 2};
    mask_frame_outside(frame, keep, NULL);
    for (int y = 0; y < PANEL_HEIGHT; y++)
        for (int x = 0; x < PANEL_WIDTH; x++) {
            bool inside = x >= 5 && x < 10 && y >= 2 && y < 4;
            assert(code_at(frame, x, y) == (inside ? 3 : 0));
        }
    for (size_t i = 0; i < (size_t)FRAME_BLANK_ROWS * FRAME_ROW_BYTES; i++) assert(frame[i] == 0xff);
    for (int y = 0; y < PANEL_HEIGHT; y++) {
        const uint8_t *row = frame + (size_t)(y + FRAME_BLANK_ROWS) * FRAME_ROW_BYTES;
        for (int i = 0; i < FRAME_ROW_BYTES; i++)
            if (i % 4 != 0 || i / 4 >= PANEL_WIDTH / 4) assert(row[i] == 0xff);
    }
    free(frame);
}

static void mask_clips_rect_to_panel(void) {
    uint8_t *frame = malloc(FRAME_BYTES);
    memset(frame, 0xff, FRAME_BYTES);
    mask_frame_outside(frame, (struct panel_rect){.x = -3, .y = PANEL_HEIGHT - 1, .width = 5, .height = 9}, NULL);
    assert(code_at(frame, 0, PANEL_HEIGHT - 1) == 3 && code_at(frame, 1, PANEL_HEIGHT - 1) == 3);
    assert(code_at(frame, 2, PANEL_HEIGHT - 1) == 0 && code_at(frame, 0, PANEL_HEIGHT - 2) == 0);
    free(frame);
}

static uint16_t *unchanged_pairs(void) {
    uint16_t *pairs = malloc(PANEL_PIXELS * sizeof *pairs);
    for (int i = 0; i < PANEL_PIXELS; i++) pairs[i] = (uint16_t)((i % 16) << 4 | (i % 16));
    return pairs;
}

static uint8_t *no_levels(void) {
    uint8_t *levels = malloc(PANEL_PIXELS);
    memset(levels, NO_LEVEL, PANEL_PIXELS);
    return levels;
}

static void driven_pixels_are_marked_once(void) {
    uint16_t *pairs = unchanged_pairs();
    uint8_t *pixels = calloc(PANEL_PIXELS, 1);
    uint8_t *levels = no_levels();
    assert(mark_driven(pixels, levels, pairs, NULL) == 0);
    pairs[3 * PANEL_WIDTH + 5] = 0x70;
    pairs[7 * PANEL_WIDTH + 30] = 0xf0;
    pairs[20 * PANEL_WIDTH + 12] = ANTIGHOST_PAIR;
    assert(mark_driven(pixels, levels, pairs, NULL) == 3);
    for (int i = 0; i < PANEL_PIXELS; i++)
        assert(pixels[i] == (i == 3 * PANEL_WIDTH + 5 || i == 7 * PANEL_WIDTH + 30 || i == 20 * PANEL_WIDTH + 12));
    pairs[600 * PANEL_WIDTH + 1600] = 0x0f;
    assert(mark_driven(pixels, levels, pairs, NULL) == 1);
    free(levels);
    free(pixels);
    free(pairs);
}

static void mask_also_keeps_marked_pixels(void) {
    uint8_t *frame = malloc(FRAME_BYTES);
    memset(frame, 0xff, FRAME_BYTES);
    uint8_t *pixels = calloc(PANEL_PIXELS, 1);
    pixels[700 * PANEL_WIDTH + 1001] = 1;
    mask_frame_outside(frame, (struct panel_rect){.x = 0, .y = 0, .width = 2, .height = 1}, pixels);
    for (int y = 0; y < PANEL_HEIGHT; y++)
        for (int x = 0; x < PANEL_WIDTH; x++) {
            bool kept = (y == 0 && x < 2) || (y == 700 && x == 1001);
            assert(code_at(frame, x, y) == (kept ? 3 : 0));
        }
    free(pixels);
    free(frame);
}

static void union_with_empty_keeps_the_other(void) {
    struct panel_rect r = {.x = 40, .y = 50, .width = 3, .height = 4};
    struct panel_rect u = panel_rect_union((struct panel_rect){0}, r);
    assert(u.x == 40 && u.y == 50 && u.width == 3 && u.height == 4);
    u = panel_rect_union(r, (struct panel_rect){0});
    assert(u.x == 40 && u.y == 50 && u.width == 3 && u.height == 4);
    assert(panel_rect_empty(panel_rect_union((struct panel_rect){0}, (struct panel_rect){0})));
}

static void tiles_move_with_several_black_or_white_changes(void) {
    uint16_t *pairs = unchanged_pairs();
    uint8_t *tiles = malloc(TILES);
    for (int x = 0; x < 16; x++) pairs[3 * PANEL_WIDTH + x] = 0x70;
    pairs[5 * PANEL_WIDTH + 40] = 0xf0;
    pairs[6 * PANEL_WIDTH + 41] = 0x0f;
    pairs[7 * PANEL_WIDTH + 42] = 0xf0;
    assert(find_moving_tiles(tiles, pairs) == 0);
    pairs[8 * PANEL_WIDTH + 43] = ANTIGHOST_PAIR;
    for (int x = 0; x < 4; x++) pairs[800 * PANEL_WIDTH + 1644 + x] = 0xf0;
    assert(find_moving_tiles(tiles, pairs) == 2);
    for (int i = 0; i < TILES; i++) assert(tiles[i] == (i == 2 || i == 50 * TILES_ACROSS + 102));
    free(tiles);
    free(pairs);
}

static void held_pixels_keep_their_first_level(void) {
    uint16_t *pairs = unchanged_pairs();
    uint8_t *held = malloc(PANEL_PIXELS);
    memset(held, NO_LEVEL, PANEL_PIXELS);
    uint8_t *tiles = calloc(TILES, 1);
    tiles[1] = 1;
    pairs[3 * PANEL_WIDTH + 5] = 0x70;
    pairs[3 * PANEL_WIDTH + 20] = 0x9f;
    pairs[4 * PANEL_WIDTH + 6] = ANTIGHOST_PAIR;
    hold_still_pixels(held, pairs, tiles);
    pairs[3 * PANEL_WIDTH + 5] = 0x0f;
    hold_still_pixels(held, pairs, tiles);
    for (int i = 0; i < PANEL_PIXELS; i++) {
        uint8_t expected = i == 3 * PANEL_WIDTH + 5 ? 7 : i == 4 * PANEL_WIDTH + 6 ? 15 : NO_LEVEL;
        assert(held[i] == expected);
    }
    free(tiles);
    free(held);
    free(pairs);
}

static void held_pixels_whose_goal_changed_are_marked(void) {
    uint8_t *held = malloc(PANEL_PIXELS);
    memset(held, NO_LEVEL, PANEL_PIXELS);
    uint8_t *goal = calloc(PANEL_PIXELS, 1);
    uint8_t *pixels = calloc(PANEL_PIXELS, 1);
    held[10] = 7, goal[10] = 7;
    held[11] = 7, goal[11] = 15;
    held[12] = 3, goal[12] = 15, pixels[12] = 1;
    goal[13] = 9;
    assert(mark_held_but_changed(pixels, held, goal) == 1);
    for (int i = 0; i < PANEL_PIXELS; i++) assert(pixels[i] == (i == 11 || i == 12));
    free(pixels);
    free(goal);
    free(held);
}

static void frame_keeps_codes_in_moving_tiles_only(void) {
    uint8_t *frame = malloc(FRAME_BYTES);
    memset(frame, 0xff, FRAME_BYTES);
    uint8_t *tiles = calloc(TILES, 1);
    tiles[1 * TILES_ACROSS + 2] = 1;
    mask_frame_to_tiles(frame, tiles);
    for (int y = 0; y < PANEL_HEIGHT; y++)
        for (int x = 0; x < PANEL_WIDTH; x++) {
            bool kept = x >= 32 && x < 48 && y >= 16 && y < 32;
            assert(code_at(frame, x, y) == (kept ? 3 : 0));
        }
    for (size_t i = 0; i < (size_t)FRAME_BLANK_ROWS * FRAME_ROW_BYTES; i++) assert(frame[i] == 0xff);
    free(tiles);
    free(frame);
}

static void only_pixels_in_moving_tiles_are_marked(void) {
    uint16_t *pairs = unchanged_pairs();
    uint8_t *pixels = calloc(PANEL_PIXELS, 1);
    uint8_t *levels = no_levels();
    uint8_t *tiles = calloc(TILES, 1);
    tiles[0] = 1;
    pairs[3 * PANEL_WIDTH + 5] = 0x70;
    pairs[3 * PANEL_WIDTH + 16] = 0x70;
    assert(mark_driven(pixels, levels, pairs, tiles) == 1);
    assert(pixels[3 * PANEL_WIDTH + 5] && !pixels[3 * PANEL_WIDTH + 16]);
    assert(levels[3 * PANEL_WIDTH + 5] == 0 && levels[3 * PANEL_WIDTH + 16] == NO_LEVEL);
    free(tiles);
    free(levels);
    free(pixels);
    free(pairs);
}

static void changing_pixels_are_marked_unless_held(void) {
    uint8_t *drawn = calloc(PANEL_PIXELS, 1);
    uint8_t *goal = calloc(PANEL_PIXELS, 1);
    uint8_t *held = malloc(PANEL_PIXELS);
    memset(held, NO_LEVEL, PANEL_PIXELS);
    uint8_t *pixels = calloc(PANEL_PIXELS, 1);
    drawn[10] = 15, goal[10] = 0;
    drawn[11] = 7, goal[11] = 0, held[11] = 7;
    drawn[12] = 0, goal[12] = 15, pixels[12] = 1;
    drawn[13] = 9, goal[13] = 9;
    assert(mark_changing(pixels, drawn, goal, held) == 1);
    for (int i = 0; i < PANEL_PIXELS; i++) assert(pixels[i] == (i == 10 || i == 12));
    free(pixels);
    free(held);
    free(goal);
    free(drawn);
}

static void driven_pixels_keep_the_level_speed_left_last(void) {
    uint16_t *pairs = unchanged_pairs();
    uint8_t *pixels = calloc(PANEL_PIXELS, 1);
    uint8_t *levels = no_levels();
    pairs[40] = 0xf0;
    pairs[41] = ANTIGHOST_PAIR;
    mark_driven(pixels, levels, pairs, NULL);
    assert(levels[40] == 0 && levels[41] == 15 && levels[42] == NO_LEVEL);
    pairs[40] = 0x0f;
    assert(mark_driven(pixels, levels, pairs, NULL) == 0);
    assert(levels[40] == 15);
    free(levels);
    free(pixels);
    free(pairs);
}

static void soft_clean_only_pushes_toward_black_or_white(void) {
    assert(soft_clean_pair(15, 15) == 0x0f);
    assert(soft_clean_pair(7, 15) == 0x0f);
    assert(soft_clean_pair(0, 0) == 0xf0);
    assert(soft_clean_pair(9, 0) == 0xf0);
    assert(soft_clean_pair(15, 7) == 0xf7);
    assert(soft_clean_pair(0, 7) == 0x07);
    assert(soft_clean_pair(7, 7) == 0x77);
}

static void soft_clean_starts_gray_from_what_the_panel_shows(void) {
    uint8_t *kept = calloc(PANEL_PIXELS, 1);
    uint8_t *driven = no_levels(), *held = no_levels();
    uint8_t *drawn = calloc(PANEL_PIXELS, 1), *goal = calloc(PANEL_PIXELS, 1);
    uint16_t *pairs = calloc(PANEL_PIXELS, sizeof *pairs);
    for (int i = 0; i < 4; i++) kept[i] = 1, goal[i] = 7;
    driven[0] = 15, held[0] = 0, drawn[0] = 0;
    held[1] = 15, drawn[1] = 0;
    drawn[2] = 0;
    goal[3] = 15;
    goal[4] = 7, drawn[4] = 15;
    plan_soft_clean(pairs, kept, driven, held, drawn, goal);
    assert(pairs[0] == 0xf7 && pairs[1] == 0xf7 && pairs[2] == 0x07 && pairs[3] == 0x0f);
    assert(pairs[4] == 0);
    free(pairs);
    free(goal);
    free(drawn);
    free(held);
    free(driven);
    free(kept);
}

static void soft_clean_frame_draws_kept_pixels_only(void) {
    enum { STRIDE = 4, FRAMES = 3 };
    uint8_t table[1 + 257 * STRIDE] = {FRAMES};
    const uint8_t white_push[FRAMES] = {0, 2, 2}, gray[FRAMES] = {1, 2, 1};
    memcpy(&table[1 + 0x0f * STRIDE], white_push, FRAMES);
    memcpy(&table[1 + 0xf7 * STRIDE], gray, FRAMES);
    struct waveform wave = {.table = table, .pair_stride = STRIDE, .frames = FRAMES};
    uint16_t *pairs = calloc(PANEL_PIXELS, sizeof *pairs);
    uint8_t *kept = calloc(PANEL_PIXELS, 1);
    uint8_t *frame = malloc(FRAME_BYTES);
    size_t white = 5 * PANEL_WIDTH + 9, gray_pixel = 800 * PANEL_WIDTH + 1647, dropped = 5 * PANEL_WIDTH + 10;
    pairs[white] = 0x0f, kept[white] = 1;
    pairs[gray_pixel] = 0xf7, kept[gray_pixel] = 1;
    pairs[dropped] = 0xf7;
    for (int k = 0; k <= FRAMES; k++) {
        memset(frame, 0xff, FRAME_BYTES);
        draw_soft_clean_frame(frame, pairs, kept, &wave, k);
        for (int y = 0; y < PANEL_HEIGHT; y++)
            for (int x = 0; x < PANEL_WIDTH; x++) {
                size_t i = (size_t)y * PANEL_WIDTH + x;
                uint8_t expected = k == FRAMES ? 0 : i == white ? white_push[k] : i == gray_pixel ? gray[k] : 0;
                assert(code_at(frame, x, y) == expected);
            }
        for (size_t i = 0; i < (size_t)FRAME_BLANK_ROWS * FRAME_ROW_BYTES; i++) assert(frame[i] == 0xff);
        assert(frame[(size_t)FRAME_BLANK_ROWS * FRAME_ROW_BYTES + 1] == 0xff);
    }
    free(frame);
    free(kept);
    free(pairs);
}

int main(void) {
    screen_rect_maps_to_rotated_panel();
    only_rects_on_the_screen_fit();
    union_covers_both_rects();
    mask_keeps_codes_inside_only();
    mask_clips_rect_to_panel();
    driven_pixels_are_marked_once();
    tiles_move_with_several_black_or_white_changes();
    held_pixels_keep_their_first_level();
    held_pixels_whose_goal_changed_are_marked();
    changing_pixels_are_marked_unless_held();
    frame_keeps_codes_in_moving_tiles_only();
    only_pixels_in_moving_tiles_are_marked();
    mask_also_keeps_marked_pixels();
    union_with_empty_keeps_the_other();
    driven_pixels_keep_the_level_speed_left_last();
    soft_clean_only_pushes_toward_black_or_white();
    soft_clean_starts_gray_from_what_the_panel_shows();
    soft_clean_frame_draws_kept_pixels_only();
    puts("clean_mask_test: ok");
    return 0;
}
