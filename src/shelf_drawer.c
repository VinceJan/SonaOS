/* Pull-down quick control & notification center with a Warm Frosted Alabaster
 * blurred backdrop ("Tactile Acoustic Material" design system).
 *
 * The backdrop is a downsampled, multi-pass box-blurred snapshot of the active
 * screen blended cleanly toward #F5F3EE with spatial dithering. Both the blur
 * buffer and the mini-card album cover buffer are freed immediately when the
 * drawer closes to stay well within the 64 MB RAM budget. */
#include "shelf_drawer.h"
#include "shelf_blur.h"
#include "shelf_theme.h"
#include "shelf_ui_kit.h"
#include "shelf_audio.h"
#include "shelf_audioc.h"
#include "shelf_cover.h"
#include "shelf_image.h"
#include "shelf_eq.h"
#include "shelf_power.h"
#include "shelf_keys.h"
#include "shelf_lockscreen.h"
#include "shelf_notify.h"
#include "shelf_notify_ui.h"
#include "shelf_wifi.h"
#include "shelf_bt.h"
#include "shelf_icon.h"
#include "misc/cache/instance/lv_image_cache.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define PANEL_X         16
#define PANEL_Y         14
#define PANEL_W         448
#define PANEL_H         636
#define INNER_X         16
#define INNER_W         416

#define GRAB_Y          12
#define HEADER_Y        28
#define HEADER_H        48

#define TILE_W          98
#define TILE_H          96
#define TILE_GAP_X      8
#define TILE_GAP_Y      10
#define TILE_X0         INNER_X
#define TILE_Y0         92
#define TILE_COL_PITCH  (TILE_W + TILE_GAP_X)
#define TILE_ROW_PITCH  (TILE_H + TILE_GAP_Y)

#define SLIDER_H           56
#define SLIDER_TRACK_H     24
#define SLIDER_TRACK_Y     28
#define SLIDER_TRACK_INSET 12
#define SLIDER_VOL_Y       306
#define SLIDER_BRI_Y       372

#define MUSIC_CARD_Y    442
#define MUSIC_CARD_H    152
#define COVER_SIDE      56

#define HINT_Y          606

#define NOTIFY_PAGE_Y   88
#define NOTIFY_PAGE_H   512

#define BLUR_TINT_RGB   0xF5F3EEu
#define BLUR_TINT_PCT   76

/* Accent tile border and pressed tints */
#define TILE_AUDIO_BORDER   0xF0C6BAu
#define TILE_AUDIO_PRESSED  0xF5D6CEu
#define TILE_TEAL_BORDER    0xB6DCD5u
#define TILE_TEAL_PRESSED   0xCEEAE4u
#define HOLD_AMBER_BORDER   0xE8C496u
#define HOLD_AMBER_PRESSED  0xF7E1C4u
#define TILE_ICON_INACTIVE  0x5C5852u
#define TILE_LABEL_INACTIVE 0x1E1D1Bu

enum {
    TILE_EQ = 0,
    TILE_FADE,
    TILE_BASS,
    TILE_HAAS,
    TILE_CROSSFEED,
    TILE_ANTI,
    TILE_WIDTH,
    TILE_OUTPUT,
    TILE_COUNT
};

typedef struct {
    lv_obj_t * box;
    lv_obj_t * glyph_box;
    lv_obj_t * icon;
    lv_obj_t * title;
    lv_obj_t * state;
    bool       is_teal;
    bool       active;
    bool       visual_inited;
    bool       muted;
    char       last_state[24];
} drawer_tile_t;

typedef struct {
    int        kind;
    uint32_t   base_accent;
    lv_obj_t * row;
    lv_obj_t * slider;
    lv_obj_t * icon;
    lv_obj_t * title;
    lv_obj_t * value;
    int        last_val;
    int        last_warn;
    int        last_muted;
} drawer_slider_t;

static struct {
    bool       initialized;
    lv_style_t panel;
    lv_style_t tile_active_audio;
    lv_style_t tile_pressed_audio;
    lv_style_t tile_active_teal;
    lv_style_t tile_pressed_teal;
    lv_style_t conn_active_teal;
    lv_style_t conn_pressed_teal;
    lv_style_t conn_active_amber;
    lv_style_t conn_pressed_amber;
} g_drawer_styles;

static shelf_drawer_open_app_cb g_open_app;
static bool g_open;
static lv_obj_t * g_root;
static lv_obj_t * g_bg_img;
static lv_obj_t * g_scrim;
static lv_obj_t * g_panel;
static lv_obj_t * g_hint;
static lv_obj_t * g_music_card;
static lv_obj_t * g_music_cover_box;
static lv_obj_t * g_music_cover_icon;
static lv_obj_t * g_music_cover_img;
static lv_obj_t * g_music_title;
static lv_obj_t * g_music_sub;
static lv_obj_t * g_play_icon;
static lv_obj_t * g_hold_btn;
static lv_obj_t * g_hold_icon;
static bool g_hold_active;
static int g_hold_vis_state = -1;
static lv_obj_t * g_wifi_btn;
static lv_obj_t * g_wifi_icon;
static bool g_wifi_active;
static int g_wifi_vis_state = -1;
static lv_obj_t * g_bt_btn;
static lv_obj_t * g_bt_icon;
static bool g_bt_active;
static int g_bt_vis_state = -1;
static int g_last_notify_cnt = -1;
static int g_vol_max_cap = 100;
static char g_last_music_title[256];
static char g_last_music_sub[224];
static int g_last_music_playing = -1;
static shelf_seg_tabs_t g_tabs;
static lv_obj_t * g_notify_page;
static lv_obj_t * g_notify_list;
static lv_obj_t * g_notify_count;
static lv_obj_t * g_notify_clear_btn;
static int g_tab;
static drawer_tile_t g_tiles[TILE_COUNT];
static drawer_slider_t g_sliders[2];
static lv_image_dsc_t g_blur_dsc;
static uint16_t * g_blur_pixels;
static lv_image_dsc_t g_cover_dsc;
static uint16_t * g_cover_pixels;
static char g_cover_path[SHELF_AUDIO_PATH_LEN];
static bool g_cover_attempted;
static bool g_syncing;
static uint32_t g_last_refresh;

static void drawer_show_tab(int tab, bool animate_tabs);
static void drawer_build_notify_page(void);

static const char * const tile_titles[TILE_COUNT] = {
    "音效", "淡入淡出", "低音增强", "哈斯环绕",
    "交叉馈送", "抗疲劳", "立体声", "输出",
};
static const char * const tile_icons[TILE_COUNT] = {
    "graphic_eq", "gradient", "waves", "surround_sound",
    "swap_horiz", "self_improvement", "spatial_audio", "speaker",
};

