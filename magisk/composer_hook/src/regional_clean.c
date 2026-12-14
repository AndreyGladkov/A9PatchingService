#include "regional_clean.h"

#include <stdlib.h>
#include <string.h>

struct waveform waveform_at_temperature(const uint8_t *mode_tables, int pair_stride, int pairs,
                                        int temperature_index) {
    const uint8_t *table = mode_tables + (size_t)temperature_index * pair_stride * pairs;
    return (struct waveform){.table = table, .pair_stride = pair_stride, .frames = table[0]};
}

void pack_frame_pixels(uint8_t *frame, int x, int y, int count, const uint8_t *codes) {
    uint8_t *row = frame + (size_t)(y + FRAME_BLANK_ROWS) * FRAME_ROW_BYTES;
    for (int i = 0; i < count; i++) {
        int px = x + i;
        uint8_t *byte = row + (px / 4) * 4;
        int shift = 6 - 2 * (px % 4);
        *byte = (uint8_t)((*byte & ~(3 << shift)) | (codes[i] << shift));
    }
}

bool regional_clean_init(struct regional_clean *rc, int idle_frames_before_clean) {
    memset(rc, 0, sizeof *rc);
    rc->idle_frames_before_clean = idle_frames_before_clean;
    rc->wave_pairs = malloc(PANEL_PIXELS * sizeof *rc->wave_pairs);
    return rc->wave_pairs != NULL;
}

static size_t block_origin(int block) {
    return (size_t)(block / BLOCKS_X) * BLOCK_SIZE * PANEL_WIDTH + (block % BLOCKS_X) * BLOCK_SIZE;
}

static uint8_t panel_level(uint16_t pair) {
    return pair == ANTIGHOST_PAIR ? 15 : (uint8_t)(pair >> 4);
}

static void keep_block_as_drawn(const struct update_input *in, int block) {
    size_t p = block_origin(block);
    for (int row = 0; row < BLOCK_SIZE; row++, p += PANEL_WIDTH)
        for (int col = 0; col < BLOCK_SIZE; col++) {
            uint16_t pair = in->pairs[p + col];
            uint8_t level = panel_level(pair);
            uint16_t no_change = (uint16_t)(level << 4 | level);
            if (pair != no_change) in->pairs[p + col] = no_change;
            if (in->drawn[p + col] != level) in->drawn[p + col] = level;
        }
}

static bool is_gray(uint8_t level) {
    return level != 0 && level != 15;
}

static uint16_t speed_pair(uint8_t from, uint8_t to) {
    if (from != to && is_gray(from) && !is_gray(to)) from = 15 - to;
    return (uint16_t)(from << 4 | to);
}

static void mark_driven_blocks(const uint16_t *pairs, bool *driven) {
    const uint64_t level_differs = 0x000f000f000f000fULL, antighost = 0x0100010001000100ULL;
    memset(driven, 0, BLOCKS * sizeof *driven);
    for (int y = 0; y < PANEL_HEIGHT; y++) {
        const uint16_t *row = pairs + (size_t)y * PANEL_WIDTH;
        bool *row_blocks = driven + (y / BLOCK_SIZE) * BLOCKS_X;
        for (int bx = 0; bx < BLOCKS_X; bx++) {
            uint64_t left, right;
            memcpy(&left, row + bx * BLOCK_SIZE, sizeof left);
            memcpy(&right, row + bx * BLOCK_SIZE + 4, sizeof right);
            uint64_t differs = ((left ^ (left >> 4)) | (right ^ (right >> 4))) & level_differs;
            if (differs || ((left | right) & antighost)) row_blocks[bx] = true;
        }
    }
}

static bool let_speed_leave_gray(const struct update_input *in, int block) {
    bool fixed = false;
    size_t p = block_origin(block);
    for (int row = 0; row < BLOCK_SIZE; row++, p += PANEL_WIDTH)
        for (int col = 0; col < BLOCK_SIZE; col++) {
            uint16_t pair = in->pairs[p + col];
            if (pair == ANTIGHOST_PAIR) continue;
            uint16_t driven = speed_pair(pair >> 4, pair & 0xf);
            if (driven == pair) continue;
            in->pairs[p + col] = driven;
            fixed = true;
        }
    return fixed;
}

static void start_wave(struct regional_clean *rc, int block, enum wave_kind kind,
                       enum block_state after) {
    rc->state[block] = BLOCK_DRIVING;
    rc->wave[block] = kind;
    rc->block_wave[block] = rc->last.waves[kind];
    rc->frame[block] = 0;
    rc->state_after_wave[block] = after;
    rc->driving++;
}

