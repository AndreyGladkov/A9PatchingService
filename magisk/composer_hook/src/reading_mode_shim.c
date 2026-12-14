#include <android/log.h>
#include <errno.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <sys/auxv.h>
#include <sys/system_properties.h>
#include <time.h>

#include "clean_mask.h"
#include "clear_shadow.h"
#include "hook_install.h"
#include "regional_clean.h"

#define TAG "a9_regional"
#define CLEAR_SHADOW_PROPERTY "vendor.display.a9_clear_shadow"
#define CLEAN_RECT_PROPERTY "vendor.display.a9_clean_rect"

enum composer_global {
    COMPOSER_PHDR_VADDR = 0x40,
    GL16_TABLES = 0x2b793,
    GC16_TABLES = 0x8895f,
    SPEED_TABLES = 0x1313df,
    BLANK_FRAME_POINTER = 0x35d4a8,
    FRAME_INDEX = 0x4c7fbc,
    TRANSITION_POINTER = 0x4c86c8,
    TEMPERATURE_INDEX = 0x4c86d8,
    CLEAR_GHOSTING = 0x1a1930,
};

enum hwc_display_field {
    TRANSITION = 0x19e7418,
    NEW_FRAME_PENDING = 0x6b9,
    EXIT_REQUESTED = 0x6bf,
    IDLE_REQUESTED = 0x6c2,
    RAW_FRAME = 0x698,
    DRAWN_FRAME = 0x7d0,
    PAIR_BUFFER = 0x7d8,
    NEW_LEVELS = 0x7e8,
    DISPLAY_MODE = 0x7fc,
    CLEAR_LATCH = 0x6dc,
    CLEAR_GUARD_FIRST = 0x6bb,
    CLEAR_GUARD_SECOND = 0x6c7,
};

enum { CLEAR_GHOSTING_VTABLE_SLOT = 0x390, CLEAR_CALL_WAIT_US = 20000 };

enum display_mode_bits {
    MODE_NUMBER = 0xff,
    MODE_SPEED = 9,
    FLAG_REGIONAL_CLEAN = 0x1000,
    FLAG_CLEAN_WITH_GL16 = 0x2000,
    FLAG_HOLD_STILL_TILES = 0x4000,
};

enum {
    GC16_GL16_PAIR_STRIDE = 0x6a,
    SPEED_PAIR_STRIDE = 0x1e,
    WAVEFORM_PAIRS = 257,
    IDLE_FRAMES_BEFORE_CLEAN = 12,
};

enum reading_app {
    NO_READING_APP = 0,
    CLEAR_SHADOW_APP = 1,
};

enum { CLEAR_SHADOW_TIMINGS_LOGGED = 8 };

static uint8_t *composer;
static lookup_table_fn original_lookup_table;
static struct regional_clean rc;
static bool rc_ready;
static bool drawing_after_vendor_update;
static bool clean_with_gl16;

static pthread_mutex_t mask_lock = PTHREAD_MUTEX_INITIALIZER;
static struct panel_rect requested_mask;
static bool requested_speed_pixels;
static bool requested_soft;
static bool mask_requested;
static pthread_cond_t clear_called = PTHREAD_COND_INITIALIZER;
static bool calling_clear;
static bool serving_cleans;
static struct panel_rect mask;
static bool mask_keeps_speed_pixels;
static bool masking_in_speed;
static bool masking;
static int masked_frames;
static uint8_t speed_pixels[PANEL_PIXELS];
static uint8_t driven_levels[PANEL_PIXELS];
static uint16_t soft_pairs[PANEL_PIXELS];
static struct waveform soft_wave;
static bool soft_cleaning;
static int soft_frame;
static bool soft_after_vendor;
static uint8_t kept_pixels[PANEL_PIXELS];
static int changing_pixels;
static uint8_t drawn_before_update[PANEL_PIXELS];
static bool drawn_known;
static uint8_t moving_tiles[TILES];
static uint8_t held_levels[PANEL_PIXELS];
static bool holding_any;
static int held_but_changed;
static bool holding_still_tiles;
static int speed_pixel_count;
static bool speed_drew;

#define FIELD(base, offset, type) (*(type *)((base) + (offset)))

static uint8_t *hwc_display(void) {
    return FIELD(composer, TRANSITION_POINTER, uint8_t *) - TRANSITION;
}

