#include "clean_mask.h"

#include <stddef.h>
#include <string.h>

enum { PIXELS_PER_WORD = 4, FRAME_WORD_BYTES = 4, DATA_WORDS = PANEL_WIDTH / PIXELS_PER_WORD };

/*
 * The composer turns the portrait screen a quarter turn into the landscape panel: a screen row is
 * a panel column, and the screen's left edge is the panel's bottom. Same mapping as
 * a9e_rect_from_fb in the hisense-a9 kernel driver, which matches the stock composer.
 */
bool screen_rect_fits(int x, int y, int width, int height) {
    return x >= 0 && y >= 0 && width > 0 && height > 0 && width <= SCREEN_WIDTH - x && height <= SCREEN_HEIGHT - y;
}

struct panel_rect panel_rect_from_screen(int x, int y, int width, int height) {
    return (struct panel_rect){.x = y, .y = SCREEN_WIDTH - x - width, .width = height, .height = width};
}

static int min(int a, int b) {
    return a < b ? a : b;
}

static int max(int a, int b) {
    return a > b ? a : b;
}

bool panel_rect_empty(struct panel_rect r) {
    return r.width <= 0 || r.height <= 0;
}

struct panel_rect panel_rect_union(struct panel_rect a, struct panel_rect b) {
    if (panel_rect_empty(a)) return b;
    if (panel_rect_empty(b)) return a;
    int x1 = min(a.x, b.x), y1 = min(a.y, b.y);
    int x2 = max(a.x + a.width, b.x + b.width), y2 = max(a.y + a.height, b.y + b.height);
    return (struct panel_rect){.x = x1, .y = y1, .width = x2 - x1, .height = y2 - y1};
}

static uint8_t kept_codes(int word, int x1, int x2) {
    uint8_t bits = 0;
    for (int i = 0; i < PIXELS_PER_WORD; i++) {
        int x = word * PIXELS_PER_WORD + i;
        if (x >= x1 && x < x2) bits |= (uint8_t)(3 << (6 - 2 * i));
    }
    return bits;
}

static uint8_t kept_pixels(const uint8_t *pixels) {
    uint8_t bits = 0;
    for (int i = 0; i < PIXELS_PER_WORD; i++)
        if (pixels[i]) bits |= (uint8_t)(3 << (6 - 2 * i));
    return bits;
}

void mask_frame_outside(uint8_t *frame, struct panel_rect keep, const uint8_t *also_keep) {
    int x1 = max(keep.x, 0), x2 = min(keep.x + keep.width, PANEL_WIDTH);
    int y1 = max(keep.y, 0), y2 = min(keep.y + keep.height, PANEL_HEIGHT);
    uint8_t row_mask[DATA_WORDS];
    for (int w = 0; w < DATA_WORDS; w++) row_mask[w] = kept_codes(w, x1, x2);
    for (int y = 0; y < PANEL_HEIGHT; y++) {
        uint8_t *row = frame + (size_t)(y + FRAME_BLANK_ROWS) * FRAME_ROW_BYTES;
        const uint8_t *row_pixels = also_keep ? also_keep + (size_t)y * PANEL_WIDTH : NULL;
        bool inside = y >= y1 && y < y2;
        for (int w = 0; w < DATA_WORDS; w++) {
            uint8_t kept = inside ? row_mask[w] : 0;
            if (row_pixels) kept |= kept_pixels(row_pixels + w * PIXELS_PER_WORD);
            row[w * FRAME_WORD_BYTES] &= kept;
        }
    }
}

static bool drives(uint16_t pair) {
    return pair == ANTIGHOST_PAIR || (pair >> 4) != (pair & 0xf);
}

static bool moves(uint16_t pair) {
    int from = pair >> 4;
    return pair == ANTIGHOST_PAIR || ((from == 0 || from == 15) && from != (pair & 0xf));
}

static int tile_of(int x, int y) {
    return y / TILE_SIZE * TILES_ACROSS + x / TILE_SIZE;
}

int find_moving_tiles(uint8_t *tiles, const uint16_t *pairs) {
    uint16_t moved[TILES] = {0};
    for (int y = 0; y < PANEL_HEIGHT; y++)
        for (int x = 0; x < PANEL_WIDTH; x++)
            if (moves(pairs[(size_t)y * PANEL_WIDTH + x])) moved[tile_of(x, y)]++;
    int moving = 0;
    for (int i = 0; i < TILES; i++) {
        tiles[i] = moved[i] >= MOVING_TILE_MIN_PIXELS;
        moving += tiles[i];
    }
    return moving;
}

