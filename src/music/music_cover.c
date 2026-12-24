#define _GNU_SOURCE
#include "music/music_internal.h"
#include "misc/cache/instance/lv_image_cache.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ----------------------------------------------------------- ceramic palette & vinyl */

uint32_t music_ceramic_color(const char * name, int salt)
{
    static const uint32_t palette[] = {
        0xC84B31, 0x2A7B6F, 0x4A5D78, 0x9C6B3B, 0x7D4E57,
        0x536B5E, 0x8A5A44, 0x5D556B, 0x3E6B89, 0x6E5D4F,
    };
    unsigned h = (unsigned) salt * 131u;
    if (name) {
        for (const unsigned char * p = (const unsigned char *) name; *p; p++)
            h = h * 33u + *p;
    }
    return palette[h % (sizeof(palette) / sizeof(palette[0]))];
}

void music_vinyl_layout(music_vinyl_art_t * v, int w, int h)
{
    if (!v || !v->root) return;
    int s = (w < h) ? w : h;
    lv_obj_set_size(v->root, w, h);

    if (v->outer_ring) {
        int d1 = (s * 82) / 100;
        if (d1 < 24) d1 = 24;
        lv_obj_set_size(v->outer_ring, d1, d1);
        lv_obj_set_style_radius(v->outer_ring, d1 / 2, 0);
        lv_obj_center(v->outer_ring);
    }
    if (v->mid_ring) {
        int d2 = (s * 60) / 100;
        if (d2 < 16) d2 = 16;
        lv_obj_set_size(v->mid_ring, d2, d2);
        lv_obj_set_style_radius(v->mid_ring, d2 / 2, 0);
        lv_obj_center(v->mid_ring);
    }
    if (v->inner_disc) {
        int d3 = (s * 38) / 100;
        if (d3 < 12) d3 = 12;
        lv_obj_set_size(v->inner_disc, d3, d3);
        lv_obj_set_style_radius(v->inner_disc, d3 / 2, 0);
        lv_obj_center(v->inner_disc);
    }
    if (v->note_icon) {
        int isz = (s >= 220) ? 48 : (s >= 160) ? 40 : (s >= 100) ? 26 : 20;
        lv_obj_set_size(v->note_icon, isz, isz);
        lv_obj_center(v->note_icon);
    }
    if (v->glyph) {
        lv_font_t * f = (s >= 220) ? SHELF_FONT_DISPLAY :
                        (s >= 100) ? SHELF_FONT_TITLE_MD : SHELF_FONT_BODY_LG;
        music_set_font(v->glyph, f);
        lv_obj_center(v->glyph);
    }
}