static bool vendor_needs_thread(const uint8_t *display) {
    return FIELD(display, NEW_FRAME_PENDING, uint8_t) || FIELD(display, IDLE_REQUESTED, uint8_t) ||
           FIELD(display, EXIT_REQUESTED, uint8_t);
}

static struct waveform waveform_for(int tables, int pair_stride) {
    return waveform_at_temperature(composer + tables, pair_stride, WAVEFORM_PAIRS,
                                   FIELD(composer, TEMPERATURE_INDEX, uint8_t));
}

static struct update_input update_input_for(uint8_t *display) {
    uint32_t mode = FIELD(display, DISPLAY_MODE, uint32_t);
    bool active = (mode & MODE_NUMBER) == MODE_SPEED && (mode & FLAG_REGIONAL_CLEAN);
    if (active) clean_with_gl16 = mode & FLAG_CLEAN_WITH_GL16;
    bool gl16 = clean_with_gl16;
    return (struct update_input){
        .levels = FIELD(display, NEW_LEVELS, uint8_t *),
        .pairs = FIELD(display, PAIR_BUFFER, uint16_t *),
        .drawn = FIELD(display, DRAWN_FRAME, uint8_t *),
        .active = active,
        .antighost_white = gl16,
        .waves = {
            [WAVE_CLEAN] = waveform_for(gl16 ? GL16_TABLES : GC16_TABLES, GC16_GL16_PAIR_STRIDE),
            [WAVE_CATCH_UP] = waveform_for(SPEED_TABLES, SPEED_PAIR_STRIDE),
        },
    };
}

static long elapsed_us(const struct timespec *since) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (now.tv_sec - since->tv_sec) * 1000000L + (now.tv_nsec - since->tv_nsec) / 1000;
}

static void begin_update(uint8_t *display) {
    struct timespec start;
    clock_gettime(CLOCK_MONOTONIC, &start);
    struct update_input in = update_input_for(display);
    struct update_summary s = regional_clean_begin_update(&rc, &in);
    long us = elapsed_us(&start);
    if (in.active || s.driving || rc.dirty)
        __android_log_print(ANDROID_LOG_INFO, TAG,
                            "update: mode=0x%x changed=%d from_gray=%d stale=%d dirty=%d "
                            "driving=%d us=%ld",
                            FIELD(display, DISPLAY_MODE, uint32_t), s.changed, s.from_gray, s.stale,
                            rc.dirty, s.driving, us);
}

static bool keep_drawing(const uint8_t *display) {
    return !vendor_needs_thread(display) &&
           (regional_clean_pending(&rc) || regional_clean_waiting_for_idle(&rc));
}

/*
 * The vendor drops a SurfaceFlinger frame whose raw image equals its copy of the previous one
 * (memcmp against RAW_FRAME), and then no lookUpTable call comes until the screen changes. Spoiling
 * one byte of that copy makes it process the next frame: the repaint the daemon requests after a
 * scroll then redraws the blocks Speed touched in the app's mode before they are cleaned.
 */
static void hand_thread_to_vendor(uint8_t *display) {
    drawing_after_vendor_update = false;
    if (regional_clean_pending(&rc) || regional_clean_dirty(&rc))
        FIELD(display, RAW_FRAME, uint8_t *)[0] ^= 1;
}

static int draw_after_vendor_update(uint8_t *frame, uint8_t *display) {
    if (!keep_drawing(display)) {
        hand_thread_to_vendor(display);
        return 0;
    }
    memcpy(frame, FIELD(composer, BLANK_FRAME_POINTER, uint8_t *), FRAME_BYTES);
    int started = regional_clean_idle_frame(&rc);
    if (started)
        __android_log_print(ANDROID_LOG_INFO, TAG, "idle: cleaning=%d frames=%d gl16=%d", started,
                            rc.last.waves[WAVE_CLEAN].frames, rc.last.antighost_white);
    regional_clean_draw(&rc, frame);
    return 1;
}