void mask_frame_to_tiles(uint8_t *frame, const uint8_t *tiles) {
    for (int y = 0; y < PANEL_HEIGHT; y++) {
        uint8_t *row = frame + (size_t)(y + FRAME_BLANK_ROWS) * FRAME_ROW_BYTES;
        const uint8_t *row_tiles = tiles + y / TILE_SIZE * TILES_ACROSS;
        for (int w = 0; w < DATA_WORDS; w++)
            if (!row_tiles[w * PIXELS_PER_WORD / TILE_SIZE]) row[w * FRAME_WORD_BYTES] = 0;
    }
}

static uint8_t level_after(uint16_t pair) {
    return pair == ANTIGHOST_PAIR ? 15 : (uint8_t)(pair & 0xf);
}

static uint8_t level_before(uint16_t pair) {
    return pair == ANTIGHOST_PAIR ? 15 : (uint8_t)(pair >> 4);
}

int mark_driven(uint8_t *pixels, uint8_t *driven_levels, const uint16_t *pairs, const uint8_t *tiles) {
    int marked = 0;
    for (int y = 0; y < PANEL_HEIGHT; y++)
        for (int x = 0; x < PANEL_WIDTH; x++) {
            size_t i = (size_t)y * PANEL_WIDTH + x;
            if (!drives(pairs[i]) || (tiles && !tiles[tile_of(x, y)])) continue;
            driven_levels[i] = level_after(pairs[i]);
            if (!pixels[i]) pixels[i] = 1, marked++;
        }
    return marked;
}

void hold_still_pixels(uint8_t *held_levels, const uint16_t *pairs, const uint8_t *tiles) {
    for (int y = 0; y < PANEL_HEIGHT; y++)
        for (int x = 0; x < PANEL_WIDTH; x++) {
            size_t i = (size_t)y * PANEL_WIDTH + x;
            if (held_levels[i] != NO_LEVEL || tiles[tile_of(x, y)] || !drives(pairs[i])) continue;
            held_levels[i] = level_before(pairs[i]);
        }
}

int mark_held_but_changed(uint8_t *pixels, const uint8_t *held_levels, const uint8_t *goal_levels) {
    int marked = 0;
    for (int i = 0; i < PANEL_PIXELS; i++)
        if (held_levels[i] != NO_LEVEL && !pixels[i] && held_levels[i] != goal_levels[i]) pixels[i] = 1, marked++;
    return marked;
}

int mark_changing(uint8_t *pixels, const uint8_t *drawn_levels, const uint8_t *goal_levels, const uint8_t *held_levels) {
    int marked = 0;
    for (int i = 0; i < PANEL_PIXELS; i++)
        if (!pixels[i] && held_levels[i] == NO_LEVEL && drawn_levels[i] != goal_levels[i]) pixels[i] = 1, marked++;
    return marked;
}

uint16_t soft_clean_pair(uint8_t from, uint8_t goal) {
    if (goal == 15) return 0x0f;
    if (goal == 0) return 0xf0;
    return (uint16_t)(from << 4 | goal);
}

void plan_soft_clean(uint16_t *pairs, const uint8_t *kept, const uint8_t *driven_levels,
                     const uint8_t *held_levels, const uint8_t *drawn_levels, const uint8_t *goal_levels) {
    for (int i = 0; i < PANEL_PIXELS; i++) {
        if (!kept[i]) continue;
        uint8_t from = driven_levels[i] != NO_LEVEL ? driven_levels[i]
                     : held_levels[i] != NO_LEVEL  ? held_levels[i]
                                                   : drawn_levels[i];
        pairs[i] = soft_clean_pair(from, goal_levels[i]);
    }
}

void draw_soft_clean_frame(uint8_t *frame, const uint16_t *pairs, const uint8_t *kept,
                           const struct waveform *wave, int frame_index) {
    bool in_wave = frame_index < wave->frames;
    for (int y = 0; y < PANEL_HEIGHT; y++) {
        uint8_t *row = frame + (size_t)(y + FRAME_BLANK_ROWS) * FRAME_ROW_BYTES;
        size_t first = (size_t)y * PANEL_WIDTH;
        for (int w = 0; w < DATA_WORDS; w++) {
            uint8_t codes = 0;
            for (int p = 0; p < PIXELS_PER_WORD; p++) {
                size_t i = first + (size_t)w * PIXELS_PER_WORD + p;
                if (in_wave && kept[i])
                    codes |= (uint8_t)(waveform_code(wave, pairs[i], frame_index) << (6 - 2 * p));
            }
            row[w * FRAME_WORD_BYTES] = codes;
        }
    }
}
