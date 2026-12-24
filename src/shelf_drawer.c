/* Pull-down quick control & notification center with a theme-adaptive frosted
 * blurred backdrop ("Tactile Acoustic Material" design system).
 *
 * The backdrop is a downsampled, multi-pass box-blurred snapshot of the active
 * screen blended cleanly toward the active theme's blur_tint_rgb/pct/darken_pct
 * with spatial dithering. Both the blur buffer and the mini-card album cover
 * buffer are freed immediately when the drawer closes (64 MB RAM budget). */
#include "shelf_drawer.h"
#include "shelf_blur.h"
#include "shelf_theme.h"
#include "shelf_ui_kit.h"
#include "shelf_services.h"
#include "shelf_audio.h"
#include "shelf_audioc.h"
#include "shelf_cover.h"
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

#define NOTIFY_PAGE_Y   88
#define NOTIFY_PAGE_H   508

#define TILE_W          98
#define TILE_H          96
#define TILE_GAP_X      8
#define TILE_GAP_Y      10
#define TILE_X0         INNER_X
#define TILE_Y0         4
#define TILE_COL_PITCH  (TILE_W + TILE_GAP_X)
#define TILE_ROW_PITCH  (TILE_H + TILE_GAP_Y)

#define SLIDER_H           56
#define SLIDER_TRACK_H     24
#define SLIDER_TRACK_Y     28
#define SLIDER_TRACK_INSET 12
#define SLIDER_TRACK_W     (INNER_W - SLIDER_TRACK_INSET * 2)
#define SLIDER_VOL_Y       218
#define SLIDER_BRI_Y       284

#define MUSIC_CARD_Y    354
#define MUSIC_CARD_H    152
#define MUSIC_INFO_H    84
#define COVER_SIDE      56

#define FOOTER_Y        596
#define FOOTER_H        40

#define EDGE_TOP_MAX_Y  40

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
    lv_obj_t * val_pill;
    lv_obj_t * value;
    lv_obj_t * cap_tick;
    bool       dragging;
    bool       cap_nudged;
    int        last_val;
    int        last_warn;
    int        last_muted;
} drawer_slider_t;

typedef struct {
    int8_t     state; /* 0=idle 1=armed 2=active 3=cancelled */
    lv_point_t start_pt;
    int32_t    last_y;
    uint32_t   last_tick;
    int32_t    vy;
} edge_drag_t;

typedef struct {
    bool       active;
    bool       locked;
    bool       from_backdrop;
    lv_point_t start_pt;
    int32_t    last_y;
    uint32_t   last_tick;
    int32_t    vy;
} pullup_drag_t;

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
static bool g_has_blur;
static lv_obj_t * g_root;
static lv_obj_t * g_bg_img;
static lv_obj_t * g_scrim;
static lv_obj_t * g_panel;
static lv_obj_t * g_handle;
static lv_obj_t * g_page_clip;
static lv_obj_t * g_control_page;
static lv_obj_t * g_grab_footer;
static lv_obj_t * g_grab_pill;
static lv_obj_t * g_hint;
static lv_obj_t * g_music_card;
static lv_obj_t * g_music_info_host;
static lv_obj_t * g_music_info_slide;
static lv_obj_t * g_music_cover_box;
static lv_obj_t * g_music_cover_icon;
static lv_obj_t * g_music_cover_img;
static lv_obj_t * g_music_title;
static lv_obj_t * g_music_sub;
static lv_obj_t * g_music_prev_icon;
static lv_obj_t * g_music_next_icon;
static lv_obj_t * g_play_icon;
static shelf_swipe_deck_t g_music_swipe;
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
static lv_obj_t * g_close_icon;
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
static edge_drag_t g_edge_drag;
static pullup_drag_t g_pullup_drag;

static void drawer_show_tab(int tab, bool animate_tabs);
static void drawer_build_notify_page(void);
static void refresh_states(void);

static const char * const tile_titles[TILE_COUNT] = {
    "音效", "淡入淡出", "低音增强", "哈斯环绕",
    "交叉馈送", "抗疲劳", "立体声", "输出",
};
static const char * const tile_icons[TILE_COUNT] = {
    "graphic_eq", "gradient", "waves", "surround_sound",
    "swap_horiz", "self_improvement", "spatial_audio", "speaker",
};

static uint32_t drawer_audio_border_col(void)
{
    const shelf_palette_t * pal = shelf_theme_active();
    return shelf_color_mix_hex(pal->primary, pal->primary_container, pal->is_dark ? 45 : 35);
}

static uint32_t drawer_audio_pressed_col(void)
{
    const shelf_palette_t * pal = shelf_theme_active();
    return shelf_color_mix_hex(pal->primary, pal->primary_container, 22);
}

static uint32_t drawer_teal_border_col(void)
{
    const shelf_palette_t * pal = shelf_theme_active();
    return shelf_color_mix_hex(pal->secondary, pal->secondary_container, pal->is_dark ? 45 : 35);
}

static uint32_t drawer_teal_pressed_col(void)
{
    const shelf_palette_t * pal = shelf_theme_active();
    return shelf_color_mix_hex(pal->secondary, pal->secondary_container, 22);
}

static uint32_t drawer_amber_border_col(void)
{
    const shelf_palette_t * pal = shelf_theme_active();
    return shelf_color_mix_hex(pal->warning, pal->warning_container, pal->is_dark ? 45 : 35);
}

static uint32_t drawer_amber_pressed_col(void)
{
    const shelf_palette_t * pal = shelf_theme_active();
    return shelf_color_mix_hex(pal->warning, pal->warning_container, 22);
}

static void refresh_drawer_styles(void)
{
    const shelf_palette_t * pal = shelf_theme_active();
    uint32_t ab = drawer_audio_border_col();
    uint32_t ap = drawer_audio_pressed_col();
    uint32_t tb = drawer_teal_border_col();
    uint32_t tp = drawer_teal_pressed_col();
    uint32_t wb = drawer_amber_border_col();
    uint32_t wp = drawer_amber_pressed_col();

    lv_style_set_bg_color(&g_drawer_styles.panel, lv_color_hex(pal->canvas));
    lv_style_set_border_color(&g_drawer_styles.panel, lv_color_hex(pal->outline_subtle));

    lv_style_set_bg_color(&g_drawer_styles.tile_active_audio, lv_color_hex(pal->primary_container));
    lv_style_set_border_color(&g_drawer_styles.tile_active_audio, lv_color_hex(ab));
    lv_style_set_bg_color(&g_drawer_styles.tile_pressed_audio, lv_color_hex(ap));

    lv_style_set_bg_color(&g_drawer_styles.tile_active_teal, lv_color_hex(pal->secondary_container));
    lv_style_set_border_color(&g_drawer_styles.tile_active_teal, lv_color_hex(tb));
    lv_style_set_bg_color(&g_drawer_styles.tile_pressed_teal, lv_color_hex(tp));

    lv_style_set_bg_color(&g_drawer_styles.conn_active_teal, lv_color_hex(pal->secondary_container));
    lv_style_set_border_color(&g_drawer_styles.conn_active_teal, lv_color_hex(tb));
    lv_style_set_bg_color(&g_drawer_styles.conn_pressed_teal, lv_color_hex(tp));

    lv_style_set_bg_color(&g_drawer_styles.conn_active_amber, lv_color_hex(pal->warning_container));
    lv_style_set_border_color(&g_drawer_styles.conn_active_amber, lv_color_hex(wb));
    lv_style_set_bg_color(&g_drawer_styles.conn_pressed_amber, lv_color_hex(wp));
}