static int regional_lookup_table(uint8_t *frame, int mode, const uint16_t *pairs) {
    uint8_t *display = hwc_display();
    bool main_update = pairs == FIELD(display, PAIR_BUFFER, uint16_t *);
    if (!rc_ready || !main_update) return original_lookup_table(frame, mode, pairs);
    if (drawing_after_vendor_update) return draw_after_vendor_update(frame, display);

    if (FIELD(composer, FRAME_INDEX, int32_t) == 0) begin_update(display);
    int more = original_lookup_table(frame, mode, pairs) & 0xff;
    regional_clean_draw(&rc, frame);
    if (more) return more;
    if (keep_drawing(display)) {
        drawing_after_vendor_update = true;
        return 1;
    }
    hand_thread_to_vendor(display);
    return 0;
}

static void forget_speed_pixels(void) {
    if (speed_pixel_count) {
        memset(speed_pixels, 0, sizeof speed_pixels);
        memset(driven_levels, NO_LEVEL, sizeof driven_levels);
    }
    speed_pixel_count = 0;
    if (holding_any) memset(held_levels, NO_LEVEL, sizeof held_levels);
    holding_any = false;
    __atomic_store_n(&speed_drew, false, __ATOMIC_RELEASE);
}

/*
 * With FLAG_HOLD_STILL_TILES Speed draws only tiles where content moves: elsewhere it would mostly
 * turn gray pixels black or white, and those would then need the clean too. The vendor takes the
 * held pixels as drawn; they keep the level they had before Speed, and the clean redraws only those
 * whose goal is no longer that level (gray content that moved off without black or white changes).
 * What Speed drew is kept until a clean covers it, across scrolls that start before the clean does.
 */
static bool update_starts(void) {
    return FIELD(composer, FRAME_INDEX, int32_t) == 0 && !drawing_after_vendor_update && !soft_after_vendor;
}

static bool is_main_update(const uint16_t *pairs) {
    return pairs == FIELD(hwc_display(), PAIR_BUFFER, uint16_t *);
}

static void track_speed_pixels(const uint16_t *pairs) {
    uint8_t *display = hwc_display();
    if (!__atomic_load_n(&serving_cleans, __ATOMIC_ACQUIRE) || !is_main_update(pairs) || !update_starts() || masking) return;
    uint32_t mode = FIELD(display, DISPLAY_MODE, uint32_t);
    holding_still_tiles = (mode & MODE_NUMBER) == MODE_SPEED && (mode & FLAG_HOLD_STILL_TILES);
    if (!holding_still_tiles) return;
    find_moving_tiles(moving_tiles, pairs);
    hold_still_pixels(held_levels, pairs, moving_tiles);
    holding_any = true;
    speed_pixel_count += mark_driven(speed_pixels, driven_levels, pairs, moving_tiles);
    __atomic_store_n(&speed_drew, true, __ATOMIC_RELEASE);
}

/*
 * The vendor's clear draws the screen as it is now: content that changed since the last update is
 * drawn by the clear alone and must stay unmasked, or the vendor takes it as drawn while the panel
 * keeps the old content. The clear's pairs cannot tell: they start every pixel from white, and the
 * vendor has already set DRAWN_FRAME to the clear's goal, so the last update's goal is kept here.
 *
 * ClearGhosting sets CLEAR_LATCH and the TCON thread zeroes it when it admits the clear update
 * (0x1a7b40), before that update's first lookUpTable call. An update that starts with the latch
 * still set was admitted before the request and is not the clear. An update that starts while the
 * request is published but ClearGhosting has not run yet also sees the latch at zero, so it waits for
 * that call first. ClearGhosting stores the latch before it takes the vendor's mutex (0x1a1958, then
 * 0x1a1978), so a wait cut short by that mutex still finds the latch set.
 */
static void plan_soft_clean_if_requested(void) {
    soft_cleaning = requested_soft && requested_speed_pixels && panel_rect_empty(requested_mask);
    if (!soft_cleaning) return;
    plan_soft_clean(soft_pairs, kept_pixels, driven_levels, held_levels, drawn_before_update,
                    FIELD(hwc_display(), NEW_LEVELS, uint8_t *));
    soft_wave = waveform_for(GL16_TABLES, GC16_GL16_PAIR_STRIDE);
    soft_frame = 0;
}

static void wait_for_clear_call(void) {
    struct timespec deadline;
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_nsec += CLEAR_CALL_WAIT_US * 1000L;
    if (deadline.tv_nsec >= 1000000000L) deadline.tv_sec++, deadline.tv_nsec -= 1000000000L;
    while (calling_clear && pthread_cond_timedwait(&clear_called, &mask_lock, &deadline) != ETIMEDOUT) {}
}