void music_vinyl_create(music_vinyl_art_t * v, lv_obj_t * parent, int size)
{
    memset(v, 0, sizeof(*v));
    v->root = shelf_ui_box(parent, 0, 0, size, size);
    lv_obj_clear_flag(v->root, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(v->root, lv_color_hex(SHELF_DARK_SURFACE_LOW), 0);
    lv_obj_set_style_bg_opa(v->root, LV_OPA_COVER, 0);

    v->outer_ring = shelf_ui_box(v->root, 0, 0, size, size);
    lv_obj_clear_flag(v->outer_ring, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(v->outer_ring, lv_color_hex(SHELF_DARK_CANVAS), 0);
    lv_obj_set_style_bg_opa(v->outer_ring, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(v->outer_ring, 1, 0);
    lv_obj_set_style_border_color(v->outer_ring, lv_color_hex(SHELF_DARK_OUTLINE), 0);

    v->mid_ring = shelf_ui_box(v->root, 0, 0, size, size);
    lv_obj_clear_flag(v->mid_ring, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(v->mid_ring, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(v->mid_ring, 1, 0);
    lv_obj_set_style_border_color(v->mid_ring, lv_color_hex(SHELF_DARK_SURFACE), 0);

    v->inner_disc = shelf_ui_box(v->root, 0, 0, size, size);
    lv_obj_clear_flag(v->inner_disc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(v->inner_disc, lv_color_hex(SHELF_DARK_PRIMARY_CONTAINER), 0);
    lv_obj_set_style_bg_opa(v->inner_disc, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(v->inner_disc, 1, 0);
    lv_obj_set_style_border_color(v->inner_disc, lv_color_hex(SHELF_DARK_OUTLINE), 0);

    v->note_icon = shelf_ui_icon(v->root, "music_note", 0, 0,
                                 size >= 220 ? 48 : 26, SHELF_DARK_ON_SURFACE);
    lv_obj_clear_flag(v->note_icon, LV_OBJ_FLAG_CLICKABLE);

    v->glyph = shelf_ui_label(v->root, "",
                              size >= 220 ? SHELF_FONT_DISPLAY : SHELF_FONT_TITLE_MD,
                              SHELF_DARK_ON_SURFACE);
    lv_obj_clear_flag(v->glyph, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(v->glyph, LV_OBJ_FLAG_HIDDEN);

    music_vinyl_layout(v, size, size);
}

void music_vinyl_set_theme(music_vinyl_art_t * v, bool have_track, const char * title)
{
    if (!v || !v->root) return;
    if (!have_track || !title || !title[0]) {
        lv_obj_set_style_bg_color(v->root, lv_color_hex(SHELF_DARK_SURFACE_LOW), 0);
        if (v->inner_disc) {
            lv_obj_set_style_bg_color(v->inner_disc,
                                      lv_color_hex(SHELF_DARK_PRIMARY_CONTAINER), 0);
            lv_obj_set_style_border_color(v->inner_disc,
                                          lv_color_hex(SHELF_DARK_OUTLINE), 0);
        }
        if (v->note_icon) {
            lv_obj_set_style_image_recolor(v->note_icon,
                                           lv_color_hex(SHELF_DARK_ON_SURFACE), 0);
            lv_obj_remove_flag(v->note_icon, LV_OBJ_FLAG_HIDDEN);
        }
        if (v->glyph) lv_obj_add_flag(v->glyph, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    uint32_t acc = music_ceramic_color(title, 7);
    uint32_t bg = shelf_color_mix_hex(acc, SHELF_DARK_SURFACE_LOW, 24);
    uint32_t label_bg = shelf_color_mix_hex(acc, SHELF_DARK_CANVAS, 55);
    uint32_t label_rim = shelf_color_mix_hex(acc, SHELF_DARK_ON_SURFACE, 72);
    lv_obj_set_style_bg_color(v->root, lv_color_hex(bg), 0);
    if (v->inner_disc) {
        lv_obj_set_style_bg_color(v->inner_disc, lv_color_hex(label_bg), 0);
        lv_obj_set_style_border_color(v->inner_disc, lv_color_hex(label_rim), 0);
    }
    if (v->note_icon) lv_obj_add_flag(v->note_icon, LV_OBJ_FLAG_HIDDEN);
    if (v->glyph) {
        char g[8];
        if (shelf_utf8_first_char(title, g, sizeof(g)) == 0) {
            g[0] = '?';
            g[1] = '\0';
        }
        lv_label_set_text(v->glyph, g);
        lv_obj_remove_flag(v->glyph, LV_OBJ_FLAG_HIDDEN);
    }
}

/* ----------------------------------------------------------- active cover pipeline */

static void describe_rgb565(lv_image_dsc_t * dsc, uint16_t * pixels, int w, int h)
{
    memset(dsc, 0, sizeof(*dsc));
    dsc->header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc->header.cf = LV_COLOR_FORMAT_RGB565;
    dsc->header.w = (uint32_t) w;
    dsc->header.h = (uint32_t) h;
    dsc->header.stride = (uint32_t) (w * 2);
    dsc->data_size = (uint32_t) (w * h * 2);
    dsc->data = (const uint8_t *) pixels;
}

void music_cover_free_active(void)
{
    if (g_music.wps_cover_img && lv_obj_is_valid(g_music.wps_cover_img)) {
        lv_obj_add_flag(g_music.wps_cover_img, LV_OBJ_FLAG_HIDDEN);
        lv_image_set_src(g_music.wps_cover_img, NULL);
    }
    if (g_music.home_hero_img && lv_obj_is_valid(g_music.home_hero_img)) {
        lv_obj_add_flag(g_music.home_hero_img, LV_OBJ_FLAG_HIDDEN);
        lv_image_set_src(g_music.home_hero_img, NULL);
    }
    if (g_music.mini_cover_img && lv_obj_is_valid(g_music.mini_cover_img)) {
        lv_obj_add_flag(g_music.mini_cover_img, LV_OBJ_FLAG_HIDDEN);
        lv_image_set_src(g_music.mini_cover_img, NULL);
    }
    if (g_music.cover_pixels) {
        lv_image_cache_drop(&g_music.cover_dsc);
        free(g_music.cover_pixels);
        g_music.cover_pixels = NULL;
    }
    if (g_music.hero_cover_pixels) {
        lv_image_cache_drop(&g_music.hero_cover_dsc);
        free(g_music.hero_cover_pixels);
        g_music.hero_cover_pixels = NULL;
    }
    if (g_music.mini_cover_pixels) {
        lv_image_cache_drop(&g_music.mini_cover_dsc);
        free(g_music.mini_cover_pixels);
        g_music.mini_cover_pixels = NULL;
    }
    g_music.cover_valid = false;
}

/* Single-decode active track pipeline:
 * Decodes once to 320x320 RGB565 in RAM (embedded or sidecar, zero /tmp writes),
 * then derives 112x112 Hero and 40x40 Mini-Player purely in RAM. */
void music_cover_update(const char * track_path)
{
    const char * key = (track_path && track_path[0]) ? track_path : "";
    if (strcmp(key, g_music.cover_track) == 0) return;
    snprintf(g_music.cover_track, sizeof(g_music.cover_track), "%s", key);

    if (!key[0]) {
        music_cover_free_active();
        music_wps_sync_cover();
        music_home_sync_cover();
        music_mini_sync_cover();
        return;
    }

    uint16_t * sq_px = NULL;
    int sq_w = 0, sq_h = 0;
    if (shelf_cover_decode_track_rgb565(key, 320, 320, &sq_px, &sq_w, &sq_h) && sq_px) {
        if (sq_w <= 0) sq_w = 320;
        if (sq_h <= 0) sq_h = 320;
        uint16_t * hero_px = shelf_cover_downsample_rgb565(
            sq_px, sq_w, sq_h, MUSIC_HOME_HERO_ART_SZ, MUSIC_HOME_HERO_ART_SZ);
        uint16_t * mini_px = shelf_cover_downsample_rgb565(
            sq_px, sq_w, sq_h, MUSIC_MINI_ART_SZ, MUSIC_MINI_ART_SZ);

        music_cover_free_active();
        g_music.cover_pixels = sq_px;
        describe_rgb565(&g_music.cover_dsc, sq_px, sq_w, sq_h);

        if (hero_px) {
            g_music.hero_cover_pixels = hero_px;
            describe_rgb565(&g_music.hero_cover_dsc, hero_px,
                            MUSIC_HOME_HERO_ART_SZ, MUSIC_HOME_HERO_ART_SZ);
        }
        if (mini_px) {
            g_music.mini_cover_pixels = mini_px;
            describe_rgb565(&g_music.mini_cover_dsc, mini_px,
                            MUSIC_MINI_ART_SZ, MUSIC_MINI_ART_SZ);
        }
        g_music.cover_valid = true;
    } else {
        music_cover_free_active();
    }

    music_wps_sync_cover();
    music_home_sync_cover();
    music_mini_sync_cover();
}

/* ----------------------------------------------------------- 384 KB 128x128 LRU Cache */
/* 12 slots * 128 * 128 * 2 bytes = 393,216 bytes (384 KB <= 400 KB cap).
 * Each slot tracks bound (img, fallback) observers so eviction and app teardown
 * NEVER leave an lv_image pointing at freed pixel memory. */

#define LRU_MAX_BINDINGS 16
#define LRU_QUEUE_CAP    24
#define LRU_NEG_CAP      48

typedef struct {
    lv_obj_t * img;
    lv_obj_t * fallback;
} lru_binding_t;

typedef struct {
    char           key[SHELF_AUDIO_PATH_LEN];
    uint16_t *     pixels;
    lv_image_dsc_t dsc;
    uint32_t       last_use;
    bool           valid;
    lru_binding_t  binds[LRU_MAX_BINDINGS];
} lru_slot_t;

typedef struct {
    lv_obj_t * img;
    lv_obj_t * fallback;
    int        track_idx;
} lru_req_t;

static lru_slot_t  s_lru[MUSIC_LRU_SLOTS];
static uint32_t    s_lru_clock;
static char        s_neg_keys[LRU_NEG_CAP][SHELF_AUDIO_PATH_LEN];
static int         s_neg_next;
static lru_req_t   s_queue[LRU_QUEUE_CAP];
static int         s_q_count;
static lv_timer_t * s_lru_timer;

static void lru_img_delete_cb(lv_event_t * e)
{
    lv_obj_t * img = lv_event_get_current_target(e);
    music_cover_lru_detach(img);
}

static bool lru_is_negative(const char * key)
{
    for (int i = 0; i < LRU_NEG_CAP; i++) {
        if (s_neg_keys[i][0] && strcmp(s_neg_keys[i], key) == 0) return true;
    }
    return false;
}

static void lru_add_negative(const char * key)
{
    snprintf(s_neg_keys[s_neg_next], sizeof(s_neg_keys[0]), "%s", key);
    s_neg_next = (s_neg_next + 1) % LRU_NEG_CAP;
}

static void lru_detach_from_slot(lru_slot_t * slot, lv_obj_t * img, bool hide_img)
{
    for (int b = 0; b < LRU_MAX_BINDINGS; b++) {
        if (slot->binds[b].img == img) {
            lv_obj_t * fb = slot->binds[b].fallback;
            slot->binds[b].img = NULL;
            slot->binds[b].fallback = NULL;
            if (hide_img && img && lv_obj_is_valid(img)) {
                lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
                lv_image_set_src(img, NULL);
            }
            if (hide_img && fb && lv_obj_is_valid(fb)) {
                lv_obj_remove_flag(fb, LV_OBJ_FLAG_HIDDEN);
            }
        }
    }
}

static void lru_remove_pending(lv_obj_t * img)
{
    int out = 0;
    for (int i = 0; i < s_q_count; i++) {
        if (s_queue[i].img != img) {
            if (out != i) s_queue[out] = s_queue[i];
            out++;
        }
    }
    s_q_count = out;
}

void music_cover_lru_detach(lv_obj_t * img)
{
    if (!img) return;
    lru_remove_pending(img);
    for (int i = 0; i < MUSIC_LRU_SLOTS; i++) {
        if (!s_lru[i].valid) continue;
        lru_detach_from_slot(&s_lru[i], img, false);
    }
}

static void lru_bind_slot(lru_slot_t * slot, lv_obj_t * img, lv_obj_t * fallback)
{
    if (!slot || !slot->valid || !img || !lv_obj_is_valid(img)) return;
    slot->last_use = ++s_lru_clock;

    int free_idx = -1;
    for (int b = 0; b < LRU_MAX_BINDINGS; b++) {
        if (slot->binds[b].img == img) {
            slot->binds[b].fallback = fallback;
            free_idx = b;
            break;
        }
        if (free_idx < 0 && !slot->binds[b].img) free_idx = b;
    }
    if (free_idx < 0) {
        lru_detach_from_slot(slot, slot->binds[0].img, true);
        free_idx = 0;
    }

    if (slot->binds[free_idx].img != img) {
        lv_obj_remove_event_cb(img, lru_img_delete_cb);
        lv_obj_add_event_cb(img, lru_img_delete_cb, LV_EVENT_DELETE, NULL);
    }
    slot->binds[free_idx].img = img;
    slot->binds[free_idx].fallback = fallback;

    lv_image_set_src(img, &slot->dsc);
    lv_obj_remove_flag(img, LV_OBJ_FLAG_HIDDEN);
    if (fallback && lv_obj_is_valid(fallback)) {
        lv_obj_add_flag(fallback, LV_OBJ_FLAG_HIDDEN);
    }
}

static void lru_evict_slot(lru_slot_t * slot)
{
    for (int b = 0; b < LRU_MAX_BINDINGS; b++) {
        lv_obj_t * img = slot->binds[b].img;
        lv_obj_t * fb = slot->binds[b].fallback;
        slot->binds[b].img = NULL;
        slot->binds[b].fallback = NULL;
        if (img && lv_obj_is_valid(img)) {
            lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
            lv_image_set_src(img, NULL);
        }
        if (fb && lv_obj_is_valid(fb)) {
            lv_obj_remove_flag(fb, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (slot->pixels) {
        lv_image_cache_drop(&slot->dsc);
        free(slot->pixels);
        slot->pixels = NULL;
    }
    slot->key[0] = '\0';
    slot->last_use = 0;
    slot->valid = false;
}

static lru_slot_t * lru_find_slot(const char * key)
{
    for (int i = 0; i < MUSIC_LRU_SLOTS; i++) {
        if (s_lru[i].valid && strcmp(s_lru[i].key, key) == 0)
            return &s_lru[i];
    }
    return NULL;
}

static lru_slot_t * lru_pick_victim(void)
{
    for (int i = 0; i < MUSIC_LRU_SLOTS; i++) {
        if (!s_lru[i].valid) return &s_lru[i];
    }
    /* Prefer evicting a slot with 0 active visible bindings first */
    lru_slot_t * best_unbound = NULL;
    lru_slot_t * best_any = &s_lru[0];
    for (int i = 0; i < MUSIC_LRU_SLOTS; i++) {
        if (s_lru[i].last_use < best_any->last_use) best_any = &s_lru[i];
        bool has_visible = false;
        for (int b = 0; b < LRU_MAX_BINDINGS; b++) {
            lv_obj_t * img = s_lru[i].binds[b].img;
            if (img && lv_obj_is_valid(img) && !lv_obj_has_flag(img, LV_OBJ_FLAG_HIDDEN)) {
                has_visible = true;
                break;
            }
        }
        if (!has_visible) {
            if (!best_unbound || s_lru[i].last_use < best_unbound->last_use)
                best_unbound = &s_lru[i];
        }
    }
    lru_slot_t * victim = best_unbound ? best_unbound : best_any;
    lru_evict_slot(victim);
    return victim;
}

static void lru_tick_cb(lv_timer_t * t)
{
    (void) t;
    while (s_q_count > 0) {
        lru_req_t req = s_queue[0];
        s_q_count--;
        if (s_q_count > 0) {
            memmove(&s_queue[0], &s_queue[1], (size_t) s_q_count * sizeof(s_queue[0]));
        }

        if (!req.img || !lv_obj_is_valid(req.img)) continue;
        if (!g_music.tracks || req.track_idx < 0 || req.track_idx >= g_music.track_count)
            continue;

        const char * path = g_music.tracks[req.track_idx].path;
        if (!path || !path[0]) continue;

        lru_slot_t * hit = lru_find_slot(path);
        if (hit) {
            lru_bind_slot(hit, req.img, req.fallback);
            break; /* 1 slot work per tick */
        }
        if (lru_is_negative(path)) continue;

        uint16_t * px = NULL;
        int w = 0, h = 0;
        if (shelf_cover_decode_track_rgb565(path, MUSIC_LRU_SIDE, MUSIC_LRU_SIDE,
                                            &px, &w, &h) && px) {
            if (w <= 0) w = MUSIC_LRU_SIDE;
            if (h <= 0) h = MUSIC_LRU_SIDE;
            lru_slot_t * dst = lru_pick_victim();
            snprintf(dst->key, sizeof(dst->key), "%s", path);
            dst->pixels = px;
            describe_rgb565(&dst->dsc, px, w, h);
            dst->valid = true;
            lru_bind_slot(dst, req.img, req.fallback);
        } else {
            lru_add_negative(path);
        }
        break; /* Strictly 1 decode per tick -> 0 scroll jank */
    }

    if (s_q_count <= 0 && s_lru_timer) {
        lv_timer_delete(s_lru_timer);
        s_lru_timer = NULL;
    }
}

void music_cover_lru_request(lv_obj_t * img, lv_obj_t * fallback, int track_idx)
{
    if (!img || !lv_obj_is_valid(img)) return;
    music_cover_lru_detach(img);

    if (!g_music.tracks || track_idx < 0 || track_idx >= g_music.track_count) {
        lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
        lv_image_set_src(img, NULL);
        if (fallback && lv_obj_is_valid(fallback))
            lv_obj_remove_flag(fallback, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    const char * path = g_music.tracks[track_idx].path;
    if (!path || !path[0]) {
        lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
        lv_image_set_src(img, NULL);
        if (fallback && lv_obj_is_valid(fallback))
            lv_obj_remove_flag(fallback, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    lru_slot_t * hit = lru_find_slot(path);
    if (hit) {
        lru_bind_slot(hit, img, fallback);
        return;
    }

    /* Show fallback while queued or if known missing */
    lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
    lv_image_set_src(img, NULL);
    if (fallback && lv_obj_is_valid(fallback))
        lv_obj_remove_flag(fallback, LV_OBJ_FLAG_HIDDEN);

    if (lru_is_negative(path)) return;

    if (s_q_count >= LRU_QUEUE_CAP) {
        /* Drop oldest queued entry to prioritize newest visible card */
        memmove(&s_queue[0], &s_queue[1], (LRU_QUEUE_CAP - 1) * sizeof(s_queue[0]));
        s_q_count = LRU_QUEUE_CAP - 1;
    }
    s_queue[s_q_count].img = img;
    s_queue[s_q_count].fallback = fallback;
    s_queue[s_q_count].track_idx = track_idx;
    s_q_count++;

    lv_obj_remove_event_cb(img, lru_img_delete_cb);
    lv_obj_add_event_cb(img, lru_img_delete_cb, LV_EVENT_DELETE, NULL);

    if (!s_lru_timer) {
        s_lru_timer = lv_timer_create(lru_tick_cb, 25, NULL);
    }
}

void music_cover_lru_cancel_pending(void)
{
    s_q_count = 0;
    if (s_lru_timer) {
        lv_timer_delete(s_lru_timer);
        s_lru_timer = NULL;
    }
}

void music_cover_lru_clear(void)
{
    music_cover_lru_cancel_pending();
    for (int i = 0; i < MUSIC_LRU_SLOTS; i++) {
        if (s_lru[i].valid || s_lru[i].pixels) {
            lru_evict_slot(&s_lru[i]);
        }
    }
    memset(s_neg_keys, 0, sizeof(s_neg_keys));
    s_neg_next = 0;
    s_lru_clock = 0;
}
