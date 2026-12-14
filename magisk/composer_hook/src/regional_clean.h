#pragma once

#include <stdbool.h>
#include <stdint.h>

enum {
    PANEL_WIDTH = 1648,
    PANEL_HEIGHT = 824,
    PANEL_PIXELS = PANEL_WIDTH * PANEL_HEIGHT,
    BLOCK_SIZE = 8,
    BLOCKS_X = PANEL_WIDTH / BLOCK_SIZE,
    BLOCKS_Y = PANEL_HEIGHT / BLOCK_SIZE,
    BLOCKS = BLOCKS_X * BLOCKS_Y,
    FRAME_ROW_BYTES = 0x700,
    FRAME_BLANK_ROWS = 5,
    FRAME_BYTES = (PANEL_HEIGHT + FRAME_BLANK_ROWS) * FRAME_ROW_BYTES,
    ANTIGHOST_PAIR = 0x100,
};

struct waveform {
    const uint8_t *table;
    int pair_stride;
    int frames;
};

struct waveform waveform_at_temperature(const uint8_t *mode_tables, int pair_stride, int pairs,
                                        int temperature_index);

static inline uint8_t waveform_code(const struct waveform *w, uint16_t pair, int frame) {
    return w->table[1 + pair * w->pair_stride + frame];
}

void pack_frame_pixels(uint8_t *frame, int x, int y, int count, const uint8_t *codes);

enum wave_kind {
    WAVE_CLEAN,
    WAVE_CATCH_UP,
    WAVE_KINDS,
};

enum block_state { BLOCK_UNTRACKED, BLOCK_MOVING, BLOCK_DRIVING };

struct update_input {
    const uint8_t *levels;
    uint16_t *pairs;
    uint8_t *drawn;
    bool active;
    bool antighost_white;
    struct waveform waves[WAVE_KINDS];
};

struct regional_clean {
    uint16_t *wave_pairs;
    struct update_input last;
    int idle_frames_before_clean;
    int idle_frames;
    uint8_t state[BLOCKS];
    uint8_t wave[BLOCKS];
    struct waveform block_wave[BLOCKS];
    uint8_t frame[BLOCKS];
    uint8_t state_after_wave[BLOCKS];
    bool stale[BLOCKS];
    int driving;
    int dirty;
};

struct update_summary {
    int changed;
    int from_gray;
    int stale;
    int driving;
};

bool regional_clean_init(struct regional_clean *rc, int idle_frames_before_clean);

struct update_summary regional_clean_begin_update(struct regional_clean *rc,
                                                  const struct update_input *in);

void regional_clean_draw(struct regional_clean *rc, uint8_t *frame);

bool regional_clean_waiting_for_idle(const struct regional_clean *rc);

int regional_clean_idle_frame(struct regional_clean *rc);

static inline bool regional_clean_pending(const struct regional_clean *rc) {
    return rc->driving > 0;
}

static inline bool regional_clean_dirty(const struct regional_clean *rc) {
    return rc->dirty > 0;
}