static void start_masking_if_requested(void) {
    if (masking || !update_starts() || !__atomic_load_n(&mask_requested, __ATOMIC_ACQUIRE)) return;
    pthread_mutex_lock(&mask_lock);
    wait_for_clear_call();
    if (mask_requested && FIELD(hwc_display(), CLEAR_LATCH, int32_t) == 0) {
        mask = requested_mask;
        mask_keeps_speed_pixels = requested_speed_pixels;
        held_but_changed = requested_speed_pixels && holding_any
            ? mark_held_but_changed(speed_pixels, held_levels, FIELD(hwc_display(), NEW_LEVELS, uint8_t *))
            : 0;
        speed_pixel_count += held_but_changed;
        if (requested_speed_pixels) memcpy(kept_pixels, speed_pixels, sizeof kept_pixels);
        else memset(kept_pixels, 0, sizeof kept_pixels);
        changing_pixels = drawn_known
            ? mark_changing(kept_pixels, drawn_before_update, FIELD(hwc_display(), NEW_LEVELS, uint8_t *), held_levels)
            : 0;
        plan_soft_clean_if_requested();
        mask_requested = false;
        holding_still_tiles = false;
        masking_in_speed = (FIELD(hwc_display(), DISPLAY_MODE, uint32_t) & MODE_NUMBER) == MODE_SPEED;
        masking = true;
        masked_frames = 0;
    }
    pthread_mutex_unlock(&mask_lock);
}

static void remember_drawn(const uint16_t *pairs) {
    if (!is_main_update(pairs) || !update_starts() || masking) return;
    memcpy(drawn_before_update, FIELD(hwc_display(), DRAWN_FRAME, uint8_t *), sizeof drawn_before_update);
    drawn_known = true;
}

static void finish_masking(void) {
    masking = false;
    memcpy(drawn_before_update, FIELD(hwc_display(), DRAWN_FRAME, uint8_t *), sizeof drawn_before_update);
    __android_log_print(ANDROID_LOG_INFO, TAG, "clean rect: panel %d,%d %dx%d and %d pixels (%d held, %d changing), %d frames%s",
                        mask.x, mask.y, mask.width, mask.height,
                        mask_keeps_speed_pixels ? speed_pixel_count : 0, held_but_changed, changing_pixels,
                        masked_frames, soft_cleaning ? ", soft" : "");
    soft_cleaning = false;
    if (mask_keeps_speed_pixels && !masking_in_speed) forget_speed_pixels();
}

static void draw_masked_frame(uint8_t *frame, bool main_update) {
    static const struct panel_rect nothing;
    if (!soft_cleaning)
        mask_frame_outside(frame, mask, kept_pixels);
    else if (main_update)
        draw_soft_clean_frame(frame, soft_pairs, kept_pixels, &soft_wave, soft_frame++);
    else
        mask_frame_outside(frame, nothing, NULL);
    masked_frames++;
}

/*
 * The soft clean runs GL16 inside the frames of the vendor's clear, which can be shorter than GL16
 * in Balanced or Speed. Its remaining frames are drawn the way draw_after_vendor_update draws the
 * regional clean: returning 1 keeps the TCON thread calling, and the vendor is not called again.
 */
static int draw_soft_clean_after_vendor(uint8_t *frame) {
    memcpy(frame, FIELD(composer, BLANK_FRAME_POINTER, uint8_t *), FRAME_BYTES);
    if (soft_frame >= soft_wave.frames) {
        soft_after_vendor = false;
        finish_masking();
        return 0;
    }
    draw_soft_clean_frame(frame, soft_pairs, kept_pixels, &soft_wave, soft_frame++);
    masked_frames++;
    return 1;
}

static int lookup_table(uint8_t *frame, int mode, const uint16_t *pairs) {
    if (soft_after_vendor) return draw_soft_clean_after_vendor(frame);
    start_masking_if_requested();
    remember_drawn(pairs);
    track_speed_pixels(pairs);
    int more = regional_lookup_table(frame, mode, pairs);
    bool main_update = is_main_update(pairs);
    if (holding_still_tiles) {
        mask_frame_to_tiles(frame, moving_tiles);
        if (main_update && !(more & 0xff)) holding_still_tiles = false;
    }
    if (!masking) return more;
    draw_masked_frame(frame, main_update);
    if (!main_update || (more & 0xff)) return more;
    if (soft_cleaning && soft_frame < soft_wave.frames) {
        soft_after_vendor = true;
        return 1;
    }
    finish_masking();
    return more;
}

