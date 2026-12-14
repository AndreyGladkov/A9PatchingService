#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "regional_clean.h"

enum {
    SCREEN_WIDTH = PANEL_HEIGHT,
    SCREEN_HEIGHT = PANEL_WIDTH,
    TILE_SIZE = 16,
    TILES_ACROSS = (PANEL_WIDTH + TILE_SIZE - 1) / TILE_SIZE,
    TILES_DOWN = (PANEL_HEIGHT + TILE_SIZE - 1) / TILE_SIZE,
    TILES = TILES_ACROSS * TILES_DOWN,
    MOVING_TILE_MIN_PIXELS = 4,
    NO_LEVEL = 0xff,
};

struct panel_rect {
    int x, y, width, height;
};

bool screen_rect_fits(int x, int y, int width, int height);

struct panel_rect panel_rect_from_screen(int x, int y, int width, int height);

struct panel_rect panel_rect_union(struct panel_rect a, struct panel_rect b);

void mask_frame_outside(uint8_t *frame, struct panel_rect keep, const uint8_t *also_keep);

bool panel_rect_empty(struct panel_rect r);

/*
 * Speed draws only black and white, so its first update turns every gray pixel on screen black or
 * white, still content included, and Speed also flips a few lone pixels of still content. A tile
 * moves when several pixels that were black or white changed in it.
 */
int find_moving_tiles(uint8_t *tiles, const uint16_t *pairs);

void mask_frame_to_tiles(uint8_t *frame, const uint8_t *tiles);

int mark_driven(uint8_t *pixels, uint8_t *driven_levels, const uint16_t *pairs, const uint8_t *tiles);

void hold_still_pixels(uint8_t *held_levels, const uint16_t *pairs, const uint8_t *tiles);

int mark_held_but_changed(uint8_t *pixels, const uint8_t *held_levels, const uint8_t *goal_levels);

int mark_changing(uint8_t *pixels, const uint8_t *drawn_levels, const uint8_t *goal_levels, const uint8_t *held_levels);

/*
 * A pixel whose goal is black or white gets only the vendor's push toward that level (its
 * white-to-black or black-to-white transition), so the white background never passes through black
 * as it does in the full clear. A gray goal is drawn from the level the panel shows.
 */
uint16_t soft_clean_pair(uint8_t from, uint8_t goal);

void plan_soft_clean(uint16_t *pairs, const uint8_t *kept, const uint8_t *driven_levels,
                     const uint8_t *held_levels, const uint8_t *drawn_levels, const uint8_t *goal_levels);

void draw_soft_clean_frame(uint8_t *frame, const uint16_t *pairs, const uint8_t *kept,
                           const struct waveform *wave, int frame_index);