static void init_drawer_styles(void)
{
    if (!g_shelf_styles.initialized) shelf_theme_init();
    if (g_drawer_styles.initialized) return;

    lv_style_init(&g_drawer_styles.panel);
    lv_style_set_bg_opa(&g_drawer_styles.panel, 248);
    lv_style_set_radius(&g_drawer_styles.panel, SHELF_RAD_XXL);
    lv_style_set_border_width(&g_drawer_styles.panel, 1);
    lv_style_set_border_opa(&g_drawer_styles.panel, LV_OPA_COVER);
    lv_style_set_shadow_width(&g_drawer_styles.panel, 0);
    lv_style_set_outline_width(&g_drawer_styles.panel, 0);
    lv_style_set_pad_all(&g_drawer_styles.panel, 0);

    lv_style_init(&g_drawer_styles.tile_active_audio);
    lv_style_set_bg_opa(&g_drawer_styles.tile_active_audio, LV_OPA_COVER);
    lv_style_set_radius(&g_drawer_styles.tile_active_audio, SHELF_RAD_LG);
    lv_style_set_border_width(&g_drawer_styles.tile_active_audio, 1);
    lv_style_set_border_opa(&g_drawer_styles.tile_active_audio, LV_OPA_COVER);

    lv_style_init(&g_drawer_styles.tile_pressed_audio);
    lv_style_set_bg_opa(&g_drawer_styles.tile_pressed_audio, LV_OPA_COVER);

    lv_style_init(&g_drawer_styles.tile_active_teal);
    lv_style_set_bg_opa(&g_drawer_styles.tile_active_teal, LV_OPA_COVER);
    lv_style_set_radius(&g_drawer_styles.tile_active_teal, SHELF_RAD_LG);
    lv_style_set_border_width(&g_drawer_styles.tile_active_teal, 1);
    lv_style_set_border_opa(&g_drawer_styles.tile_active_teal, LV_OPA_COVER);

    lv_style_init(&g_drawer_styles.tile_pressed_teal);
    lv_style_set_bg_opa(&g_drawer_styles.tile_pressed_teal, LV_OPA_COVER);

    lv_style_init(&g_drawer_styles.conn_active_teal);
    lv_style_set_bg_opa(&g_drawer_styles.conn_active_teal, LV_OPA_COVER);
    lv_style_set_radius(&g_drawer_styles.conn_active_teal, 24);
    lv_style_set_border_width(&g_drawer_styles.conn_active_teal, 1);
    lv_style_set_border_opa(&g_drawer_styles.conn_active_teal, LV_OPA_COVER);

    lv_style_init(&g_drawer_styles.conn_pressed_teal);
    lv_style_set_bg_opa(&g_drawer_styles.conn_pressed_teal, LV_OPA_COVER);

    lv_style_init(&g_drawer_styles.conn_active_amber);
    lv_style_set_bg_opa(&g_drawer_styles.conn_active_amber, LV_OPA_COVER);
    lv_style_set_radius(&g_drawer_styles.conn_active_amber, 24);
    lv_style_set_border_width(&g_drawer_styles.conn_active_amber, 1);
    lv_style_set_border_opa(&g_drawer_styles.conn_active_amber, LV_OPA_COVER);

    lv_style_init(&g_drawer_styles.conn_pressed_amber);
    lv_style_set_bg_opa(&g_drawer_styles.conn_pressed_amber, LV_OPA_COVER);

    refresh_drawer_styles();
    g_drawer_styles.initialized = true;
}

/* Direct scanline opacity animators (ZERO full-screen 512KB layer allocation!). */
static void bg_img_opa_exec(void * var, int32_t v)
{
    if (v < 0) v = 0;
    if (v > 255) v = 255;
    lv_obj_set_style_image_opa((lv_obj_t *) var, (lv_opa_t) v, 0);
}

static void scrim_opa_exec(void * var, int32_t v)
{
    if (v < 0) v = 0;
    if (v > 255) v = 255;
    lv_obj_set_style_bg_opa((lv_obj_t *) var, (lv_opa_t) v, 0);
}

static void animate_backdrop_opa(lv_opa_t target_img_opa, uint32_t ms)
{
    lv_opa_t target_scrim = g_has_blur
        ? (lv_opa_t) (((int) target_img_opa * 28) / 255)
        : (lv_opa_t) (((int) target_img_opa * 238) / 255);

    if (g_bg_img && g_has_blur) {
        lv_anim_delete(g_bg_img, bg_img_opa_exec);
        lv_opa_t cur = lv_obj_get_style_image_opa(g_bg_img, 0);
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, g_bg_img);
        lv_anim_set_values(&a, (int32_t) cur, (int32_t) target_img_opa);
        lv_anim_set_duration(&a, ms);
        lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
        lv_anim_set_exec_cb(&a, bg_img_opa_exec);
        lv_anim_start(&a);
    }
    if (g_scrim) {
        lv_anim_delete(g_scrim, scrim_opa_exec);
        lv_opa_t cur = lv_obj_get_style_bg_opa(g_scrim, 0);
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, g_scrim);
        lv_anim_set_values(&a, (int32_t) cur, (int32_t) target_scrim);
        lv_anim_set_duration(&a, ms);
        lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
        lv_anim_set_exec_cb(&a, scrim_opa_exec);
        lv_anim_start(&a);
    }
}

static void set_backdrop_opa_immediate(lv_opa_t img_opa)
{
    if (g_bg_img && g_has_blur) {
        lv_anim_delete(g_bg_img, bg_img_opa_exec);
        lv_obj_set_style_image_opa(g_bg_img, img_opa, 0);
    }
    if (g_scrim) {
        lv_anim_delete(g_scrim, scrim_opa_exec);
        lv_opa_t sc = g_has_blur
            ? (lv_opa_t) (((int) img_opa * 28) / 255)
            : (lv_opa_t) (((int) img_opa * 238) / 255);
        lv_obj_set_style_bg_opa(g_scrim, sc, 0);
    }
}