struct clean_request {
    struct panel_rect rect;
    bool speed_pixels;
    bool soft;
    bool cancel;
};

static void read_clean_request(void *cookie, const char *name, const char *value, uint32_t serial) {
    (void)name, (void)serial;
    struct clean_request *request = cookie;
    unsigned number;
    int x, y, width, height;
    char word[8];
    if (sscanf(value, "%u %d %d %d %d", &number, &x, &y, &width, &height) == 5) {
        if (screen_rect_fits(x, y, width, height)) request->rect = panel_rect_from_screen(x, y, width, height);
    } else if (sscanf(value, "%u %7s", &number, word) == 2) {
        request->soft = strcmp(word, "soft") == 0;
        request->speed_pixels = request->soft || strcmp(word, "speed") == 0;
        request->cancel = strcmp(word, "cancel") == 0;
    }
}

/*
 * ClearGhosting is what an epd_force_clear write reaches through the EPD_CLEAR uevent: it latches a
 * clear and wakes the TCON thread, whose next update is the vendor's full clear for the current
 * mode. Calling it here instead of writing the sysfs node lets the mask be in place before that
 * update's first frame.
 */
typedef void (*clear_ghosting_fn)(uint8_t *display);

static clear_ghosting_fn clear_ghosting_of(uint8_t *display) {
    clear_ghosting_fn clear =
        *(clear_ghosting_fn *)(FIELD(display, 0, uint8_t *) + CLEAR_GHOSTING_VTABLE_SLOT);
    return (uint8_t *)clear == composer + CLEAR_GHOSTING ? clear : NULL;
}

/* ClearGhosting returns without latching unless both of these are set (0x1a193c, 0x1a1944). */
static bool vendor_takes_clear(const uint8_t *display) {
    return FIELD(display, CLEAR_GUARD_FIRST, uint8_t) && FIELD(display, CLEAR_GUARD_SECOND, uint8_t);
}

static void request_masked_clear(struct clean_request request) {
    uint8_t *transition = FIELD(composer, TRANSITION_POINTER, uint8_t *);
    if (!transition) return;
    uint8_t *display = transition - TRANSITION;
    clear_ghosting_fn clear = clear_ghosting_of(display);
    if (!clear) {
        __android_log_print(ANDROID_LOG_ERROR, TAG, "clean rect: unexpected ClearGhosting slot");
        return;
    }
    if (!vendor_takes_clear(display)) {
        __android_log_print(ANDROID_LOG_WARN, TAG, "clean rect: vendor takes no clear now");
        return;
    }
    pthread_mutex_lock(&mask_lock);
    requested_mask = mask_requested ? panel_rect_union(requested_mask, request.rect) : request.rect;
    requested_speed_pixels = (mask_requested && requested_speed_pixels) || request.speed_pixels;
    requested_soft = (!mask_requested || requested_soft) && request.soft;
    calling_clear = true;
    __atomic_store_n(&mask_requested, true, __ATOMIC_RELEASE);
    pthread_mutex_unlock(&mask_lock);
    clear(display);
    pthread_mutex_lock(&mask_lock);
    calling_clear = false;
    pthread_cond_broadcast(&clear_called);
    pthread_mutex_unlock(&mask_lock);
}

static void cancel_masked_clear(void) {
    pthread_mutex_lock(&mask_lock);
    if (mask_requested) __android_log_print(ANDROID_LOG_INFO, TAG, "clean rect: waiting clean dropped");
    __atomic_store_n(&mask_requested, false, __ATOMIC_RELEASE);
    pthread_mutex_unlock(&mask_lock);
}

static void serve_clean_request(const prop_info *pi) {
    struct clean_request request = {0};
    __system_property_read_callback(pi, read_clean_request, &request);
    if (request.cancel) {
        cancel_masked_clear();
        return;
    }
    request.speed_pixels = request.speed_pixels && __atomic_load_n(&speed_drew, __ATOMIC_ACQUIRE);
    if (request.speed_pixels || !panel_rect_empty(request.rect)) request_masked_clear(request);
}