static void init_drawer_styles(void)
{
    if (!g_shelf_styles.initialized) shelf_theme_init();
    if (g_drawer_styles.initialized) return;

    lv_style_init(&g_drawer_styles.panel);
    lv_style_set_bg_color(&g_drawer_styles.panel, lv_color_hex(SHELF_COL_CANVAS));
    lv_style_set_bg_opa(&g_drawer_styles.panel, 248);
    lv_style_set_radius(&g_drawer_styles.panel, SHELF_RAD_XXL);
    lv_style_set_border_width(&g_drawer_styles.panel, 1);
    lv_style_set_border_color(&g_drawer_styles.panel, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE));
    lv_style_set_border_opa(&g_drawer_styles.panel, LV_OPA_COVER);
    lv_style_set_shadow_width(&g_drawer_styles.panel, 0);
    lv_style_set_outline_width(&g_drawer_styles.panel, 0);
    lv_style_set_pad_all(&g_drawer_styles.panel, 0);

    lv_style_init(&g_drawer_styles.tile_active_audio);
    lv_style_set_bg_color(&g_drawer_styles.tile_active_audio,
                          lv_color_hex(SHELF_COL_PRIMARY_CONTAINER));
    lv_style_set_bg_opa(&g_drawer_styles.tile_active_audio, LV_OPA_COVER);
    lv_style_set_radius(&g_drawer_styles.tile_active_audio, SHELF_RAD_LG);
    lv_style_set_border_width(&g_drawer_styles.tile_active_audio, 1);
    lv_style_set_border_color(&g_drawer_styles.tile_active_audio,
                              lv_color_hex(TILE_AUDIO_BORDER));
    lv_style_set_border_opa(&g_drawer_styles.tile_active_audio, LV_OPA_COVER);

    lv_style_init(&g_drawer_styles.tile_pressed_audio);
    lv_style_set_bg_color(&g_drawer_styles.tile_pressed_audio,
                          lv_color_hex(TILE_AUDIO_PRESSED));
    lv_style_set_bg_opa(&g_drawer_styles.tile_pressed_audio, LV_OPA_COVER);

    lv_style_init(&g_drawer_styles.tile_active_teal);
    lv_style_set_bg_color(&g_drawer_styles.tile_active_teal,
                          lv_color_hex(SHELF_COL_SECONDARY_CONTAINER));
    lv_style_set_bg_opa(&g_drawer_styles.tile_active_teal, LV_OPA_COVER);
    lv_style_set_radius(&g_drawer_styles.tile_active_teal, SHELF_RAD_LG);
    lv_style_set_border_width(&g_drawer_styles.tile_active_teal, 1);
    lv_style_set_border_color(&g_drawer_styles.tile_active_teal,
                              lv_color_hex(TILE_TEAL_BORDER));
    lv_style_set_border_opa(&g_drawer_styles.tile_active_teal, LV_OPA_COVER);

    lv_style_init(&g_drawer_styles.tile_pressed_teal);
    lv_style_set_bg_color(&g_drawer_styles.tile_pressed_teal,
                          lv_color_hex(TILE_TEAL_PRESSED));
    lv_style_set_bg_opa(&g_drawer_styles.tile_pressed_teal, LV_OPA_COVER);

    lv_style_init(&g_drawer_styles.conn_active_teal);
    lv_style_set_bg_color(&g_drawer_styles.conn_active_teal,
                          lv_color_hex(SHELF_COL_SECONDARY_CONTAINER));
    lv_style_set_bg_opa(&g_drawer_styles.conn_active_teal, LV_OPA_COVER);
    lv_style_set_radius(&g_drawer_styles.conn_active_teal, 24);
    lv_style_set_border_width(&g_drawer_styles.conn_active_teal, 1);
    lv_style_set_border_color(&g_drawer_styles.conn_active_teal,
                              lv_color_hex(TILE_TEAL_BORDER));
    lv_style_set_border_opa(&g_drawer_styles.conn_active_teal, LV_OPA_COVER);

    lv_style_init(&g_drawer_styles.conn_pressed_teal);
    lv_style_set_bg_color(&g_drawer_styles.conn_pressed_teal,
                          lv_color_hex(TILE_TEAL_PRESSED));
    lv_style_set_bg_opa(&g_drawer_styles.conn_pressed_teal, LV_OPA_COVER);

    lv_style_init(&g_drawer_styles.conn_active_amber);
    lv_style_set_bg_color(&g_drawer_styles.conn_active_amber,
                          lv_color_hex(SHELF_COL_WARNING_CONTAINER));
    lv_style_set_bg_opa(&g_drawer_styles.conn_active_amber, LV_OPA_COVER);
    lv_style_set_radius(&g_drawer_styles.conn_active_amber, 24);
    lv_style_set_border_width(&g_drawer_styles.conn_active_amber, 1);
    lv_style_set_border_color(&g_drawer_styles.conn_active_amber,
                              lv_color_hex(HOLD_AMBER_BORDER));
    lv_style_set_border_opa(&g_drawer_styles.conn_active_amber, LV_OPA_COVER);

    lv_style_init(&g_drawer_styles.conn_pressed_amber);
    lv_style_set_bg_color(&g_drawer_styles.conn_pressed_amber,
                          lv_color_hex(HOLD_AMBER_PRESSED));
    lv_style_set_bg_opa(&g_drawer_styles.conn_pressed_amber, LV_OPA_COVER);

    g_drawer_styles.initialized = true;
}

static void drawer_free_blur(void)
{
    if (g_bg_img) lv_image_set_src(g_bg_img, NULL);
    lv_image_cache_drop(&g_blur_dsc);
    free(g_blur_pixels);
    g_blur_pixels = NULL;
    memset(&g_blur_dsc, 0, sizeof(g_blur_dsc));
}

static void drawer_build_blur(void)
{
    drawer_free_blur();
    if (!g_bg_img) return;
    uint16_t * px = shelf_blur_screen_rgb565(lv_screen_active(), SHELF_W, SHELF_H,
                                             8, 3, 0, BLUR_TINT_RGB, BLUR_TINT_PCT);
    if (!px) {
        lv_obj_add_flag(g_bg_img, LV_OBJ_FLAG_HIDDEN);
        if (g_scrim) lv_obj_set_style_bg_opa(g_scrim, 238, 0);
        return;
    }
    g_blur_pixels = px;
    memset(&g_blur_dsc, 0, sizeof(g_blur_dsc));
    g_blur_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    g_blur_dsc.header.cf = LV_COLOR_FORMAT_RGB565;
    g_blur_dsc.header.w = SHELF_W;
    g_blur_dsc.header.h = SHELF_H;
    g_blur_dsc.header.stride = SHELF_W * 2;
    g_blur_dsc.data_size = SHELF_W * SHELF_H * 2;
    g_blur_dsc.data = (const uint8_t *) px;
    lv_image_set_src(g_bg_img, &g_blur_dsc);
    lv_obj_clear_flag(g_bg_img, LV_OBJ_FLAG_HIDDEN);
    if (g_scrim) lv_obj_set_style_bg_opa(g_scrim, 28, 0);
}

static void drawer_free_cover(void)
{
    g_cover_path[0] = '\0';
    g_cover_attempted = false;
    if (g_music_cover_img) {
        lv_image_set_src(g_music_cover_img, NULL);
        lv_obj_add_flag(g_music_cover_img, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_music_cover_icon) {
        lv_obj_remove_flag(g_music_cover_icon, LV_OBJ_FLAG_HIDDEN);
    }
    lv_image_cache_drop(&g_cover_dsc);
    free(g_cover_pixels);
    g_cover_pixels = NULL;
    memset(&g_cover_dsc, 0, sizeof(g_cover_dsc));
}

static bool find_sidecar_cover(const char * track_path, char * out, size_t cap)
{
    if (!track_path || !track_path[0] || !out || cap == 0) return false;
    out[0] = '\0';
    char dir[SHELF_AUDIO_PATH_LEN];
    const char * slash = strrchr(track_path, '/');
    if (slash) {
        size_t n = (size_t) (slash - track_path);
        if (n >= sizeof(dir)) n = sizeof(dir) - 1;
        memcpy(dir, track_path, n);
        dir[n] = '\0';
    } else {
        snprintf(dir, sizeof(dir), ".");
    }
    static const char * const names[] = {
        "cover.jpg", "cover.jpeg", "cover.png",
        "folder.jpg", "folder.jpeg", "folder.png",
        "album.jpg", "album.png", "front.jpg", "front.png",
    };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        char full[820];
        if (snprintf(full, sizeof(full), "%s/%s", dir, names[i]) >= (int) sizeof(full))
            continue;
        if (access(full, R_OK) == 0) {
            snprintf(out, cap, "%s", full);
            return true;
        }
    }
    return false;
}