static uint16_t wave_pair(uint8_t from, uint8_t to, enum wave_kind kind, bool antighost_white) {
    if (kind == WAVE_CATCH_UP) return speed_pair(from, to);
    if (antighost_white && from == 15 && to == 15) return ANTIGHOST_PAIR;
    return (uint16_t)(from << 4 | to);
}

static void start_from_drawn(struct regional_clean *rc, int block, const uint8_t *goal,
                             enum wave_kind kind, enum block_state after) {
    uint8_t *drawn = rc->last.drawn;
    size_t p = block_origin(block);
    for (int row = 0; row < BLOCK_SIZE; row++, p += PANEL_WIDTH)
        for (int col = 0; col < BLOCK_SIZE; col++) {
            uint8_t from = drawn[p + col], to = goal[p + col];
            rc->wave_pairs[p + col] =
                wave_pair(from, to, kind, rc->last.antighost_white);
            drawn[p + col] = to;
        }
    start_wave(rc, block, kind, after);
}

struct update_summary regional_clean_begin_update(struct regional_clean *rc,
                                                  const struct update_input *in) {
    struct update_summary summary = {0};
    rc->last = *in;
    rc->idle_frames = 0;
    bool driven[BLOCKS];
    mark_driven_blocks(in->pairs, driven);
    rc->dirty = 0;
    for (int b = 0; b < BLOCKS; b++) {
        summary.changed += driven[b];
        if (rc->state[b] == BLOCK_DRIVING) {
            if (!driven[b]) continue;
            summary.stale += !rc->stale[b];
            rc->stale[b] = true;
            keep_block_as_drawn(in, b);
        } else if (in->active && driven[b]) {
            rc->state[b] = BLOCK_MOVING;
            summary.from_gray += let_speed_leave_gray(in, b);
        }
        rc->dirty += rc->state[b] == BLOCK_MOVING;
    }
    summary.driving = rc->driving;
    return summary;
}

static void finish_wave(struct regional_clean *rc, int block) {
    rc->driving--;
    if (!rc->stale[block]) {
        rc->state[block] = rc->state_after_wave[block];
        return;
    }
    rc->stale[block] = false;
    if (rc->last.active)
        start_from_drawn(rc, block, rc->last.levels, WAVE_CATCH_UP, BLOCK_MOVING);
    else
        start_from_drawn(rc, block, rc->last.levels, WAVE_CLEAN, BLOCK_UNTRACKED);
}

void regional_clean_draw(struct regional_clean *rc, uint8_t *frame) {
    for (int b = 0; b < BLOCKS; b++) {
        if (rc->state[b] != BLOCK_DRIVING) continue;
        const struct waveform *wave = &rc->block_wave[b];
        int k = rc->frame[b];
        size_t p = block_origin(b);
        int x = (b % BLOCKS_X) * BLOCK_SIZE, y = (b / BLOCKS_X) * BLOCK_SIZE;
        for (int row = 0; row < BLOCK_SIZE; row++, p += PANEL_WIDTH) {
            uint8_t codes[BLOCK_SIZE];
            for (int col = 0; col < BLOCK_SIZE; col++)
                codes[col] = k < wave->frames ? waveform_code(wave, rc->wave_pairs[p + col], k) : 0;
            pack_frame_pixels(frame, x, y + row, BLOCK_SIZE, codes);
        }
        if (++rc->frame[b] >= wave->frames) finish_wave(rc, b);
    }
}

static bool catching_up(const struct regional_clean *rc) {
    for (int b = 0; b < BLOCKS; b++)
        if (rc->state[b] == BLOCK_DRIVING && rc->wave[b] == WAVE_CATCH_UP) return true;
    return false;
}

bool regional_clean_waiting_for_idle(const struct regional_clean *rc) {
    return !rc->last.active && rc->dirty > 0 && rc->idle_frames < rc->idle_frames_before_clean &&
           !catching_up(rc);
}

int regional_clean_idle_frame(struct regional_clean *rc) {
    if (!regional_clean_waiting_for_idle(rc) || ++rc->idle_frames < rc->idle_frames_before_clean)
        return 0;
    int started = 0;
    for (int b = 0; b < BLOCKS; b++) {
        if (rc->state[b] != BLOCK_MOVING) continue;
        start_from_drawn(rc, b, rc->last.drawn, WAVE_CLEAN, BLOCK_UNTRACKED);
        started++;
    }
    rc->dirty = 0;
    return started;
}