static void *watch_clean_requests(void *unused) {
    (void)unused;
    const prop_info *pi = __system_property_find(CLEAN_RECT_PROPERTY);
    uint32_t serial = pi ? __system_property_serial(pi) : 0, global_serial = 0;
    while (!pi) {
        __system_property_wait(NULL, global_serial, &global_serial, NULL);
        pi = __system_property_find(CLEAN_RECT_PROPERTY);
        if (!pi) continue;
        serial = __system_property_serial(pi);
        serve_clean_request(pi);
    }
    for (;;)
        if (__system_property_wait(pi, serial, &serial, NULL)) serve_clean_request(pi);
    return NULL;
}

__attribute__((constructor)) static void install(void) {
    clear_shadow_init();
    memset(held_levels, NO_LEVEL, sizeof held_levels);
    memset(driven_levels, NO_LEVEL, sizeof driven_levels);
    composer = (uint8_t *)getauxval(AT_PHDR) - COMPOSER_PHDR_VADDR;
    static const char *const outcome[] = {
        [HOOK_INSTALLED] = "lookUpTable hook installed",
        [HOOK_WRONG_COMPOSER] = "not the patched composer (build id mismatch), hook off",
        [HOOK_SITE_NOT_PATCHED] = "composer has no hook trampoline, hook off",
    };
    enum hook_install_result result = hook_install(composer, lookup_table, &original_lookup_table);
    __android_log_print(result == HOOK_INSTALLED ? ANDROID_LOG_INFO : ANDROID_LOG_WARN, TAG, "%s",
                        outcome[result]);
    if (result != HOOK_INSTALLED) return;
    rc_ready = regional_clean_init(&rc, IDLE_FRAMES_BEFORE_CLEAN);
    if (!rc_ready) {
        __android_log_print(ANDROID_LOG_ERROR, TAG, "out of memory, regional clean off");
        return;
    }
    pthread_t watcher;
    if (pthread_create(&watcher, NULL, watch_clean_requests, NULL) == 0) {
        pthread_detach(watcher);
        __atomic_store_n(&serving_cleans, true, __ATOMIC_RELEASE);
    } else
        __android_log_print(ANDROID_LOG_ERROR, TAG, "no clean request watcher");
}

static bool clear_shadow_enabled(void) {
    static int logged_state = -1;
    char value[PROP_VALUE_MAX] = "";
    __system_property_get(CLEAR_SHADOW_PROPERTY, value);
    bool enabled = strcmp(value, "0") != 0;
    if (enabled != logged_state) {
        logged_state = enabled;
        __android_log_print(ANDROID_LOG_INFO, TAG, "clear shadow %s", enabled ? "on" : "off");
    }
    return enabled;
}

static void shade_clear_frame(uint8_t *grey, size_t pixels) {
    static int timed;
    struct timespec start;
    clock_gettime(CLOCK_MONOTONIC, &start);
    clear_shadow_apply(grey, pixels);
    if (timed < CLEAR_SHADOW_TIMINGS_LOGGED) {
        timed++;
        __android_log_print(ANDROID_LOG_INFO, TAG, "clear shadow: %zu px in %ld us", pixels,
                            elapsed_us(&start));
    }
}

/*
 * The composer calls ReadingModeDetect with the landscape grey frame right before it conditions
 * that frame in place (0x1a72c0, then the mode switch at 0x1a7338), and hands the same buffer to
 * ReadingModeImageProcess when Detect returns 1 or more. The vendor engine used this for a fixed
 * list of Chinese reading apps ("NO legal APP" in logcat otherwise); here it shades Clear frames.
 */
__attribute__((visibility("default"))) int ReadingModeDetect(uint8_t *image, int width, int height,
                                                             int mode) {
    (void)image, (void)width, (void)height;
    return clear_shadow_applies_to((uint32_t)mode) && clear_shadow_enabled() ? CLEAR_SHADOW_APP
                                                                             : NO_READING_APP;
}

__attribute__((visibility("default"))) int ReadingModeImageProcess(uint8_t *image, int width,
                                                                   int height, int app, int mode) {
    (void)mode;
    if (app == CLEAR_SHADOW_APP) shade_clear_frame(image, (size_t)width * (size_t)height);
    return 0;
}