static void drawer_sync_cover(const char * track_path)
{
    if (!g_music_cover_img || !g_music_cover_icon) return;
    if (!track_path || !track_path[0]) {
        if (g_cover_pixels || g_cover_attempted) drawer_free_cover();
        return;
    }
    if (g_cover_attempted && strcmp(g_cover_path, track_path) == 0) return;

    drawer_free_cover();
    snprintf(g_cover_path, sizeof(g_cover_path), "%s", track_path);
    g_cover_attempted = true;

    uint16_t * px = NULL;
    uint8_t * src = NULL;
    size_t src_size = 0;
    bool is_jpeg = false;

    if (shelf_cover_load_source(track_path, &src, &src_size, &is_jpeg)) {
        if (is_jpeg) {
            px = (uint16_t *) malloc((size_t) COVER_SIDE * COVER_SIDE * sizeof(uint16_t));
            if (px && !shelf_cover_decode_jpeg_mem(src, src_size, COVER_SIDE, px)) {
                free(px);
                px = NULL;
            }
        }
        free(src);
    }

    if (!px) {
        char sidecar[820];
        if (find_sidecar_cover(track_path, sidecar, sizeof(sidecar))) {
            shelf_image_decode_cover(sidecar, COVER_SIDE, COVER_SIDE, &px, NULL, NULL);
        }
    }

    if (!px) return;

    g_cover_pixels = px;
    memset(&g_cover_dsc, 0, sizeof(g_cover_dsc));
    g_cover_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    g_cover_dsc.header.cf = LV_COLOR_FORMAT_RGB565;
    g_cover_dsc.header.w = COVER_SIDE;
    g_cover_dsc.header.h = COVER_SIDE;
    g_cover_dsc.header.stride = COVER_SIDE * 2;
    g_cover_dsc.data_size = COVER_SIDE * COVER_SIDE * 2;
    g_cover_dsc.data = (const uint8_t *) px;

    lv_image_set_src(g_music_cover_img, &g_cover_dsc);
    lv_obj_remove_flag(g_music_cover_img, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(g_music_cover_icon, LV_OBJ_FLAG_HIDDEN);
}

static void conn_button_state(lv_obj_t * box, lv_obj_t * icon, bool * prev_active,
                              int * prev_vis, bool on, bool busy)
{
    if (!box || !icon) return;
    int vis = (on ? 2 : 0) | (busy ? 1 : 0);
    if (prev_vis && *prev_vis == vis) return;
    if (prev_vis) *prev_vis = vis;
    if (!prev_active || *prev_active != on) {
        if (on) {
            lv_obj_remove_style(box, &g_shelf_styles.btn_icon_circle, 0);
            lv_obj_remove_style(box, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
            lv_obj_add_style(box, &g_drawer_styles.conn_active_teal, 0);
            lv_obj_add_style(box, &g_drawer_styles.conn_pressed_teal, LV_STATE_PRESSED);
        } else {
            lv_obj_remove_style(box, &g_drawer_styles.conn_active_teal, 0);
            lv_obj_remove_style(box, &g_drawer_styles.conn_pressed_teal, LV_STATE_PRESSED);
            lv_obj_add_style(box, &g_shelf_styles.btn_icon_circle, 0);
            lv_obj_add_style(box, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        }
        if (prev_active) *prev_active = on;
    }
    uint32_t col = on ? SHELF_COL_SECONDARY : SHELF_COL_ON_SURFACE_VARIANT;
    lv_obj_set_style_image_recolor(icon, lv_color_hex(col), 0);
    lv_obj_set_style_image_recolor_opa(icon, LV_OPA_COVER, 0);
    lv_obj_set_style_opa(icon, busy ? 120 : LV_OPA_COVER, 0);
}

static void apply_tile_visual(drawer_tile_t * tile, bool on, bool muted)
{
    if (!tile || !tile->box) return;
    if (tile->visual_inited && tile->active == on && tile->muted == muted) return;
    tile->visual_inited = true;
    tile->muted = muted;
    if (tile->active != on) {
        if (on) {
            lv_obj_remove_style(tile->box, &g_shelf_styles.card_md, 0);
            lv_obj_remove_style(tile->box, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
            lv_obj_add_style(tile->box,
                             tile->is_teal ? &g_drawer_styles.tile_active_teal
                                           : &g_drawer_styles.tile_active_audio, 0);
            lv_obj_add_style(tile->box,
                             tile->is_teal ? &g_drawer_styles.tile_pressed_teal
                                           : &g_drawer_styles.tile_pressed_audio,
                             LV_STATE_PRESSED);
        } else {
            lv_obj_remove_style(tile->box, &g_drawer_styles.tile_active_audio, 0);
            lv_obj_remove_style(tile->box, &g_drawer_styles.tile_pressed_audio, LV_STATE_PRESSED);
            lv_obj_remove_style(tile->box, &g_drawer_styles.tile_active_teal, 0);
            lv_obj_remove_style(tile->box, &g_drawer_styles.tile_pressed_teal, LV_STATE_PRESSED);
            lv_obj_add_style(tile->box, &g_shelf_styles.card_md, 0);
            lv_obj_add_style(tile->box, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        }
        tile->active = on;
    }

    uint32_t badge_bg = on ? SHELF_COL_SURFACE_CARD : SHELF_COL_SURFACE_LOW;
    uint32_t icon_fg = on ? (tile->is_teal ? SHELF_COL_SECONDARY : SHELF_COL_PRIMARY)
                          : (muted ? SHELF_COL_ON_SURFACE_MUTED : TILE_ICON_INACTIVE);
    uint32_t title_fg = on ? (tile->is_teal ? SHELF_COL_ON_SECONDARY_CONT : SHELF_COL_ON_PRIMARY_CONTAINER)
                           : (muted ? SHELF_COL_ON_SURFACE_VARIANT : TILE_LABEL_INACTIVE);
    uint32_t state_fg = on ? (tile->is_teal ? SHELF_COL_SECONDARY : SHELF_COL_PRIMARY)
                           : SHELF_COL_ON_SURFACE_MUTED;

    if (tile->glyph_box)
        lv_obj_set_style_bg_color(tile->glyph_box, lv_color_hex(badge_bg), 0);
    if (tile->icon) {
        lv_obj_set_style_image_recolor(tile->icon, lv_color_hex(icon_fg), 0);
        lv_obj_set_style_image_recolor_opa(tile->icon, LV_OPA_COVER, 0);
    }
    if (tile->title)
        lv_obj_set_style_text_color(tile->title, lv_color_hex(title_fg), 0);
    if (tile->state)
        lv_obj_set_style_text_color(tile->state, lv_color_hex(state_fg), 0);
}

static void hold_button_state(bool on)
{
    if (!g_hold_btn || !g_hold_icon) return;
    int vis = on ? 1 : 0;
    if (g_hold_vis_state == vis) return;
    g_hold_vis_state = vis;
    if (g_hold_active != on) {
        if (on) {
            lv_obj_remove_style(g_hold_btn, &g_shelf_styles.btn_icon_circle, 0);
            lv_obj_remove_style(g_hold_btn, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
            lv_obj_add_style(g_hold_btn, &g_drawer_styles.conn_active_amber, 0);
            lv_obj_add_style(g_hold_btn, &g_drawer_styles.conn_pressed_amber, LV_STATE_PRESSED);
        } else {
            lv_obj_remove_style(g_hold_btn, &g_drawer_styles.conn_active_amber, 0);
            lv_obj_remove_style(g_hold_btn, &g_drawer_styles.conn_pressed_amber, LV_STATE_PRESSED);
            lv_obj_add_style(g_hold_btn, &g_shelf_styles.btn_icon_circle, 0);
            lv_obj_add_style(g_hold_btn, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        }
        g_hold_active = on;
    }
    uint32_t col = on ? SHELF_COL_WARNING : SHELF_COL_ON_SURFACE_VARIANT;
    lv_obj_set_style_image_recolor(g_hold_icon, lv_color_hex(col), 0);
    lv_obj_set_style_image_recolor_opa(g_hold_icon, LV_OPA_COVER, 0);
}

static void update_slider_visual(drawer_slider_t * s, int v, int max_cap)
{
    if (!s || !s->slider) return;
    int warn = 0;
    int muted = (v == 0) ? 1 : 0;
    if (s->kind == 0) {
        if (v > 85 || (max_cap >= 50 && max_cap < 100 && v >= max_cap))
            warn = 1;
        if (s->icon && (muted != s->last_muted || warn != s->last_warn)) {
            if (muted != s->last_muted)
                shelf_icon_set(s->icon, muted ? "volume_off" : "volume_up");
            uint32_t icol = warn ? SHELF_COL_WARNING : SHELF_COL_ON_SURFACE_VARIANT;
            lv_obj_set_style_image_recolor(s->icon, lv_color_hex(icol), 0);
            lv_obj_set_style_image_recolor_opa(s->icon, LV_OPA_COVER, 0);
        }
        s->last_muted = muted;
    }
    if (warn != s->last_warn) {
        s->last_warn = warn;
        uint32_t acc = warn ? SHELF_COL_WARNING : s->base_accent;
        lv_obj_set_style_bg_color(s->slider, lv_color_hex(acc), LV_PART_INDICATOR);
        lv_obj_set_style_border_color(s->slider, lv_color_hex(acc), LV_PART_KNOB);
        if (s->value) {
            lv_obj_set_style_text_color(s->value,
                lv_color_hex(warn ? SHELF_COL_WARNING : SHELF_COL_ON_SURFACE), 0);
        }
    }
}

static void update_notify_count(void)
{
    if (!g_notify_count) return;
    int cnt = shelf_notify_ui_count();
    if (cnt == g_last_notify_cnt) return;
    g_last_notify_cnt = cnt;
    char buf[32];
    snprintf(buf, sizeof(buf), "%d 条通知", cnt);
    lv_label_set_text(g_notify_count, buf);
    if (g_notify_clear_btn)
        shelf_ui_set_disabled(g_notify_clear_btn, cnt == 0);
}

static void refresh_states(void)
{
    g_last_refresh = lv_tick_get();
    shelf_audioc_state_t st;
    memset(&st, 0, sizeof(st));
    shelf_audioc_read_state(&st);

    bool on[TILE_COUNT];
    char state_text[TILE_COUNT][24];
    bool tone_on = st.tone_mode == SHELF_TONE_PEQ ? st.peq_enabled :
                   st.tone_mode == SHELF_TONE_MSEB ? st.mseb_enabled : st.eq_enabled;
    on[TILE_EQ] = tone_on;
    snprintf(state_text[TILE_EQ], sizeof(state_text[TILE_EQ]), "%s", tone_on ? "开启" : "关闭");

    on[TILE_FADE] = st.fade_enabled;
    if (st.fade_enabled) snprintf(state_text[TILE_FADE], sizeof(state_text[TILE_FADE]), "%d ms", st.fade_ms);
    else snprintf(state_text[TILE_FADE], sizeof(state_text[TILE_FADE]), "关闭");

    on[TILE_BASS] = st.bass_enabled;
    if (st.bass_enabled) snprintf(state_text[TILE_BASS], sizeof(state_text[TILE_BASS]), "%d%%", st.bass_level);
    else snprintf(state_text[TILE_BASS], sizeof(state_text[TILE_BASS]), "关闭");

    on[TILE_HAAS] = st.haas_enabled;
    if (st.haas_enabled) snprintf(state_text[TILE_HAAS], sizeof(state_text[TILE_HAAS]), "%d%%", st.haas_level);
    else snprintf(state_text[TILE_HAAS], sizeof(state_text[TILE_HAAS]), "关闭");

    on[TILE_CROSSFEED] = st.crossfeed_enabled;
    if (st.crossfeed_enabled) snprintf(state_text[TILE_CROSSFEED], sizeof(state_text[TILE_CROSSFEED]), "%d%%", st.crossfeed);
    else snprintf(state_text[TILE_CROSSFEED], sizeof(state_text[TILE_CROSSFEED]), "关闭");

    on[TILE_ANTI] = st.anti_enabled;
    if (st.anti_enabled) snprintf(state_text[TILE_ANTI], sizeof(state_text[TILE_ANTI]), "%d%%", st.anti_level);
    else snprintf(state_text[TILE_ANTI], sizeof(state_text[TILE_ANTI]), "关闭");

    on[TILE_WIDTH] = st.width_enabled;
    if (st.width_enabled) snprintf(state_text[TILE_WIDTH], sizeof(state_text[TILE_WIDTH]), "%d%%", st.width_pct);
    else snprintf(state_text[TILE_WIDTH], sizeof(state_text[TILE_WIDTH]), "关闭");

    bool out_usb = strcmp(st.output, "usb_dac") == 0;
    bool out_bt = strcmp(st.output, "bluetooth") == 0;
    if (out_usb) {
        on[TILE_OUTPUT] = true;
        snprintf(state_text[TILE_OUTPUT], sizeof(state_text[TILE_OUTPUT]), "USB DAC");
    } else if (out_bt) {
        on[TILE_OUTPUT] = true;
        snprintf(state_text[TILE_OUTPUT], sizeof(state_text[TILE_OUTPUT]), "蓝牙输出");
    } else if (st.usb_dac) {
        on[TILE_OUTPUT] = false;
        snprintf(state_text[TILE_OUTPUT], sizeof(state_text[TILE_OUTPUT]), "内置输出");
    } else {
        /* Active ready state when no USB DAC is attached; tapping jumps to audio settings. */
        on[TILE_OUTPUT] = true;
        snprintf(state_text[TILE_OUTPUT], sizeof(state_text[TILE_OUTPUT]), "内置输出");
    }

    for (int i = 0; i < TILE_COUNT; i++) {
        apply_tile_visual(&g_tiles[i], on[i], false);
        if (g_tiles[i].state && strcmp(g_tiles[i].last_state, state_text[i]) != 0) {
            snprintf(g_tiles[i].last_state, sizeof(g_tiles[i].last_state), "%.23s", state_text[i]);
            lv_label_set_text(g_tiles[i].state, state_text[i]);
        }
    }

    g_vol_max_cap = (st.max_volume >= 50 && st.max_volume <= 100) ? st.max_volume : 100;

    g_syncing = true;
    if (g_sliders[0].slider) {
        int vol = st.volume;
        if (vol < 0) vol = 0;
        if (vol > g_vol_max_cap) vol = g_vol_max_cap;
        if (!lv_obj_has_state(g_sliders[0].slider, LV_STATE_PRESSED) &&
            (int) lv_slider_get_value(g_sliders[0].slider) != vol)
            lv_slider_set_value(g_sliders[0].slider, vol, LV_ANIM_OFF);
        int cur_v = (int) lv_slider_get_value(g_sliders[0].slider);
        if (cur_v != g_sliders[0].last_val) {
            g_sliders[0].last_val = cur_v;
            char buf[16];
            snprintf(buf, sizeof(buf), "%d%%", cur_v);
            if (g_sliders[0].value) lv_label_set_text(g_sliders[0].value, buf);
        }
        update_slider_visual(&g_sliders[0], cur_v, g_vol_max_cap);
    }
    if (g_sliders[1].slider) {
        int bright = shelf_power_brightness_get();
        if (!lv_obj_has_state(g_sliders[1].slider, LV_STATE_PRESSED) &&
            (int) lv_slider_get_value(g_sliders[1].slider) != bright)
            lv_slider_set_value(g_sliders[1].slider, bright, LV_ANIM_OFF);
        int cur_b = (int) lv_slider_get_value(g_sliders[1].slider);
        if (cur_b != g_sliders[1].last_val) {
            g_sliders[1].last_val = cur_b;
            char buf[16];
            snprintf(buf, sizeof(buf), "%d%%", cur_b);
            if (g_sliders[1].value) lv_label_set_text(g_sliders[1].value, buf);
            update_slider_visual(&g_sliders[1], cur_b, 100);
        }
    }
    g_syncing = false;

    shelf_audio_state_t mst;
    memset(&mst, 0, sizeof(mst));
    bool have_music = shelf_audio_read_state(&mst);
    const char * title = (have_music && mst.title[0]) ? mst.title : "未播放";
    if (g_music_title && strcmp(g_last_music_title, title) != 0) {
        snprintf(g_last_music_title, sizeof(g_last_music_title), "%s", title);
        lv_label_set_text(g_music_title, title);
    }

    char sub[224];
    if (have_music && mst.artist[0]) {
        if (mst.state == SHELF_AUDIO_PLAYING)
            snprintf(sub, sizeof(sub), "%s · 正在播放", mst.artist);
        else if (mst.state == SHELF_AUDIO_PAUSED)
            snprintf(sub, sizeof(sub), "%s · 已暂停", mst.artist);
        else
            snprintf(sub, sizeof(sub), "%s", mst.artist);
    } else if (have_music && mst.state == SHELF_AUDIO_PLAYING) {
        snprintf(sub, sizeof(sub), "正在播放 · 点击打开音乐");
    } else if (have_music && mst.state == SHELF_AUDIO_PAUSED) {
        snprintf(sub, sizeof(sub), "已暂停 · 点击打开音乐");
    } else {
        snprintf(sub, sizeof(sub), "未播放 · 点击打开音乐");
    }
    if (g_music_sub && strcmp(g_last_music_sub, sub) != 0) {
        snprintf(g_last_music_sub, sizeof(g_last_music_sub), "%s", sub);
        lv_label_set_text(g_music_sub, sub);
    }

    int is_playing = (have_music && mst.state == SHELF_AUDIO_PLAYING) ? 1 : 0;
    if (g_play_icon && is_playing != g_last_music_playing) {
        g_last_music_playing = is_playing;
        shelf_icon_set(g_play_icon, is_playing ? "pause_fill" : "play_arrow_fill");
        lv_obj_set_style_image_recolor(g_play_icon, lv_color_hex(SHELF_COL_ON_PRIMARY), 0);
        lv_obj_set_style_image_recolor_opa(g_play_icon, LV_OPA_COVER, 0);
    }

    drawer_sync_cover(have_music ? mst.path : NULL);

    hold_button_state(shelf_keys_is_hold());

    shelf_wifi_state_t wifi;
    shelf_wifi_get_state(&wifi);
    conn_button_state(g_wifi_btn, g_wifi_icon, &g_wifi_active, &g_wifi_vis_state, wifi.enabled, wifi.busy);
    shelf_bt_state_t bt;
    shelf_bt_get_state(&bt);
    conn_button_state(g_bt_btn, g_bt_icon, &g_bt_active, &g_bt_vis_state, bt.enabled, bt.busy);

    if (g_tab == 1) update_notify_count();
}

static void tile_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int id = (int) (intptr_t) lv_event_get_user_data(e);
    shelf_audioc_state_t st;
    memset(&st, 0, sizeof(st));
    shelf_audioc_read_state(&st);
    switch (id) {
    case TILE_EQ:
        if (st.tone_mode == SHELF_TONE_PEQ)
            shelf_audioc_command("peq %s", st.peq_enabled ? "off" : "on");
        else if (st.tone_mode == SHELF_TONE_MSEB)
            shelf_audioc_command("mseb %s", st.mseb_enabled ? "off" : "on");
        else
            shelf_audioc_command("eq %s", st.eq_enabled ? "off" : "on");
        break;
    case TILE_FADE:
        shelf_audioc_command("fade %s", st.fade_enabled ? "off" : "on");
        break;
    case TILE_BASS:
        shelf_audioc_command("bass %s", st.bass_enabled ? "off" : "on");
        break;
    case TILE_HAAS:
        shelf_audioc_command("haas %s", st.haas_enabled ? "off" : "on");
        break;
    case TILE_CROSSFEED:
        shelf_audioc_command("crossfeed %s", st.crossfeed_enabled ? "off" : "on");
        break;
    case TILE_ANTI:
        shelf_audioc_command("anti %s", st.anti_enabled ? "off" : "on");
        break;
    case TILE_WIDTH:
        shelf_audioc_command("width %s", st.width_enabled ? "off" : "on");
        break;
    case TILE_OUTPUT:
        if (st.usb_dac) {
            const char * target = strcmp(st.output, "usb_dac") == 0 ? "internal" : "usb_dac";
            shelf_audioc_command("set_output %s", target);
        } else {
            shelf_ui_open_settings_page("audio");
            return;
        }
        break;
    default:
        break;
    }
    refresh_states();
}

static void slider_changed_cb(lv_event_t * e)
{
    drawer_slider_t * s = (drawer_slider_t *) lv_event_get_user_data(e);
    if (!s || !s->slider || g_syncing) return;
    int v = (int) lv_slider_get_value(s->slider);
    if (s->kind == 0 && g_vol_max_cap >= 50 && g_vol_max_cap < 100 && v > g_vol_max_cap) {
        v = g_vol_max_cap;
        g_syncing = true;
        lv_slider_set_value(s->slider, v, LV_ANIM_OFF);
        g_syncing = false;
    }
    s->last_val = v;
    char buf[16];
    snprintf(buf, sizeof(buf), "%d%%", v);
    if (s->value) lv_label_set_text(s->value, buf);
    update_slider_visual(s, v, s->kind == 0 ? g_vol_max_cap : 100);
    if (s->kind == 0)
        shelf_audioc_command("set_volume %d", v);
    else
        shelf_power_brightness_set(v);
}

static lv_obj_t * make_slider_row(lv_obj_t * parent, int y, const char * icon,
                                  const char * title, uint32_t accent, int kind,
                                  int initial)
{
    lv_obj_t * row = shelf_ui_box(parent, INNER_X, y, INNER_W, SLIDER_H);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_GESTURE_BUBBLE);

    drawer_slider_t * s = &g_sliders[kind];
    s->kind = kind;
    s->base_accent = accent ? accent : SHELF_COL_PRIMARY;
    s->row = row;
    s->last_val = initial;
    s->last_warn = -1;
    s->last_muted = -1;

    /* Header strip cleanly above the track — text is never bisected by fill. */
    s->icon = shelf_ui_icon(row, icon, 2, 2, 18, SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_clear_flag(s->icon, LV_OBJ_FLAG_CLICKABLE);

    s->title = shelf_ui_label(row, title, SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(s->title, 26, 2);
    lv_obj_clear_flag(s->title, LV_OBJ_FLAG_CLICKABLE);

    char buf[16];
    snprintf(buf, sizeof(buf), "%d%%", initial);
    s->value = shelf_ui_label(row, buf, SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
    lv_obj_set_style_text_align(s->value, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(s->value, INNER_W - 84, 2);
    lv_obj_set_width(s->value, 82);
    lv_obj_clear_flag(s->value, LV_OBJ_FLAG_CLICKABLE);

    /* Sleek 24px pill track with crisp circular handle cap (visible even at 0%). */
    int min_v = (kind == 1) ? 5 : 0;
    s->slider = lv_slider_create(row);
    lv_obj_remove_style_all(s->slider);
    lv_obj_clear_flag(s->slider, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_pos(s->slider, SLIDER_TRACK_INSET, SLIDER_TRACK_Y);
    lv_obj_set_size(s->slider, INNER_W - SLIDER_TRACK_INSET * 2, SLIDER_TRACK_H);
    lv_obj_set_ext_click_area(s->slider, 12);
    lv_slider_set_range(s->slider, min_v, 100);

    int rad = SLIDER_TRACK_H / 2;
    lv_obj_set_style_bg_color(s->slider, lv_color_hex(SHELF_COL_SURFACE_CONTAINER), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s->slider, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(s->slider, rad, LV_PART_MAIN);
    lv_obj_set_style_border_width(s->slider, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(s->slider, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), LV_PART_MAIN);

    lv_obj_set_style_bg_color(s->slider, lv_color_hex(s->base_accent), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(s->slider, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(s->slider, rad, LV_PART_INDICATOR);

    lv_obj_set_style_bg_color(s->slider, lv_color_hex(SHELF_COL_SURFACE_CARD), LV_PART_KNOB);
    lv_obj_set_style_bg_opa(s->slider, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_radius(s->slider, SHELF_RAD_PILL, LV_PART_KNOB);
    lv_obj_set_style_border_width(s->slider, 2, LV_PART_KNOB);
    lv_obj_set_style_border_color(s->slider, lv_color_hex(s->base_accent), LV_PART_KNOB);
    lv_obj_set_style_pad_all(s->slider, 0, LV_PART_KNOB);

    lv_slider_set_value(s->slider, initial < min_v ? min_v : initial, LV_ANIM_OFF);
    lv_obj_add_event_cb(s->slider, slider_changed_cb, LV_EVENT_VALUE_CHANGED, s);

    update_slider_visual(s, initial, 100);
    return row;
}

static void build_tiles(lv_obj_t * panel)
{
    for (int i = 0; i < TILE_COUNT; i++) {
        int col = i % 4;
        int row = i / 4;
        int x = TILE_X0 + col * TILE_COL_PITCH;
        int y = TILE_Y0 + row * TILE_ROW_PITCH;

        lv_obj_t * box = shelf_ui_box(panel, x, y, TILE_W, TILE_H);
        lv_obj_add_flag(box, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(box, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_style(box, &g_shelf_styles.card_md, 0);
        lv_obj_add_style(box, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        lv_obj_add_event_cb(box, tile_clicked_cb, LV_EVENT_SHORT_CLICKED, (void *) (intptr_t) i);

        g_tiles[i].box = box;
        g_tiles[i].is_teal = (i == TILE_OUTPUT);
        g_tiles[i].active = false;

        lv_obj_t * gb = shelf_ui_box(box, 12, 10, 34, 34);
        lv_obj_clear_flag(gb, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(gb, lv_color_hex(SHELF_COL_SURFACE_LOW), 0);
        lv_obj_set_style_bg_opa(gb, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(gb, 17, 0);
        g_tiles[i].glyph_box = gb;
        g_tiles[i].icon = shelf_ui_icon(gb, tile_icons[i], 6, 6, 22, TILE_ICON_INACTIVE);

        lv_obj_t * title = shelf_ui_label(box, tile_titles[i], SHELF_FONT_BODY, TILE_LABEL_INACTIVE);
        lv_obj_set_pos(title, 12, 50);
        lv_obj_set_size(title, 76, 18);
        lv_label_set_long_mode(title, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_clear_flag(title, LV_OBJ_FLAG_CLICKABLE);
        g_tiles[i].title = title;

        lv_obj_t * state = shelf_ui_label(box, "关闭", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(state, 12, 71);
        lv_obj_set_size(state, 76, 16);
        lv_label_set_long_mode(state, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_clear_flag(state, LV_OBJ_FLAG_CLICKABLE);
        g_tiles[i].state = state;
    }
}

static void music_card_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_drawer_close();
    int idx = shelf_app_find("music");
    if (idx >= 0 && g_open_app) g_open_app(idx);
}

static void transport_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    const char * cmd = (const char *) lv_event_get_user_data(e);
    if (cmd) shelf_audio_command("%s", cmd);
}

static void build_music_card(lv_obj_t * panel)
{
    lv_obj_t * card = shelf_ui_box(panel, INNER_X, MUSIC_CARD_Y, INNER_W, MUSIC_CARD_H);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(card, &g_shelf_styles.card, 0);
    lv_obj_add_style(card, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_event_cb(card, music_card_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_music_card = card;

    /* 56x56 album cover slot with Terracotta Soft music-note fallback */
    g_music_cover_box = shelf_ui_box(card, 16, 16, COVER_SIDE, COVER_SIDE);
    lv_obj_clear_flag(g_music_cover_box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_music_cover_box, lv_color_hex(SHELF_COL_PRIMARY_CONTAINER), 0);
    lv_obj_set_style_bg_opa(g_music_cover_box, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_music_cover_box, 14, 0);
    lv_obj_set_style_border_width(g_music_cover_box, 1, 0);
    lv_obj_set_style_border_color(g_music_cover_box, lv_color_hex(TILE_AUDIO_BORDER), 0);
    lv_obj_set_style_clip_corner(g_music_cover_box, true, 0);

    g_music_cover_icon = shelf_ui_icon(g_music_cover_box, "music_note",
                                       (COVER_SIDE - 26) / 2, (COVER_SIDE - 26) / 2,
                                       26, SHELF_COL_PRIMARY);

    g_music_cover_img = lv_image_create(g_music_cover_box);
    lv_obj_remove_style_all(g_music_cover_img);
    lv_obj_set_pos(g_music_cover_img, 0, 0);
    lv_obj_set_size(g_music_cover_img, COVER_SIDE, COVER_SIDE);
    lv_image_set_inner_align(g_music_cover_img, LV_IMAGE_ALIGN_COVER);
    lv_obj_clear_flag(g_music_cover_img, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(g_music_cover_img, LV_OBJ_FLAG_HIDDEN);

    g_music_title = shelf_ui_label(card, "未播放", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_label_set_long_mode(g_music_title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(g_music_title, 86, 18);
    lv_obj_set_size(g_music_title, 314, 26);
    lv_obj_clear_flag(g_music_title, LV_OBJ_FLAG_CLICKABLE);

    g_music_sub = shelf_ui_label(card, "未播放 · 点击打开音乐", SHELF_FONT_BODY,
                                 SHELF_COL_ON_SURFACE_VARIANT);
    lv_label_set_long_mode(g_music_sub, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(g_music_sub, 86, 48);
    lv_obj_set_size(g_music_sub, 314, 20);
    lv_obj_clear_flag(g_music_sub, LV_OBJ_FLAG_CLICKABLE);

    shelf_ui_divider(card, 16, 84, INNER_W - 32, false);

    /* Centered >=48px transport controls: Prev (48x48), Play/Pause (88x48), Next (48x48) */
    lv_obj_t * prev_btn = shelf_ui_button(card, 108, 94, 48, 48,
                                          SHELF_BTN_ICON_TONAL, "skip_previous_fill", NULL,
                                          transport_cb, (void *) "prev");
    if (lv_obj_get_child_count(prev_btn) > 0) {
        lv_obj_t * ic = lv_obj_get_child(prev_btn, 0);
        lv_obj_set_style_image_recolor(ic, lv_color_hex(SHELF_COL_ON_SURFACE), 0);
    }

    lv_obj_t * play_btn = shelf_ui_button(card, 164, 94, 88, 48,
                                          SHELF_BTN_FILLED, "play_arrow_fill", NULL,
                                          transport_cb, (void *) "toggle");
    g_play_icon = lv_obj_get_child_count(play_btn) > 0 ? lv_obj_get_child(play_btn, 0) : NULL;

    lv_obj_t * next_btn = shelf_ui_button(card, 260, 94, 48, 48,
                                          SHELF_BTN_ICON_TONAL, "skip_next_fill", NULL,
                                          transport_cb, (void *) "next");
    if (lv_obj_get_child_count(next_btn) > 0) {
        lv_obj_t * ic = lv_obj_get_child(next_btn, 0);
        lv_obj_set_style_image_recolor(ic, lv_color_hex(SHELF_COL_ON_SURFACE), 0);
    }
}

static void backdrop_cb(lv_event_t * e)
{
    (void) e;
    shelf_drawer_close();
}

static void panel_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
}

static void drawer_gesture_cb(lv_event_t * e)
{
    lv_indev_t * indev = lv_event_get_indev(e);
    if (!indev) return;
    if (lv_indev_get_gesture_dir(indev) == LV_DIR_TOP)
        shelf_drawer_close();
}

static void close_anim_done(lv_anim_t * a)
{
    (void) a;
    if (!g_open) {
        if (g_root) lv_obj_add_flag(g_root, LV_OBJ_FLAG_HIDDEN);
        if (g_notify_list) lv_obj_clean(g_notify_list);
        drawer_free_blur();
        drawer_free_cover();
    }
}

static void seg_tab_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int index = (int) (intptr_t) lv_event_get_user_data(e);
    drawer_show_tab(index, true);
}

static void drawer_close_btn_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_drawer_close();
}

static void notify_close_cb(void)
{
    shelf_drawer_close();
}

static void notify_clear_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (shelf_notify_ui_count() == 0) return;
    shelf_notify_clear_all();
    shelf_notify_ui_update();
    update_notify_count();
}

static void drawer_show_tab(int tab, bool animate_tabs)
{
    if (tab < 0 || tab > 1) tab = 0;
    bool notify = tab != 0;
    g_tab = tab;
    shelf_log("drawer: tab %s", notify ? "notify" : "control");

    shelf_ui_seg_tabs_set_active(&g_tabs, tab, animate_tabs);

    for (int i = 0; i < TILE_COUNT; i++) {
        if (!g_tiles[i].box) continue;
        if (notify) lv_obj_add_flag(g_tiles[i].box, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(g_tiles[i].box, LV_OBJ_FLAG_HIDDEN);
    }
    for (int i = 0; i < 2; i++) {
        if (!g_sliders[i].row) continue;
        if (notify) lv_obj_add_flag(g_sliders[i].row, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(g_sliders[i].row, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_music_card) {
        if (notify) lv_obj_add_flag(g_music_card, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(g_music_card, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_notify_page) {
        if (notify) {
            lv_obj_remove_flag(g_notify_page, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(g_notify_page);
        } else {
            lv_obj_add_flag(g_notify_page, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (notify) {
        if (g_notify_list)
            shelf_notify_ui_embed(g_notify_list, notify_close_cb);
        update_notify_count();
    } else {
        shelf_notify_ui_embed_close();
    }
}

static void drawer_build_notify_page(void)
{
    g_notify_page = shelf_ui_box(g_panel, 0, NOTIFY_PAGE_Y, PANEL_W, NOTIFY_PAGE_H);

    g_notify_count = shelf_ui_label(g_notify_page, "0 条通知", SHELF_FONT_BODY,
                                    SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_set_pos(g_notify_count, 20, 14);

    g_notify_clear_btn = shelf_ui_button(g_notify_page, PANEL_W - INNER_X - 118, 2, 118, 44,
                                         SHELF_BTN_SECONDARY, "delete_sweep", "全部清除",
                                         notify_clear_cb, NULL);
    shelf_ui_set_disabled(g_notify_clear_btn, shelf_notify_ui_count() == 0);

    g_notify_list = shelf_ui_scroll_col(g_notify_page, INNER_X, 56, INNER_W, NOTIFY_PAGE_H - 60);

    lv_obj_add_flag(g_notify_page, LV_OBJ_FLAG_HIDDEN);
    update_notify_count();
}

static void hold_quick_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    bool locked = shelf_keys_toggle_hold();
    shelf_lockscreen_update(NULL);
    refresh_states();
    shelf_ui_show_toast(locked ? "按键已锁定 (HOLD)" : "按键锁定已解除");
}

static void wifi_quick_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_wifi_state_t st;
    shelf_wifi_get_state(&st);
    if (!st.busy) shelf_wifi_set_enabled(!st.enabled);
    refresh_states();
}

static void bt_quick_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_bt_state_t st;
    shelf_bt_get_state(&st);
    if (!st.busy) shelf_bt_set_enabled(!st.enabled);
    refresh_states();
}

static void drawer_build(void)
{
    init_drawer_styles();

    g_root = shelf_ui_box(lv_layer_top(), 0, 0, SHELF_W, SHELF_H);
    lv_obj_add_flag(g_root, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_root, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_root, backdrop_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(g_root, drawer_gesture_cb, LV_EVENT_GESTURE, NULL);

    g_bg_img = lv_image_create(g_root);
    lv_obj_remove_style_all(g_bg_img);
    lv_obj_set_pos(g_bg_img, 0, 0);
    lv_obj_set_size(g_bg_img, SHELF_W, SHELF_H);
    lv_obj_clear_flag(g_bg_img, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    /* Luminous Warm Alabaster frost veil (never dark muddy grey) */
    g_scrim = shelf_ui_box(g_root, 0, 0, SHELF_W, SHELF_H);
    lv_obj_clear_flag(g_scrim, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_scrim, lv_color_hex(BLUR_TINT_RGB), 0);
    lv_obj_set_style_bg_opa(g_scrim, 28, 0);

    g_panel = shelf_ui_box(g_root, PANEL_X, PANEL_Y, PANEL_W, PANEL_H);
    lv_obj_add_flag(g_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_panel, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(g_panel, &g_drawer_styles.panel, 0);
    lv_obj_set_style_clip_corner(g_panel, true, 0);
    lv_obj_add_event_cb(g_panel, panel_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(g_panel, drawer_gesture_cb, LV_EVENT_GESTURE, NULL);

    /* Top grab handle cleanly isolated at y=12 above the y=28 header row */
    lv_obj_t * handle = shelf_ui_box(g_panel, (PANEL_W - 44) / 2, GRAB_Y, 44, 4);
    lv_obj_clear_flag(handle, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(handle, lv_color_hex(SHELF_COL_OUTLINE), 0);
    lv_obj_set_style_bg_opa(handle, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(handle, 2, 0);

    /* Header row (y=28..76): M3 segmented capsule tabs + 48x48 HOLD / WiFi / BT / Close */
    static const char * const tab_labels[2] = { "控制", "通知" };
    shelf_ui_seg_tabs_create(&g_tabs, g_panel, INNER_X, HEADER_Y, 192, HEADER_H,
                             tab_labels, 2, 0, true, seg_tab_cb);

    g_hold_btn = shelf_ui_button(g_panel, 216, HEADER_Y, 48, 48,
                                 SHELF_BTN_ICON_CIRCLE, "lock", NULL,
                                 hold_quick_cb, NULL);
    g_hold_icon = lv_obj_get_child_count(g_hold_btn) > 0 ? lv_obj_get_child(g_hold_btn, 0) : NULL;
    g_hold_active = false;
    g_hold_vis_state = -1;

    g_wifi_btn = shelf_ui_button(g_panel, 272, HEADER_Y, 48, 48,
                                 SHELF_BTN_ICON_CIRCLE, "wifi", NULL,
                                 wifi_quick_cb, NULL);
    g_wifi_icon = lv_obj_get_child_count(g_wifi_btn) > 0 ? lv_obj_get_child(g_wifi_btn, 0) : NULL;
    g_wifi_active = false;

    g_bt_btn = shelf_ui_button(g_panel, 328, HEADER_Y, 48, 48,
                               SHELF_BTN_ICON_CIRCLE, "bluetooth", NULL,
                               bt_quick_cb, NULL);
    g_bt_icon = lv_obj_get_child_count(g_bt_btn) > 0 ? lv_obj_get_child(g_bt_btn, 0) : NULL;
    g_bt_active = false;

    shelf_ui_button(g_panel, 384, HEADER_Y, 48, 48,
                    SHELF_BTN_ICON_CIRCLE, "close", NULL,
                    drawer_close_btn_cb, NULL);

    build_tiles(g_panel);
    make_slider_row(g_panel, SLIDER_VOL_Y, "volume_up", "系统音量",
                    SHELF_COL_PRIMARY, 0, 60);
    make_slider_row(g_panel, SLIDER_BRI_Y, "brightness_6", "屏幕亮度",
                    SHELF_COL_INK_PILL, 1, shelf_power_brightness_get());
    build_music_card(g_panel);
    drawer_build_notify_page();

    g_hint = shelf_ui_label(g_panel, "上滑或点击空白收起", SHELF_FONT_CAPTION,
                            SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(g_hint, INNER_X, HINT_Y);
    lv_obj_set_width(g_hint, INNER_W);
    lv_obj_set_style_text_align(g_hint, LV_TEXT_ALIGN_CENTER, 0);

    drawer_show_tab(0, false);
    lv_obj_add_flag(g_root, LV_OBJ_FLAG_HIDDEN);
}

void shelf_drawer_init(shelf_drawer_open_app_cb open_app)
{
    g_open_app = open_app;
    g_open = false;
    g_root = NULL;
    g_bg_img = NULL;
    g_scrim = NULL;
    g_panel = NULL;
    g_hint = NULL;
    g_music_card = NULL;
    g_music_cover_box = NULL;
    g_music_cover_icon = NULL;
    g_music_cover_img = NULL;
    g_music_title = NULL;
    g_music_sub = NULL;
    g_play_icon = NULL;
    g_hold_btn = NULL;
    g_hold_icon = NULL;
    g_hold_active = false;
    g_hold_vis_state = -1;
    g_wifi_btn = NULL;
    g_wifi_icon = NULL;
    g_wifi_active = false;
    g_wifi_vis_state = -1;
    g_bt_btn = NULL;
    g_bt_icon = NULL;
    g_bt_active = false;
    g_bt_vis_state = -1;
    g_last_notify_cnt = -1;
    g_vol_max_cap = 100;
    g_last_music_title[0] = '\0';
    g_last_music_sub[0] = '\0';
    g_last_music_playing = -1;
    memset(&g_tabs, 0, sizeof(g_tabs));
    g_notify_page = NULL;
    g_notify_list = NULL;
    g_notify_count = NULL;
    g_notify_clear_btn = NULL;
    g_tab = 0;
    memset(g_sliders, 0, sizeof(g_sliders));
    memset(g_tiles, 0, sizeof(g_tiles));
    memset(&g_blur_dsc, 0, sizeof(g_blur_dsc));
    g_blur_pixels = NULL;
    memset(&g_cover_dsc, 0, sizeof(g_cover_dsc));
    g_cover_pixels = NULL;
    g_cover_path[0] = '\0';
    g_cover_attempted = false;
    drawer_build();
}

void shelf_drawer_update(void)
{
    if (!g_open || !g_root) return;
    uint32_t now = lv_tick_get();
    if (now - g_last_refresh < 300) return;
    refresh_states();
}

static void drawer_open_ex(int tab)
{
    if (!g_root) return;
    bool was_open = g_open;
    if (!was_open) {
        g_open = true;
        drawer_build_blur();
        refresh_states();
        lv_obj_remove_flag(g_root, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(g_root);
        shelf_anim_opa(g_root, LV_OPA_TRANSP, LV_OPA_COVER, SHELF_ANIM_TAB_MS, NULL);
        lv_obj_set_y(g_panel, -PANEL_H - 20);
        shelf_anim_move_y(g_panel, PANEL_Y, SHELF_ANIM_SHEET_MS, NULL);
    }
    drawer_show_tab(tab, was_open);
}

void shelf_drawer_open(void)
{
    drawer_open_ex(0);
}

void shelf_drawer_open_notifications(void)
{
    drawer_open_ex(1);
}

void shelf_drawer_close(void)
{
    if (!g_open) return;
    g_open = false;
    if (g_tab == 1) shelf_notify_ui_embed_close();
    if (!g_root) return;
    shelf_anim_opa(g_root, LV_OPA_COVER, LV_OPA_TRANSP, SHELF_ANIM_TAB_MS, NULL);
    shelf_anim_move_y(g_panel, -PANEL_H - 20, SHELF_ANIM_TAB_MS, close_anim_done);
}

bool shelf_drawer_is_open(void)
{
    return g_open;
}