static void drawer_free_blur(void)
{
    g_has_blur = false;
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
    const shelf_palette_t * pal = shelf_theme_active();
    if (g_scrim) lv_obj_set_style_bg_color(g_scrim, lv_color_hex(pal->blur_tint_rgb), 0);

    uint16_t * px = shelf_blur_screen_rgb565(lv_screen_active(), SHELF_W, SHELF_H,
                                             8, 3, pal->blur_darken_pct,
                                             pal->blur_tint_rgb, pal->blur_tint_pct);
    if (!px) {
        g_has_blur = false;
        lv_obj_add_flag(g_bg_img, LV_OBJ_FLAG_HIDDEN);
        if (g_scrim) lv_obj_set_style_bg_opa(g_scrim, 238, 0);
        return;
    }
    g_has_blur = true;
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
    lv_obj_set_style_image_opa(g_bg_img, LV_OPA_COVER, 0);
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
    if (!shelf_cover_decode_track_rgb565(track_path, COVER_SIDE, COVER_SIDE, &px, NULL, NULL) || !px)
        return;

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
                          : (muted ? SHELF_COL_ON_SURFACE_MUTED : SHELF_COL_ON_SURFACE_VARIANT);
    uint32_t title_fg = on ? (tile->is_teal ? SHELF_COL_ON_SECONDARY_CONT : SHELF_COL_ON_PRIMARY_CONTAINER)
                           : (muted ? SHELF_COL_ON_SURFACE_VARIANT : SHELF_COL_ON_SURFACE);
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

static void sync_slider_cap_tick(drawer_slider_t * s, int max_cap)
{
    if (!s || !s->cap_tick) return;
    if (s->kind == 0 && max_cap >= 50 && max_cap < 100) {
        int tx = SLIDER_TRACK_INSET + (SLIDER_TRACK_W * max_cap) / 100;
        lv_obj_set_pos(s->cap_tick, tx, SLIDER_TRACK_Y + 4);
        lv_obj_set_style_bg_color(s->cap_tick, lv_color_hex(SHELF_COL_WARNING), 0);
        lv_obj_remove_flag(s->cap_tick, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s->cap_tick, LV_OBJ_FLAG_HIDDEN);
    }
}

static void apply_slider_pill_state(drawer_slider_t * s, bool cap_hit)
{
    if (!s || !s->val_pill) return;
    if (!s->dragging) {
        lv_obj_set_pos(s->val_pill, INNER_W - 86, -2);
        lv_obj_set_width(s->val_pill, 86);
        lv_obj_set_style_bg_opa(s->val_pill, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(s->val_pill, 0, 0);
        return;
    }
    bool warn = (s->last_warn > 0) || cap_hit;
    uint32_t bg = warn ? SHELF_COL_WARNING_CONTAINER
                       : (s->kind == 0 ? SHELF_COL_PRIMARY_CONTAINER : SHELF_COL_SURFACE_HIGH);
    int w = cap_hit ? 106 : 86;
    lv_obj_set_x(s->val_pill, INNER_W - w);
    lv_obj_set_width(s->val_pill, w);
    lv_obj_set_style_bg_color(s->val_pill, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(s->val_pill, LV_OPA_COVER, 0);
    if (cap_hit) {
        lv_obj_set_style_border_width(s->val_pill, 1, 0);
        lv_obj_set_style_border_color(s->val_pill, lv_color_hex(drawer_amber_border_col()), 0);
    } else {
        lv_obj_set_style_border_width(s->val_pill, 0, 0);
    }
}

static void update_slider_visual(drawer_slider_t * s, int v, int max_cap)
{
    if (!s || !s->slider) return;
    int warn = 0;
    int muted = (v == 0) ? 1 : 0;
    if (s->kind == 0) {
        sync_slider_cap_tick(s, max_cap);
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
        if (s->dragging) apply_slider_pill_state(s, false);
    }
}

static void apply_drawer_theme(void * ud)
{
    (void) ud;
    if (!g_root || !lv_obj_is_valid(g_root)) return;
    const shelf_palette_t * pal = shelf_theme_active();
    refresh_drawer_styles();

    if (g_scrim) lv_obj_set_style_bg_color(g_scrim, lv_color_hex(pal->blur_tint_rgb), 0);
    if (g_handle) lv_obj_set_style_bg_color(g_handle, lv_color_hex(pal->outline), 0);
    if (g_grab_pill) lv_obj_set_style_bg_color(g_grab_pill, lv_color_hex(pal->outline), 0);
    if (g_hint) lv_obj_set_style_text_color(g_hint, lv_color_hex(pal->on_surface_muted), 0);

    if (g_tabs.indicator && lv_obj_is_valid(g_tabs.indicator)) {
        lv_obj_set_style_bg_color(g_tabs.indicator, lv_color_hex(pal->ink_pill), 0);
        shelf_ui_seg_tabs_set_active(&g_tabs, g_tab, false);
    }
    if (g_close_icon && lv_obj_is_valid(g_close_icon)) {
        lv_obj_set_style_image_recolor(g_close_icon, lv_color_hex(pal->on_surface), 0);
        lv_obj_set_style_image_recolor_opa(g_close_icon, LV_OPA_COVER, 0);
    }
    if (g_notify_clear_btn && lv_obj_is_valid(g_notify_clear_btn)) {
        uint32_t cnt = lv_obj_get_child_count(g_notify_clear_btn);
        for (uint32_t i = 0; i < cnt; i++) {
            lv_obj_t * ch = lv_obj_get_child(g_notify_clear_btn, (int32_t) i);
            if (lv_obj_check_type(ch, &lv_image_class)) {
                lv_obj_set_style_image_recolor(ch, lv_color_hex(pal->on_surface), 0);
                lv_obj_set_style_image_recolor_opa(ch, LV_OPA_COVER, 0);
            } else if (lv_obj_check_type(ch, &lv_label_class)) {
                lv_obj_set_style_text_color(ch, lv_color_hex(pal->on_surface), 0);
            }
        }
    }
    g_music_swipe.cfg.style = pal->is_dark ? SHELF_SWIPE_STYLE_GLASS_DARK
                                           : SHELF_SWIPE_STYLE_GLASS_LIGHT;
    if (g_music_swipe.peek_card && lv_obj_is_valid(g_music_swipe.peek_card)) {
        lv_obj_remove_style(g_music_swipe.peek_card, &g_shelf_styles.glass_light, 0);
        lv_obj_remove_style(g_music_swipe.peek_card, &g_shelf_styles.glass_dark, 0);
        lv_obj_add_style(g_music_swipe.peek_card,
                         pal->is_dark ? &g_shelf_styles.glass_dark
                                      : &g_shelf_styles.glass_light, 0);
    }

    for (int i = 0; i < TILE_COUNT; i++) {
        g_tiles[i].visual_inited = false;
    }
    g_hold_vis_state = -1;
    g_wifi_vis_state = -1;
    g_bt_vis_state = -1;

    g_sliders[0].base_accent = pal->primary;
    g_sliders[1].base_accent = pal->ink_pill;
    for (int i = 0; i < 2; i++) {
        drawer_slider_t * s = &g_sliders[i];
        s->last_warn = -1;
        s->last_muted = -1;
        if (s->title) lv_obj_set_style_text_color(s->title, lv_color_hex(pal->on_surface), 0);
        if (s->icon && s->kind == 1) {
            lv_obj_set_style_image_recolor(s->icon, lv_color_hex(pal->on_surface_variant), 0);
        }
        if (s->slider) {
            lv_obj_set_style_bg_color(s->slider, lv_color_hex(pal->surface_container), LV_PART_MAIN);
            lv_obj_set_style_border_color(s->slider, lv_color_hex(pal->outline_subtle), LV_PART_MAIN);
            lv_obj_set_style_bg_color(s->slider, lv_color_hex(pal->surface_card), LV_PART_KNOB);
        }
        update_slider_visual(s, s->last_val, s->kind == 0 ? g_vol_max_cap : 100);
    }

    if (g_music_info_slide) {
        lv_obj_set_style_bg_color(g_music_info_slide, lv_color_hex(pal->surface_card), 0);
    }
    if (g_music_cover_box) {
        lv_obj_set_style_bg_color(g_music_cover_box, lv_color_hex(pal->primary_container), 0);
        lv_obj_set_style_border_color(g_music_cover_box, lv_color_hex(drawer_audio_border_col()), 0);
    }
    if (g_music_cover_icon) {
        lv_obj_set_style_image_recolor(g_music_cover_icon, lv_color_hex(pal->primary), 0);
    }
    if (g_music_title) lv_obj_set_style_text_color(g_music_title, lv_color_hex(pal->on_surface), 0);
    if (g_music_sub) lv_obj_set_style_text_color(g_music_sub, lv_color_hex(pal->on_surface_variant), 0);
    if (g_music_prev_icon) lv_obj_set_style_image_recolor(g_music_prev_icon, lv_color_hex(pal->on_surface), 0);
    if (g_music_next_icon) lv_obj_set_style_image_recolor(g_music_next_icon, lv_color_hex(pal->on_surface), 0);
    if (g_play_icon) lv_obj_set_style_image_recolor(g_play_icon, lv_color_hex(pal->on_primary), 0);
    if (g_notify_count) lv_obj_set_style_text_color(g_notify_count, lv_color_hex(pal->on_surface_variant), 0);

    if (g_open) {
        drawer_build_blur();
        refresh_states();
        lv_obj_invalidate(g_root);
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
    shelf_svc_audio_state(&st, false);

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
    bool have_music = shelf_svc_music_state(&mst, false);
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

    if (!shelf_ui_swipe_deck_is_active(&g_music_swipe)) {
        drawer_sync_cover(have_music ? mst.path : NULL);
    }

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
    shelf_svc_audio_state(&st, false);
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
            shelf_svc_open_settings("audio");
            return;
        }
        break;
    default:
        break;
    }
    shelf_svc_invalidate_states();
    refresh_states();
}

static void slider_touch_cb(lv_event_t * e)
{
    drawer_slider_t * s = (drawer_slider_t *) lv_event_get_user_data(e);
    if (!s || !s->slider) return;
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        s->dragging = true;
        s->cap_nudged = false;
        lv_obj_set_style_border_width(s->slider, 3, LV_PART_KNOB);
        apply_slider_pill_state(s, false);
        if (s->val_pill) shelf_anim_move_y(s->val_pill, -4, 100, NULL);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        s->dragging = false;
        s->cap_nudged = false;
        lv_obj_set_style_border_width(s->slider, 2, LV_PART_KNOB);
        apply_slider_pill_state(s, false);
        if (s->val_pill) shelf_anim_move_y(s->val_pill, -2, 100, NULL);
        if (s->value) {
            char buf[16];
            snprintf(buf, sizeof(buf), "%d%%", s->last_val);
            lv_label_set_text(s->value, buf);
        }
    }
}

static void slider_changed_cb(lv_event_t * e)
{
    drawer_slider_t * s = (drawer_slider_t *) lv_event_get_user_data(e);
    if (!s || !s->slider || g_syncing) return;
    int raw_v = (int) lv_slider_get_value(s->slider);
    int v = raw_v;
    bool cap_hit = false;
    if (s->kind == 0 && g_vol_max_cap >= 50 && g_vol_max_cap < 100 && raw_v > g_vol_max_cap) {
        v = g_vol_max_cap;
        cap_hit = true;
        g_syncing = true;
        lv_slider_set_value(s->slider, v, LV_ANIM_OFF);
        g_syncing = false;
    }
    s->last_val = v;
    char buf[24];
    if (cap_hit) snprintf(buf, sizeof(buf), "%d%% 上限", v);
    else snprintf(buf, sizeof(buf), "%d%%", v);
    if (s->value) lv_label_set_text(s->value, buf);
    update_slider_visual(s, v, s->kind == 0 ? g_vol_max_cap : 100);
    if (s->dragging) {
        apply_slider_pill_state(s, cap_hit);
        if (cap_hit && !s->cap_nudged && s->val_pill) {
            s->cap_nudged = true;
            shelf_anim_translate_x(s->val_pill, 4, 0, 120, SHELF_CURVE_EASE_OUT, NULL);
        } else if (!cap_hit) {
            s->cap_nudged = false;
        }
    }
    if (s->kind == 0) {
        shelf_audioc_command("set_volume %d", v);
        shelf_svc_invalidate_states();
    } else {
        shelf_power_brightness_set(v);
    }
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
    s->dragging = false;
    s->cap_nudged = false;
    s->last_val = initial;
    s->last_warn = -1;
    s->last_muted = -1;

    s->icon = shelf_ui_icon(row, icon, 2, 2, 18, SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_clear_flag(s->icon, LV_OBJ_FLAG_CLICKABLE);

    s->title = shelf_ui_label(row, title, SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(s->title, 26, 2);
    lv_obj_clear_flag(s->title, LV_OBJ_FLAG_CLICKABLE);

    s->val_pill = shelf_ui_box(row, INNER_W - 86, -2, 86, 24);
    lv_obj_set_style_radius(s->val_pill, 12, 0);
    lv_obj_set_style_bg_opa(s->val_pill, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(s->val_pill, LV_OBJ_FLAG_CLICKABLE);

    char buf[16];
    snprintf(buf, sizeof(buf), "%d%%", initial);
    s->value = shelf_ui_label(s->val_pill, buf, SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
    lv_obj_set_style_text_align(s->value, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_width(s->value, LV_PCT(100));
    lv_obj_set_style_pad_right(s->value, 8, 0);
    lv_obj_align(s->value, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_clear_flag(s->value, LV_OBJ_FLAG_CLICKABLE);

    int min_v = (kind == 1) ? 5 : 0;
    s->slider = lv_slider_create(row);
    lv_obj_remove_style_all(s->slider);
    lv_obj_clear_flag(s->slider, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_pos(s->slider, SLIDER_TRACK_INSET, SLIDER_TRACK_Y);
    lv_obj_set_size(s->slider, SLIDER_TRACK_W, SLIDER_TRACK_H);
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
    lv_obj_add_event_cb(s->slider, slider_touch_cb, LV_EVENT_PRESSED, s);
    lv_obj_add_event_cb(s->slider, slider_touch_cb, LV_EVENT_RELEASED, s);
    lv_obj_add_event_cb(s->slider, slider_touch_cb, LV_EVENT_PRESS_LOST, s);

    if (kind == 0) {
        s->cap_tick = shelf_ui_box(row, SLIDER_TRACK_INSET, SLIDER_TRACK_Y + 4, 2, SLIDER_TRACK_H - 8);
        lv_obj_set_style_bg_color(s->cap_tick, lv_color_hex(SHELF_COL_WARNING), 0);
        lv_obj_set_style_bg_opa(s->cap_tick, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(s->cap_tick, 1, 0);
        lv_obj_clear_flag(s->cap_tick, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(s->cap_tick, LV_OBJ_FLAG_HIDDEN);
    }

    update_slider_visual(s, initial, 100);
    return row;
}

static void build_tiles(lv_obj_t * parent)
{
    for (int i = 0; i < TILE_COUNT; i++) {
        int col = i % 4;
        int row = i / 4;
        int x = TILE_X0 + col * TILE_COL_PITCH;
        int y = TILE_Y0 + row * TILE_ROW_PITCH;

        lv_obj_t * box = shelf_ui_box(parent, x, y, TILE_W, TILE_H);
        lv_obj_add_flag(box, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(box, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_style(box, &g_shelf_styles.card_md, 0);
        lv_obj_add_style(box, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        shelf_ui_add_tactile(box, SHELF_TACTILE_NUDGE);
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
        g_tiles[i].icon = shelf_ui_icon(gb, tile_icons[i], 6, 6, 22, SHELF_COL_ON_SURFACE_VARIANT);

        lv_obj_t * title = shelf_ui_label(box, tile_titles[i], SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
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
    if (shelf_ui_swipe_deck_consumed(&g_music_swipe)) return;
    shelf_drawer_close();
    int idx = shelf_app_find("music");
    if (idx >= 0 && g_open_app) g_open_app(idx);
}

static void transport_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    const char * cmd = (const char *) lv_event_get_user_data(e);
    if (cmd) {
        shelf_audio_command("%s", cmd);
        shelf_svc_invalidate_states();
    }
}

static void music_swipe_peek_cb(shelf_swipe_deck_t * deck, int dir,
                                shelf_swipe_peek_t * out, void * user_data)
{
    (void) deck;
    (void) user_data;
    static char s_title[256];
    static char s_artist[SHELF_ARTIST_LEN];

    shelf_audio_state_t mst;
    memset(&mst, 0, sizeof(mst));
    bool ok = shelf_svc_music_state(&mst, false);

    out->accent_color = SHELF_COL_PRIMARY;
    if (dir > 0) {
        out->badge = "下一首";
        out->icon = "skip_next_fill";
        if (ok && mst.next_title[0]) {
            snprintf(s_title, sizeof(s_title), "%s", mst.next_title);
            snprintf(s_artist, sizeof(s_artist), "%s", mst.next_artist);
            out->title = s_title;
            out->subtitle = s_artist;
            out->available = true;
        } else {
            out->title = (ok && mst.total > 0) ? "下一首" : "无播放列表";
            out->subtitle = "";
            out->available = (ok && mst.total > 0);
        }
    } else {
        out->badge = "上一首";
        out->icon = "skip_previous_fill";
        if (ok && mst.prev_title[0]) {
            snprintf(s_title, sizeof(s_title), "%s", mst.prev_title);
            snprintf(s_artist, sizeof(s_artist), "%s", mst.prev_artist);
            out->title = s_title;
            out->subtitle = s_artist;
            out->available = true;
        } else {
            out->title = (ok && mst.total > 0) ? "上一首" : "无播放列表";
            out->subtitle = "";
            out->available = (ok && mst.total > 0);
        }
    }
}

static void music_swipe_commit_cb(shelf_swipe_deck_t * deck, int dir, void * user_data)
{
    (void) deck;
    (void) user_data;
    shelf_audio_state_t mst;
    memset(&mst, 0, sizeof(mst));
    bool ok = shelf_svc_music_state(&mst, false);

    shelf_audio_command("%s", dir > 0 ? "next" : "prev");
    shelf_svc_invalidate_states();

    const char * nt = (dir > 0) ? (ok ? mst.next_title : "") : (ok ? mst.prev_title : "");
    const char * na = (dir > 0) ? (ok ? mst.next_artist : "") : (ok ? mst.prev_artist : "");
    if (nt && nt[0] && g_music_title) {
        snprintf(g_last_music_title, sizeof(g_last_music_title), "%s", nt);
        lv_label_set_text(g_music_title, nt);
        if (g_music_sub) {
            char sub[224];
            if (na && na[0]) snprintf(sub, sizeof(sub), "%s · 正在播放", na);
            else snprintf(sub, sizeof(sub), "正在播放 · 点击打开音乐");
            snprintf(g_last_music_sub, sizeof(g_last_music_sub), "%s", sub);
            lv_label_set_text(g_music_sub, sub);
        }
    }
}

static void build_music_card(lv_obj_t * parent)
{
    lv_obj_t * card = shelf_ui_box(parent, INNER_X, MUSIC_CARD_Y, INNER_W, MUSIC_CARD_H);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(card, &g_shelf_styles.card, 0);
    lv_obj_set_style_clip_corner(card, true, 0);
    lv_obj_add_event_cb(card, music_card_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_music_card = card;

    /* Upper info host + slide wrapper for horizontal swipe-deck track peek & skip. */
    g_music_info_host = shelf_ui_box(card, 0, 0, INNER_W, MUSIC_INFO_H);
    lv_obj_set_style_clip_corner(g_music_info_host, true, 0);
    lv_obj_clear_flag(g_music_info_host, LV_OBJ_FLAG_CLICKABLE);

    g_music_info_slide = shelf_ui_box(g_music_info_host, 0, 0, INNER_W, MUSIC_INFO_H);
    lv_obj_set_style_bg_color(g_music_info_slide, lv_color_hex(SHELF_COL_SURFACE_CARD), 0);
    lv_obj_set_style_bg_opa(g_music_info_slide, LV_OPA_COVER, 0);
    lv_obj_add_style(g_music_info_slide, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_flag(g_music_info_slide, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_music_info_slide, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_music_info_slide, music_card_cb, LV_EVENT_SHORT_CLICKED, NULL);

    /* 56x56 album cover slot with tonal music-note fallback */
    g_music_cover_box = shelf_ui_box(g_music_info_slide, 16, 16, COVER_SIDE, COVER_SIDE);
    lv_obj_clear_flag(g_music_cover_box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_music_cover_box, lv_color_hex(SHELF_COL_PRIMARY_CONTAINER), 0);
    lv_obj_set_style_bg_opa(g_music_cover_box, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_music_cover_box, 14, 0);
    lv_obj_set_style_border_width(g_music_cover_box, 1, 0);
    lv_obj_set_style_border_color(g_music_cover_box, lv_color_hex(drawer_audio_border_col()), 0);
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

    g_music_title = shelf_ui_label(g_music_info_slide, "未播放", SHELF_FONT_BODY_LG,
                                   SHELF_COL_ON_SURFACE);
    lv_label_set_long_mode(g_music_title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(g_music_title, 86, 18);
    lv_obj_set_size(g_music_title, 314, 26);
    lv_obj_clear_flag(g_music_title, LV_OBJ_FLAG_CLICKABLE);

    g_music_sub = shelf_ui_label(g_music_info_slide, "未播放 · 点击打开音乐", SHELF_FONT_BODY,
                                 SHELF_COL_ON_SURFACE_VARIANT);
    lv_label_set_long_mode(g_music_sub, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(g_music_sub, 86, 48);
    lv_obj_set_size(g_music_sub, 314, 20);
    lv_obj_clear_flag(g_music_sub, LV_OBJ_FLAG_CLICKABLE);

    shelf_swipe_cfg_t scfg;
    memset(&scfg, 0, sizeof(scfg));
    scfg.host = g_music_info_host;
    scfg.card = g_music_info_slide;
    scfg.style = shelf_theme_is_dark() ? SHELF_SWIPE_STYLE_GLASS_DARK
                                       : SHELF_SWIPE_STYLE_GLASS_LIGHT;
    scfg.allow_left = true;
    scfg.allow_right = true;
    scfg.spring_in = true;
    scfg.compact = false;
    scfg.threshold_pct = 32;
    scfg.on_peek = music_swipe_peek_cb;
    scfg.on_commit = music_swipe_commit_cb;
    shelf_ui_swipe_deck_attach(&g_music_swipe, &scfg);

    shelf_ui_divider(card, 16, MUSIC_INFO_H, INNER_W - 32, false);

    /* Centered >=48px transport controls: Prev (48x48), Play/Pause (88x48), Next (48x48) */
    lv_obj_t * prev_btn = shelf_ui_button(card, 108, 94, 48, 48,
                                          SHELF_BTN_ICON_TONAL, "skip_previous_fill", NULL,
                                          transport_cb, (void *) "prev");
    g_music_prev_icon = lv_obj_get_child_count(prev_btn) > 0 ? lv_obj_get_child(prev_btn, 0) : NULL;
    if (g_music_prev_icon)
        lv_obj_set_style_image_recolor(g_music_prev_icon, lv_color_hex(SHELF_COL_ON_SURFACE), 0);

    lv_obj_t * play_btn = shelf_ui_button(card, 164, 94, 88, 48,
                                          SHELF_BTN_FILLED, "play_arrow_fill", NULL,
                                          transport_cb, (void *) "toggle");
    g_play_icon = lv_obj_get_child_count(play_btn) > 0 ? lv_obj_get_child(play_btn, 0) : NULL;

    lv_obj_t * next_btn = shelf_ui_button(card, 260, 94, 48, 48,
                                          SHELF_BTN_ICON_TONAL, "skip_next_fill", NULL,
                                          transport_cb, (void *) "next");
    g_music_next_icon = lv_obj_get_child_count(next_btn) > 0 ? lv_obj_get_child(next_btn, 0) : NULL;
    if (g_music_next_icon)
        lv_obj_set_style_image_recolor(g_music_next_icon, lv_color_hex(SHELF_COL_ON_SURFACE), 0);
}

static void close_anim_done(lv_anim_t * a)
{
    (void) a;
    if (!g_open && g_edge_drag.state != 2) {
        if (g_root) lv_obj_add_flag(g_root, LV_OBJ_FLAG_HIDDEN);
        if (g_notify_list) lv_obj_clean(g_notify_list);
        shelf_ui_swipe_deck_reset(&g_music_swipe, false);
        drawer_free_blur();
        drawer_free_cover();
    }
}

static void drawer_apply_drag_open_dy(int32_t dy)
{
    if (!g_panel) return;
    if (dy < 0) dy = 0;
    int32_t max_lin = PANEL_H + PANEL_Y;
    int32_t py;
    if (dy <= max_lin) {
        py = -PANEL_H + dy;
    } else {
        int32_t extra = (dy - max_lin) / 4;
        if (extra > 28) extra = 28;
        py = PANEL_Y + extra;
    }
    lv_obj_set_y(g_panel, py);

    int32_t opa = (dy * 255) / 260;
    if (opa < 0) opa = 0;
    if (opa > 255) opa = 255;
    set_backdrop_opa_immediate((lv_opa_t) opa);
}

static void drawer_begin_drag_open(int32_t dy)
{
    if (!g_root || !g_panel) return;
    lv_anim_delete(g_panel, NULL);
    if (g_bg_img) lv_anim_delete(g_bg_img, NULL);
    if (g_scrim) lv_anim_delete(g_scrim, NULL);

    drawer_build_blur();
    refresh_states();
    drawer_show_tab(0, false);

    lv_obj_remove_flag(g_root, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_root);
    drawer_apply_drag_open_dy(dy);
}

bool shelf_drawer_edge_touch_cb(lv_event_code_t code, lv_point_t pt)
{
    if (!g_root || g_open || g_pullup_drag.active) {
        if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST)
            g_edge_drag.state = 0;
        return false;
    }

    if (code == LV_EVENT_PRESSED) {
        if (pt.y < EDGE_TOP_MAX_Y) {
            g_edge_drag.state = 1;
            g_edge_drag.start_pt = pt;
            g_edge_drag.last_y = pt.y;
            g_edge_drag.last_tick = lv_tick_get();
            g_edge_drag.vy = 0;
        } else {
            g_edge_drag.state = 0;
        }
        return false; /* Never block top-bar taps until slope locks */
    }

    if (code == LV_EVENT_PRESSING) {
        if (g_edge_drag.state == 0 || g_edge_drag.state == 3) return false;
        uint32_t now = lv_tick_get();
        uint32_t dt = now - g_edge_drag.last_tick;
        if (dt >= 8) {
            int32_t inst = ((pt.y - g_edge_drag.last_y) * 1000) / (int32_t) dt;
            g_edge_drag.vy = (g_edge_drag.vy + inst) / 2;
            g_edge_drag.last_y = pt.y;
            g_edge_drag.last_tick = now;
        }
        int32_t dx = pt.x - g_edge_drag.start_pt.x;
        int32_t dy = pt.y - g_edge_drag.start_pt.y;
        int32_t adx = dx < 0 ? -dx : dx;

        if (g_edge_drag.state == 1) {
            if (adx > 12 && adx > dy) {
                g_edge_drag.state = 3;
                return false;
            }
            if (dy >= 12 && dy * 10 > adx * 14) {
                g_edge_drag.state = 2;
                drawer_begin_drag_open(dy);
                return true;
            }
            return false;
        }

        drawer_apply_drag_open_dy(dy);
        return true;
    }

    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (g_edge_drag.state == 2) {
            g_edge_drag.state = 0;
            int32_t dy = pt.y - g_edge_drag.start_pt.y;
            if (code == LV_EVENT_RELEASED &&
                (dy >= 140 || (dy >= 64 && g_edge_drag.vy >= 450))) {
                g_open = true;
                shelf_anim_move_y_ex(g_panel, PANEL_Y, 220, SHELF_CURVE_SPRING, NULL);
                animate_backdrop_opa(LV_OPA_COVER, 140);
            } else {
                g_open = false;
                shelf_anim_move_y(g_panel, -PANEL_H - 20, 180, close_anim_done);
                animate_backdrop_opa(LV_OPA_TRANSP, 150);
            }
            return true;
        }
        g_edge_drag.state = 0;
        return false;
    }

    return false;
}

static void drawer_pullup_cb(lv_event_t * e)
{
    if (!g_open || !g_panel) return;
    lv_obj_t * target = lv_event_get_current_target(e);
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t * indev = lv_indev_active();
    lv_point_t pt = {0, 0};
    if (indev) lv_indev_get_point(indev, &pt);

    if (code == LV_EVENT_PRESSED) {
        g_pullup_drag.active = true;
        g_pullup_drag.locked = false;
        g_pullup_drag.from_backdrop = (target == g_root);
        g_pullup_drag.start_pt = pt;
        g_pullup_drag.last_y = pt.y;
        g_pullup_drag.last_tick = lv_tick_get();
        g_pullup_drag.vy = 0;
    } else if (code == LV_EVENT_PRESSING) {
        if (!g_pullup_drag.active || !indev) return;
        uint32_t now = lv_tick_get();
        uint32_t dt = now - g_pullup_drag.last_tick;
        if (dt >= 8) {
            int32_t inst = ((pt.y - g_pullup_drag.last_y) * 1000) / (int32_t) dt;
            g_pullup_drag.vy = (g_pullup_drag.vy + inst) / 2;
            g_pullup_drag.last_y = pt.y;
            g_pullup_drag.last_tick = now;
        }
        int32_t dx = pt.x - g_pullup_drag.start_pt.x;
        int32_t dy = pt.y - g_pullup_drag.start_pt.y;
        int32_t adx = dx < 0 ? -dx : dx;
        int32_t ady = dy < 0 ? -dy : dy;

        if (!g_pullup_drag.locked) {
            if (target == g_panel) {
                if (dy <= -12 && ady * 10 > adx * 14) {
                    g_pullup_drag.locked = true;
                } else if (adx > 12 && adx > ady) {
                    g_pullup_drag.active = false;
                    return;
                } else {
                    return;
                }
            } else {
                if (ady >= 10 && ady * 10 > adx * 12) {
                    g_pullup_drag.locked = true;
                } else if (adx > 14 && adx > ady) {
                    g_pullup_drag.active = false;
                    return;
                } else {
                    return;
                }
            }
            lv_anim_delete(g_panel, NULL);
            if (g_bg_img) lv_anim_delete(g_bg_img, NULL);
            if (g_scrim) lv_anim_delete(g_scrim, NULL);
        }

        if (dy <= 0) {
            int32_t ny = PANEL_Y + dy;
            if (ny < -PANEL_H - 20) ny = -PANEL_H - 20;
            lv_obj_set_y(g_panel, ny);
            int32_t opa = 255 + (dy * 255) / 420;
            if (opa < 40) opa = 40;
            if (opa > 255) opa = 255;
            set_backdrop_opa_immediate((lv_opa_t) opa);
        } else {
            int32_t rb = dy / 4;
            if (rb > 24) rb = 24;
            lv_obj_set_y(g_panel, PANEL_Y + rb);
            set_backdrop_opa_immediate(LV_OPA_COVER);
        }
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (!g_pullup_drag.active) return;
        bool was_locked = g_pullup_drag.locked;
        bool from_bd = g_pullup_drag.from_backdrop;
        g_pullup_drag.active = false;
        g_pullup_drag.locked = false;

        int32_t dx = indev ? (pt.x - g_pullup_drag.start_pt.x) : 0;
        int32_t dy = indev ? (pt.y - g_pullup_drag.start_pt.y) : 0;
        if (!was_locked) {
            /* Preserve <10px backdrop tap-to-close on g_root. */
            if (code == LV_EVENT_RELEASED && from_bd && abs(dx) < 10 && abs(dy) < 10) {
                shelf_drawer_close();
            }
            return;
        }

        if (code == LV_EVENT_RELEASED &&
            (dy <= -110 || (dy <= -45 && g_pullup_drag.vy <= -450))) {
            g_open = false;
            if (g_tab == 1) shelf_notify_ui_embed_close();
            shelf_anim_move_y(g_panel, -PANEL_H - 20, 170, close_anim_done);
            animate_backdrop_opa(LV_OPA_TRANSP, 150);
        } else {
            /* Q-tan bounce back to resting open position. */
            shelf_anim_move_y_ex(g_panel, PANEL_Y, 220, SHELF_CURVE_SPRING, NULL);
            animate_backdrop_opa(LV_OPA_COVER, 140);
        }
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
    int prev_tab = g_tab;
    bool notify = tab != 0;
    g_tab = tab;
    shelf_log("drawer: tab %s", notify ? "notify" : "control");

    shelf_ui_seg_tabs_set_active(&g_tabs, tab, animate_tabs);

    if (g_control_page) {
        shelf_anim_cancel(g_control_page);
        lv_obj_set_style_translate_x(g_control_page, 0, 0);
    }
    if (g_notify_page) {
        shelf_anim_cancel(g_notify_page);
        lv_obj_set_style_translate_x(g_notify_page, 0, 0);
    }

    if (notify) {
        if (g_control_page) lv_obj_add_flag(g_control_page, LV_OBJ_FLAG_HIDDEN);
        if (g_notify_page) {
            lv_obj_remove_flag(g_notify_page, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(g_notify_page);
        }
        if (g_notify_list)
            shelf_notify_ui_embed(g_notify_list, notify_close_cb);
        update_notify_count();
        if (animate_tabs && prev_tab != tab && g_notify_page) {
            shelf_anim_page_slide(g_notify_page, +1, 120);
        }
    } else {
        shelf_notify_ui_embed_close();
        if (g_notify_page) lv_obj_add_flag(g_notify_page, LV_OBJ_FLAG_HIDDEN);
        if (g_control_page) {
            lv_obj_remove_flag(g_control_page, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(g_control_page);
        }
        if (animate_tabs && prev_tab != tab && g_control_page) {
            shelf_anim_page_slide(g_control_page, -1, 120);
        }
    }
}

static void drawer_build_notify_page(void)
{
    g_notify_page = shelf_ui_box(g_page_clip, 0, 0, PANEL_W, NOTIFY_PAGE_H);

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
    shelf_svc_toast(locked ? "按键已锁定 (HOLD)" : "按键锁定已解除");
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
    const shelf_palette_t * pal = shelf_theme_active();

    g_root = shelf_ui_box(lv_layer_top(), 0, 0, SHELF_W, SHELF_H);
    lv_obj_add_flag(g_root, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_root, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_root, drawer_pullup_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_root, drawer_pullup_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(g_root, drawer_pullup_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(g_root, drawer_pullup_cb, LV_EVENT_PRESS_LOST, NULL);

    g_bg_img = lv_image_create(g_root);
    lv_obj_remove_style_all(g_bg_img);
    lv_obj_set_pos(g_bg_img, 0, 0);
    lv_obj_set_size(g_bg_img, SHELF_W, SHELF_H);
    lv_obj_clear_flag(g_bg_img, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    /* Theme-adaptive frosted veil */
    g_scrim = shelf_ui_box(g_root, 0, 0, SHELF_W, SHELF_H);
    lv_obj_clear_flag(g_scrim, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_scrim, lv_color_hex(pal->blur_tint_rgb), 0);
    lv_obj_set_style_bg_opa(g_scrim, 28, 0);

    g_panel = shelf_ui_box(g_root, PANEL_X, PANEL_Y, PANEL_W, PANEL_H);
    lv_obj_add_flag(g_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_panel, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(g_panel, &g_drawer_styles.panel, 0);
    lv_obj_set_style_clip_corner(g_panel, true, 0);
    lv_obj_add_event_cb(g_panel, drawer_pullup_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_panel, drawer_pullup_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(g_panel, drawer_pullup_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(g_panel, drawer_pullup_cb, LV_EVENT_PRESS_LOST, NULL);

    /* Top grab handle cleanly isolated at y=12 above the y=28 header row */
    g_handle = shelf_ui_box(g_panel, (PANEL_W - 44) / 2, GRAB_Y, 44, 4);
    lv_obj_clear_flag(g_handle, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_handle, lv_color_hex(SHELF_COL_OUTLINE), 0);
    lv_obj_set_style_bg_opa(g_handle, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_handle, 2, 0);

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

    lv_obj_t * close_btn = shelf_ui_button(g_panel, 384, HEADER_Y, 48, 48,
                                           SHELF_BTN_ICON_CIRCLE, "close", NULL,
                                           drawer_close_btn_cb, NULL);
    g_close_icon = lv_obj_get_child_count(close_btn) > 0 ? lv_obj_get_child(close_btn, 0) : NULL;

    /* Clipped page host for Control <-> Notifications horizontal page slides */
    g_page_clip = shelf_ui_box(g_panel, 0, NOTIFY_PAGE_Y, PANEL_W, NOTIFY_PAGE_H);
    lv_obj_set_style_clip_corner(g_page_clip, true, 0);
    lv_obj_clear_flag(g_page_clip, LV_OBJ_FLAG_CLICKABLE);

    g_control_page = shelf_ui_box(g_page_clip, 0, 0, PANEL_W, NOTIFY_PAGE_H);
    lv_obj_clear_flag(g_control_page, LV_OBJ_FLAG_CLICKABLE);

    build_tiles(g_control_page);
    make_slider_row(g_control_page, SLIDER_VOL_Y, "volume_up", "系统音量",
                    SHELF_COL_PRIMARY, 0, 60);
    make_slider_row(g_control_page, SLIDER_BRI_Y, "brightness_6", "屏幕亮度",
                    SHELF_COL_INK_PILL, 1, shelf_power_brightness_get());
    build_music_card(g_control_page);
    drawer_build_notify_page();

    /* Interactive bottom grab footer for 1:1 pull-up close + Q-tan bounce back */
    g_grab_footer = shelf_ui_box(g_panel, 0, FOOTER_Y, PANEL_W, FOOTER_H);
    lv_obj_add_flag(g_grab_footer, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_grab_footer, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_grab_footer, drawer_pullup_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_grab_footer, drawer_pullup_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(g_grab_footer, drawer_pullup_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(g_grab_footer, drawer_pullup_cb, LV_EVENT_PRESS_LOST, NULL);

    g_hint = shelf_ui_label(g_grab_footer, "上滑收起", SHELF_FONT_CAPTION,
                            SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(g_hint, INNER_X, 6);
    lv_obj_set_width(g_hint, INNER_W);
    lv_obj_set_style_text_align(g_hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_clear_flag(g_hint, LV_OBJ_FLAG_CLICKABLE);

    g_grab_pill = shelf_ui_box(g_grab_footer, (PANEL_W - 48) / 2, 28, 48, 4);
    lv_obj_clear_flag(g_grab_pill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_grab_pill, lv_color_hex(SHELF_COL_OUTLINE), 0);
    lv_obj_set_style_bg_opa(g_grab_pill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_grab_pill, 2, 0);

    drawer_show_tab(0, false);
    lv_obj_add_flag(g_root, LV_OBJ_FLAG_HIDDEN);
}

void shelf_drawer_init(shelf_drawer_open_app_cb open_app)
{
    g_open_app = open_app;
    g_open = false;
    g_has_blur = false;
    g_root = NULL;
    g_bg_img = NULL;
    g_scrim = NULL;
    g_panel = NULL;
    g_handle = NULL;
    g_page_clip = NULL;
    g_control_page = NULL;
    g_grab_footer = NULL;
    g_grab_pill = NULL;
    g_hint = NULL;
    g_music_card = NULL;
    g_music_info_host = NULL;
    g_music_info_slide = NULL;
    g_music_cover_box = NULL;
    g_music_cover_icon = NULL;
    g_music_cover_img = NULL;
    g_music_title = NULL;
    g_music_sub = NULL;
    g_music_prev_icon = NULL;
    g_music_next_icon = NULL;
    g_play_icon = NULL;
    memset(&g_music_swipe, 0, sizeof(g_music_swipe));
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
    g_close_icon = NULL;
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
    memset(&g_edge_drag, 0, sizeof(g_edge_drag));
    memset(&g_pullup_drag, 0, sizeof(g_pullup_drag));
    drawer_build();
    shelf_svc_add_theme_listener(apply_drawer_theme, NULL);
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
        g_edge_drag.state = 0;
        drawer_build_blur();
        refresh_states();
        lv_obj_remove_flag(g_root, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(g_root);
        set_backdrop_opa_immediate(LV_OPA_TRANSP);
        animate_backdrop_opa(LV_OPA_COVER, SHELF_ANIM_TAB_MS);
        lv_obj_set_y(g_panel, -PANEL_H - 20);
        shelf_anim_move_y_ex(g_panel, PANEL_Y, SHELF_ANIM_SHEET_MS, SHELF_CURVE_SPRING_SOFT, NULL);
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
    g_pullup_drag.active = false;
    g_pullup_drag.locked = false;
    if (g_tab == 1) shelf_notify_ui_embed_close();
    if (!g_root) return;
    shelf_ui_swipe_deck_reset(&g_music_swipe, false);
    animate_backdrop_opa(LV_OPA_TRANSP, SHELF_ANIM_TAB_MS);
    shelf_anim_move_y(g_panel, -PANEL_H - 20, SHELF_ANIM_TAB_MS, close_anim_done);
}

bool shelf_drawer_is_open(void)
{
    return g_open;
}

#ifdef HOST_PREVIEW
void shelf_drawer_preview_set_drag(int dy)
{
    if (!g_root || !g_panel) return;
    g_open = false;
    drawer_begin_drag_open(dy);
}

void shelf_drawer_preview_peek(int dx)
{
    if (!g_root) return;
    shelf_ui_swipe_deck_preview_offset(&g_music_swipe, dx);
}
#endif
