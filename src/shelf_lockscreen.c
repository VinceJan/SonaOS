#include "shelf_lockscreen.h"
#include "shelf_ui_kit.h"
#include "shelf_services.h"
#include "shelf_audio.h"
#include "shelf_keys.h"
#include "shelf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define LS_DISMISS_MS      180
#define LS_HINT_BASE_Y     678
#define LS_UNLOCK_DRAG_PX  80
#define LS_PROG_W          396
#define LS_MUSIC_CARD_W    (SHELF_W - 48)
#define LS_MUSIC_SLIDE_H   86

static lv_obj_t * g_ls_root;
static lv_obj_t * g_ls_content;
static lv_obj_t * g_ls_time;
static lv_obj_t * g_ls_date;
static lv_obj_t * g_ls_batt;
static lv_obj_t * g_ls_hold_badge;
static lv_obj_t * g_ls_music_card;
static lv_obj_t * g_ls_music_host;
static lv_obj_t * g_ls_music_slide;
static lv_obj_t * g_ls_music_icon;
static lv_obj_t * g_ls_music_dot;
static lv_obj_t * g_ls_music_meta;
static lv_obj_t * g_ls_music_title;
static lv_obj_t * g_ls_music_prog_fill;
static lv_obj_t * g_ls_music_play_icon;
static lv_obj_t * g_ls_hint;
static lv_obj_t * g_ls_hint_icon;
static shelf_swipe_deck_t g_ls_music_swipe;

static lv_style_t s_ls_chip_style;
static lv_style_t s_ls_hint_style;
static lv_style_t s_ls_accent_style;
static lv_style_t s_ls_hold_style;
static lv_style_t s_ls_hold_pressed_style;
static bool s_ls_styles_inited;

static bool g_ls_locked;
static bool g_ls_visible;
static bool g_ls_inited;
static bool g_ls_enabled = true;
static shelf_battery_state_t g_ls_bst;
static bool g_ls_have_bst;
static char g_ls_last_time[16];
static char g_ls_last_date[64];
static char g_ls_last_batt[48];
static uint32_t g_ls_last_batt_col;
static int g_ls_last_hold = -1;
static int g_ls_last_music_vis = -1;
static int g_ls_last_music_playing = -1;
static int g_ls_last_prog_w = -1;
static char g_ls_last_music_meta[192];
static char g_ls_last_music_title[256];

/* Interactive vertical drag-to-unlock state (0 heap). */
static bool g_ls_drag_active;
static bool g_ls_drag_locked_v;
static int32_t g_ls_drag_start_x;
static int32_t g_ls_drag_start_y;
static int32_t g_ls_drag_last_y;
static uint32_t g_ls_drag_last_tick;
static int32_t g_ls_drag_vy; /* positive = upward px/s */

static uint32_t ls_accent_col(void)
{
    if (shelf_theme_is_dark() || shelf_theme_has_custom_overrides())
        return SHELF_COL_PRIMARY;
    return shelf_theme_accent_color(shelf_theme_accent_get(), true);
}

static uint32_t ls_hold_bg_col(void)
{
    return shelf_color_mix_hex(SHELF_COL_WARNING, SHELF_DARK_CANVAS, 24);
}

static uint32_t ls_hold_pressed_col(void)
{
    return shelf_color_mix_hex(SHELF_COL_WARNING, SHELF_DARK_CANVAS, 36);
}

static uint32_t ls_hold_fg_col(void)
{
    return shelf_color_mix_hex(SHELF_COL_WARNING, SHELF_DARK_ON_SURFACE, 55);
}

static void refresh_ls_styles(void)
{
    uint32_t acc = ls_accent_col();
    lv_style_set_bg_color(&s_ls_accent_style, lv_color_hex(acc));
    lv_style_set_bg_color(&s_ls_hold_style, lv_color_hex(ls_hold_bg_col()));
    lv_style_set_border_color(&s_ls_hold_style, lv_color_hex(SHELF_COL_WARNING));
    lv_style_set_bg_color(&s_ls_hold_pressed_style, lv_color_hex(ls_hold_pressed_col()));
}

static void init_ls_styles(void)
{
    if (s_ls_styles_inited) return;
    if (!g_shelf_styles.initialized) shelf_theme_init();

    lv_style_init(&s_ls_chip_style);
    lv_style_set_bg_color(&s_ls_chip_style, lv_color_hex(SHELF_DARK_SURFACE_LOW));
    lv_style_set_bg_opa(&s_ls_chip_style, LV_OPA_COVER);
    lv_style_set_radius(&s_ls_chip_style, SHELF_RAD_PILL);
    lv_style_set_border_width(&s_ls_chip_style, 1);
    lv_style_set_border_color(&s_ls_chip_style, lv_color_hex(SHELF_DARK_OUTLINE));
    lv_style_set_border_opa(&s_ls_chip_style, LV_OPA_COVER);
    lv_style_set_shadow_width(&s_ls_chip_style, 0);

    lv_style_init(&s_ls_hint_style);
    lv_style_set_bg_color(&s_ls_hint_style, lv_color_hex(SHELF_DARK_SURFACE_LOW));
    lv_style_set_bg_opa(&s_ls_hint_style, LV_OPA_COVER);
    lv_style_set_radius(&s_ls_hint_style, SHELF_RAD_PILL);
    lv_style_set_border_width(&s_ls_hint_style, 1);
    lv_style_set_border_color(&s_ls_hint_style, lv_color_hex(SHELF_DARK_OUTLINE));
    lv_style_set_border_opa(&s_ls_hint_style, LV_OPA_COVER);
    lv_style_set_shadow_width(&s_ls_hint_style, 0);

    lv_style_init(&s_ls_accent_style);
    lv_style_set_bg_opa(&s_ls_accent_style, LV_OPA_COVER);
    lv_style_set_radius(&s_ls_accent_style, SHELF_RAD_PILL);

    lv_style_init(&s_ls_hold_style);
    lv_style_set_bg_opa(&s_ls_hold_style, LV_OPA_COVER);
    lv_style_set_radius(&s_ls_hold_style, SHELF_RAD_PILL);
    lv_style_set_border_width(&s_ls_hold_style, 1);
    lv_style_set_border_opa(&s_ls_hold_style, LV_OPA_COVER);
    lv_style_set_shadow_width(&s_ls_hold_style, 0);

    lv_style_init(&s_ls_hold_pressed_style);
    lv_style_set_bg_opa(&s_ls_hold_pressed_style, LV_OPA_COVER);

    refresh_ls_styles();
    s_ls_styles_inited = true;
}

static void load_cfg(void)
{
    g_ls_enabled = true;
    char path[512];
    shelf_path(path, sizeof(path), "/lockscreen.cfg");
    FILE * f = fopen(path, "r");
    if (!f) return;
    char line[128];
    while (fgets(line, sizeof(line), f)) {
        char * nl = strpbrk(line, "\r\n");
        if (nl) *nl = '\0';
        if (strncmp(line, "lock_on_sleep=", 14) == 0)
            g_ls_enabled = atoi(line + 14) != 0;
    }
    fclose(f);
}

static void save_cfg(void)
{
    char path[512], tmp[540];
    shelf_path(path, sizeof(path), "/lockscreen.cfg");
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE * f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "# shelf lock screen\nlock_on_sleep=%d\n", g_ls_enabled ? 1 : 0);
    fflush(f);
    fclose(f);
    rename(tmp, path);
}

bool shelf_lockscreen_enabled_get(void)
{
    return g_ls_enabled;
}

void shelf_lockscreen_set_enabled(bool enabled)
{
    g_ls_enabled = enabled;
    save_cfg();
    shelf_log("lockscreen: lock_on_sleep=%d", enabled ? 1 : 0);
}

static void update_labels(void)
{
    uint32_t acc = ls_accent_col();
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    char tbuf[16];
    char dbuf[64];

    if (tm.tm_year + 1900 < 2020) {
        snprintf(tbuf, sizeof(tbuf), "--:--");
        snprintf(dbuf, sizeof(dbuf), "等待系统时间");
    } else {
        snprintf(tbuf, sizeof(tbuf), "%02d:%02d", tm.tm_hour, tm.tm_min);
        static const char * const wd[] = { "日", "一", "二", "三", "四", "五", "六" };
        snprintf(dbuf, sizeof(dbuf), "%d年%d月%d日 星期%s",
                 tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, wd[tm.tm_wday % 7]);
    }
    if (g_ls_time && strcmp(g_ls_last_time, tbuf) != 0) {
        snprintf(g_ls_last_time, sizeof(g_ls_last_time), "%s", tbuf);
        lv_label_set_text(g_ls_time, tbuf);
    }
    if (g_ls_date && strcmp(g_ls_last_date, dbuf) != 0) {
        snprintf(g_ls_last_date, sizeof(g_ls_last_date), "%s", dbuf);
        lv_label_set_text(g_ls_date, dbuf);
    }

    if (g_ls_batt) {
        char text[48] = "";
        uint32_t col = SHELF_DARK_ON_VARIANT;
        uint32_t ok_col = shelf_color_mix_hex(SHELF_COL_SUCCESS, SHELF_DARK_ON_SURFACE, 68);
        if (g_ls_have_bst && g_ls_bst.present && g_ls_bst.percent >= 0) {
            if (g_ls_bst.full) {
                snprintf(text, sizeof(text), "已充满 %d%%", g_ls_bst.percent);
                col = ok_col;
            } else if (g_ls_bst.charging) {
                snprintf(text, sizeof(text), "%d%% · 充电中", g_ls_bst.percent);
                col = ok_col;
            } else {
                snprintf(text, sizeof(text), "电量 %d%%", g_ls_bst.percent);
                col = g_ls_bst.percent < 10 ? acc : SHELF_DARK_ON_VARIANT;
            }
        }
        if (strcmp(g_ls_last_batt, text) != 0 || col != g_ls_last_batt_col) {
            snprintf(g_ls_last_batt, sizeof(g_ls_last_batt), "%s", text);
            g_ls_last_batt_col = col;
            lv_label_set_text(g_ls_batt, text);
            lv_obj_set_style_text_color(g_ls_batt, lv_color_hex(col), 0);
        }
    }

    if (g_ls_hold_badge) {
        int hold = shelf_keys_is_hold() ? 1 : 0;
        if (hold != g_ls_last_hold) {
            g_ls_last_hold = hold;
            if (hold) lv_obj_remove_flag(g_ls_hold_badge, LV_OBJ_FLAG_HIDDEN);
            else lv_obj_add_flag(g_ls_hold_badge, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (g_ls_music_card) {
        shelf_audio_state_t st;
        memset(&st, 0, sizeof(st));
        bool show = shelf_svc_music_state(&st, false) &&
            (st.state == SHELF_AUDIO_PLAYING || st.state == SHELF_AUDIO_PAUSED) &&
            st.title[0];
        if (show) {
            int playing = (st.state == SHELF_AUDIO_PLAYING) ? 1 : 0;
            char meta[192];
            if (st.artist[0]) {
                snprintf(meta, sizeof(meta), "%s · %s",
                         playing ? "正在播放" : "已暂停", st.artist);
            } else {
                snprintf(meta, sizeof(meta), "%s", playing ? "正在播放" : "已暂停");
            }
            if (g_ls_music_meta && (strcmp(g_ls_last_music_meta, meta) != 0 || playing != g_ls_last_music_playing)) {
                snprintf(g_ls_last_music_meta, sizeof(g_ls_last_music_meta), "%s", meta);
                lv_label_set_text(g_ls_music_meta, meta);
                lv_obj_set_style_text_color(g_ls_music_meta,
                    lv_color_hex(playing ? acc : SHELF_DARK_ON_VARIANT), 0);
            }
            if (g_ls_music_title && strcmp(g_ls_last_music_title, st.title) != 0) {
                snprintf(g_ls_last_music_title, sizeof(g_ls_last_music_title), "%s", st.title);
                lv_label_set_text(g_ls_music_title, st.title);
            }
            if (g_ls_music_dot && playing != g_ls_last_music_playing) {
                lv_obj_set_style_bg_color(g_ls_music_dot,
                    lv_color_hex(playing ? acc : SHELF_DARK_ON_MUTED), 0);
            }
            if (g_ls_music_play_icon && playing != g_ls_last_music_playing) {
                shelf_icon_set(g_ls_music_play_icon, playing ? "pause_fill" : "play_arrow_fill");
                lv_obj_set_style_image_recolor(g_ls_music_play_icon,
                    lv_color_hex(SHELF_COL_ON_PRIMARY), 0);
                lv_obj_set_style_image_recolor_opa(g_ls_music_play_icon, LV_OPA_COVER, 0);
            }
            if (g_ls_music_prog_fill) {
                int pw = 0;
                if (st.duration_ms > 0) {
                    uint64_t pos = st.position_ms > st.duration_ms ? st.duration_ms : st.position_ms;
                    pw = (int) ((pos * (uint64_t) LS_PROG_W) / st.duration_ms);
                    if (pos > 0 && pw < 4) pw = 4;
                    if (pw > LS_PROG_W) pw = LS_PROG_W;
                }
                if (pw != g_ls_last_prog_w) {
                    g_ls_last_prog_w = pw;
                    lv_obj_set_width(g_ls_music_prog_fill, pw);
                }
            }
            g_ls_last_music_playing = playing;
            if (g_ls_last_music_vis != 1) {
                g_ls_last_music_vis = 1;
                lv_obj_remove_flag(g_ls_music_card, LV_OBJ_FLAG_HIDDEN);
            }
        } else if (g_ls_last_music_vis != 0) {
            g_ls_last_music_vis = 0;
            lv_obj_add_flag(g_ls_music_card, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void apply_lockscreen_theme(void * ud)
{
    (void) ud;
    if (!g_ls_inited) return;
    refresh_ls_styles();
    uint32_t acc = ls_accent_col();
    if (g_ls_music_icon && lv_obj_is_valid(g_ls_music_icon)) {
        lv_obj_set_style_image_recolor(g_ls_music_icon, lv_color_hex(acc), 0);
    }
    if (g_ls_music_prog_fill && lv_obj_is_valid(g_ls_music_prog_fill)) {
        lv_obj_set_style_bg_color(g_ls_music_prog_fill, lv_color_hex(acc), 0);
    }
    if (g_ls_hint_icon && lv_obj_is_valid(g_ls_hint_icon)) {
        lv_obj_set_style_image_recolor(g_ls_hint_icon, lv_color_hex(acc), 0);
    }
    g_ls_last_music_playing = -1;
    g_ls_last_batt_col = 0;
    if (g_ls_visible) {
        update_labels();
        if (g_ls_root) lv_obj_invalidate(g_ls_root);
    }
}

void shelf_lockscreen_update(const shelf_battery_state_t * bst)
{
    if (bst) {
        g_ls_bst = *bst;
        g_ls_have_bst = true;
    }
    if (g_ls_inited && g_ls_visible) update_labels();
}

static void ls_root_bg_opa_exec(void * var, int32_t v)
{
    if (v < 0) v = 0;
    if (v > 255) v = 255;
    lv_obj_set_style_bg_opa((lv_obj_t *) var, (lv_opa_t) v, 0);
}

static void ls_anim_root_bg_opa(lv_opa_t to_opa, uint32_t ms, lv_anim_completed_cb_t done)
{
    if (!g_ls_root) return;
    lv_anim_delete(g_ls_root, ls_root_bg_opa_exec);
    lv_opa_t cur = lv_obj_get_style_bg_opa(g_ls_root, 0);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, g_ls_root);
    lv_anim_set_values(&a, (int32_t) cur, (int32_t) to_opa);
    lv_anim_set_duration(&a, ms);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, ls_root_bg_opa_exec);
    if (done) lv_anim_set_completed_cb(&a, done);
    lv_anim_start(&a);
}

static void ls_reset_hint_visual(void)
{
    if (!g_ls_hint) return;
    lv_obj_set_style_border_color(g_ls_hint, lv_color_hex(SHELF_DARK_OUTLINE), 0);
}

static void unlock_anim_done(lv_anim_t * a)
{
    (void) a;
    if (g_ls_locked) return;
    g_ls_visible = false;
    if (g_ls_root) {
        lv_obj_add_flag(g_ls_root, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_y(g_ls_root, 0);
        lv_obj_set_style_bg_opa(g_ls_root, LV_OPA_COVER, 0);
    }
    if (g_ls_content) lv_obj_set_y(g_ls_content, 0);
    if (g_ls_hint) {
        lv_obj_set_y(g_ls_hint, LS_HINT_BASE_Y);
        ls_reset_hint_visual();
    }
    if (lv_screen_active()) lv_obj_invalidate(lv_screen_active());
    if (lv_layer_top()) lv_obj_invalidate(lv_layer_top());
}

static void show_immediate(bool show)
{
    if (!g_ls_root) return;
    g_ls_drag_active = false;
    g_ls_drag_locked_v = false;
    lv_anim_delete(g_ls_root, NULL);
    if (g_ls_content) {
        lv_anim_delete(g_ls_content, NULL);
        lv_obj_set_y(g_ls_content, 0);
    }
    lv_obj_set_y(g_ls_root, 0);
    lv_obj_set_style_bg_opa(g_ls_root, LV_OPA_COVER, 0);
    if (g_ls_hint) {
        lv_anim_delete(g_ls_hint, NULL);
        lv_obj_set_y(g_ls_hint, LS_HINT_BASE_Y);
        ls_reset_hint_visual();
    }
    shelf_ui_swipe_deck_reset(&g_ls_music_swipe, false);
    if (show) {
        lv_obj_remove_flag(g_ls_root, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(g_ls_root);
        g_ls_visible = true;
        update_labels();
    } else {
        lv_obj_add_flag(g_ls_root, LV_OBJ_FLAG_HIDDEN);
        g_ls_visible = false;
        if (lv_screen_active()) lv_obj_invalidate(lv_screen_active());
        if (lv_layer_top()) lv_obj_invalidate(lv_layer_top());
    }
}

/* dy > 0 means dragging upward toward unlock; dy < 0 means downward rubber-band. */
static void ls_apply_drag(int32_t dy)
{
    if (!g_ls_root || !g_ls_content) return;
    if (dy > 0) {
        int32_t shift = dy <= 240 ? dy : 240 + (dy - 240) / 3;
        lv_obj_set_y(g_ls_root, -shift);
        lv_obj_set_y(g_ls_content, 0);

        int32_t opa = 255 - (dy * 170) / 300;
        if (opa < 85) opa = 85;
        if (opa > 255) opa = 255;
        lv_obj_set_style_bg_opa(g_ls_root, (lv_opa_t) opa, 0);

        if (g_ls_hint) {
            int32_t lift = dy / 4;
            if (lift > 24) lift = 24;
            lv_obj_set_y(g_ls_hint, LS_HINT_BASE_Y - lift);
            bool armed = dy >= LS_UNLOCK_DRAG_PX;
            lv_obj_set_style_border_color(g_ls_hint,
                lv_color_hex(armed ? ls_accent_col() : SHELF_DARK_OUTLINE), 0);
        }
    } else {
        /* Never pull g_ls_root below y=0 (zero top-edge gap). */
        lv_obj_set_y(g_ls_root, 0);
        lv_obj_set_style_bg_opa(g_ls_root, LV_OPA_COVER, 0);
        int32_t rb = (-dy) / 5;
        if (rb > 14) rb = 14;
        lv_obj_set_y(g_ls_content, rb);
        if (g_ls_hint) {
            lv_obj_set_y(g_ls_hint, LS_HINT_BASE_Y);
            ls_reset_hint_visual();
        }
    }
}

static void commit_unlock_animated(void)
{
    if (!g_ls_inited || !g_ls_visible) return;
    g_ls_drag_active = false;
    g_ls_drag_locked_v = false;
    g_ls_locked = false;
    if (!g_ls_root) return;

    lv_anim_delete(g_ls_root, NULL);
    if (g_ls_content) lv_anim_delete(g_ls_content, NULL);
    int32_t cur_y = lv_obj_get_y(g_ls_root);
    int32_t target_y = cur_y - 180;
    if (target_y > -320) target_y = -320;
    shelf_anim_move_y(g_ls_root, target_y, LS_DISMISS_MS, NULL);
    ls_anim_root_bg_opa(LV_OPA_TRANSP, LS_DISMISS_MS, unlock_anim_done);
}

static void lock_swipe_drag_cb(lv_event_t * e)
{
    if (!g_ls_visible) return;
    /* Let music card horizontal swipe-deck own horizontal track-skip gestures. */
    if (shelf_ui_swipe_deck_is_active(&g_ls_music_swipe)) {
        g_ls_drag_active = false;
        g_ls_drag_locked_v = false;
        return;
    }

    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t * indev = lv_indev_active();
    lv_point_t pt = {0, 0};
    if (indev) lv_indev_get_point(indev, &pt);

    if (code == LV_EVENT_PRESSED) {
        g_ls_drag_active = true;
        g_ls_drag_locked_v = false;
        g_ls_drag_start_x = pt.x;
        g_ls_drag_start_y = pt.y;
        g_ls_drag_last_y = pt.y;
        g_ls_drag_last_tick = lv_tick_get();
        g_ls_drag_vy = 0;
    } else if (code == LV_EVENT_PRESSING) {
        if (!g_ls_drag_active || !indev) return;
        uint32_t now = lv_tick_get();
        uint32_t dt = now - g_ls_drag_last_tick;
        if (dt >= 8) {
            int32_t inst_vy = ((g_ls_drag_last_y - pt.y) * 1000) / (int32_t) dt;
            g_ls_drag_vy = (g_ls_drag_vy + inst_vy) / 2;
            g_ls_drag_last_y = pt.y;
            g_ls_drag_last_tick = now;
        }
        int32_t dx = pt.x - g_ls_drag_start_x;
        int32_t dy = g_ls_drag_start_y - pt.y; /* positive upward */
        if (!g_ls_drag_locked_v) {
            int32_t adx = dx < 0 ? -dx : dx;
            int32_t ady = dy < 0 ? -dy : dy;
            if (ady < 10 && adx < 12) return;
            if (ady * 10 > adx * 13) {
                g_ls_drag_locked_v = true;
                lv_anim_delete(g_ls_root, NULL);
                if (g_ls_content) lv_anim_delete(g_ls_content, NULL);
                if (g_ls_hint) lv_anim_delete(g_ls_hint, NULL);
            } else {
                g_ls_drag_active = false;
                return;
            }
        }
        ls_apply_drag(dy);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (!g_ls_drag_active) return;
        bool was_locked = g_ls_drag_locked_v;
        g_ls_drag_active = false;
        g_ls_drag_locked_v = false;
        if (!was_locked) return;

        int32_t dy = indev ? (g_ls_drag_start_y - pt.y) : 0;
        if (code == LV_EVENT_RELEASED &&
            (dy >= LS_UNLOCK_DRAG_PX || (dy >= 36 && g_ls_drag_vy >= 450))) {
            commit_unlock_animated();
        } else {
            /* Cancel -> smooth root return + Q-tan overshoot bounce on g_ls_content
             * (zero top-edge gap on opaque obsidian backdrop). */
            shelf_anim_move_y(g_ls_root, 0, 180, NULL);
            ls_anim_root_bg_opa(LV_OPA_COVER, 160, NULL);
            if (g_ls_content) {
                if (dy > 0) {
                    int32_t kick = dy / 3;
                    if (kick > 24) kick = 24;
                    lv_obj_set_y(g_ls_content, -kick);
                }
                shelf_anim_move_y_ex(g_ls_content, 0, 220, SHELF_CURVE_SPRING, NULL);
            }
            if (g_ls_hint) {
                ls_reset_hint_visual();
                shelf_anim_move_y_ex(g_ls_hint, LS_HINT_BASE_Y, 220, SHELF_CURVE_SPRING, NULL);
            }
        }
    }
}

static void ls_music_peek_cb(shelf_swipe_deck_t * deck, int dir,
                             shelf_swipe_peek_t * out, void * user_data)
{
    (void) deck;
    (void) user_data;
    static char s_title[256];
    static char s_artist[SHELF_ARTIST_LEN];

    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    bool ok = shelf_svc_music_state(&st, false);

    out->accent_color = ls_accent_col();
    if (dir > 0) {
        out->badge = "下一首";
        out->icon = "skip_next_fill";
        if (ok && st.next_title[0]) {
            snprintf(s_title, sizeof(s_title), "%s", st.next_title);
            snprintf(s_artist, sizeof(s_artist), "%s", st.next_artist);
            out->title = s_title;
            out->subtitle = s_artist;
            out->available = true;
        } else {
            out->title = (ok && st.total > 0) ? "下一首" : "无下一曲";
            out->subtitle = "";
            out->available = (ok && st.total > 0);
        }
    } else {
        out->badge = "上一首";
        out->icon = "skip_previous_fill";
        if (ok && st.prev_title[0]) {
            snprintf(s_title, sizeof(s_title), "%s", st.prev_title);
            snprintf(s_artist, sizeof(s_artist), "%s", st.prev_artist);
            out->title = s_title;
            out->subtitle = s_artist;
            out->available = true;
        } else {
            out->title = (ok && st.total > 0) ? "上一首" : "无上一曲";
            out->subtitle = "";
            out->available = (ok && st.total > 0);
        }
    }
}

static void ls_music_commit_cb(shelf_swipe_deck_t * deck, int dir, void * user_data)
{
    (void) deck;
    (void) user_data;
    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    bool ok = shelf_svc_music_state(&st, false);

    shelf_audio_command("%s", dir > 0 ? "next" : "prev");
    shelf_svc_invalidate_states();

    /* Optimistically swap title/artist before spring-in completes (zero cover decode). */
    const char * next_t = (dir > 0) ? (ok ? st.next_title : "") : (ok ? st.prev_title : "");
    const char * next_a = (dir > 0) ? (ok ? st.next_artist : "") : (ok ? st.prev_artist : "");
    if (next_t && next_t[0] && g_ls_music_title) {
        snprintf(g_ls_last_music_title, sizeof(g_ls_last_music_title), "%s", next_t);
        lv_label_set_text(g_ls_music_title, next_t);
        if (g_ls_music_meta) {
            char meta[192];
            if (next_a && next_a[0]) snprintf(meta, sizeof(meta), "正在播放 · %s", next_a);
            else snprintf(meta, sizeof(meta), "正在播放");
            snprintf(g_ls_last_music_meta, sizeof(g_ls_last_music_meta), "%s", meta);
            lv_label_set_text(g_ls_music_meta, meta);
        }
    }
}

static void hold_badge_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (!shelf_keys_is_hold()) return;
    shelf_keys_set_hold(false);
    update_labels();
    shelf_svc_toast("按键锁定已解除");
}

static void ls_transport_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    const char * cmd = (const char *) lv_event_get_user_data(e);
    if (cmd) {
        shelf_audio_command("%s", cmd);
        shelf_svc_invalidate_states();
    }
}

static void lock_backdrop_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
}

void shelf_lockscreen_init(void)
{
    if (g_ls_inited) return;
    g_ls_inited = true;
    g_ls_locked = false;
    g_ls_visible = false;
    g_ls_last_hold = -1;
    g_ls_last_prog_w = -1;
    g_ls_drag_active = false;
    g_ls_drag_locked_v = false;
    load_cfg();
    init_ls_styles();

    uint32_t acc = ls_accent_col();

    /* Solid Warm Obsidian (#141312) — zero vertical gradients, zero banding. */
    g_ls_root = shelf_ui_box(lv_layer_top(), 0, 0, SHELF_W, SHELF_H);
    lv_obj_add_style(g_ls_root, &g_shelf_styles.page_dark, 0);
    lv_obj_add_flag(g_ls_root, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_ls_root, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_ls_root, lock_swipe_drag_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_ls_root, lock_swipe_drag_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(g_ls_root, lock_swipe_drag_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(g_ls_root, lock_swipe_drag_cb, LV_EVENT_PRESS_LOST, NULL);
    lv_obj_add_event_cb(g_ls_root, lock_backdrop_cb, LV_EVENT_SHORT_CLICKED, NULL);

    /* Transparent content wrapper for clean Q-tan spring-back without top-edge gap. */
    g_ls_content = shelf_ui_box(g_ls_root, 0, 0, SHELF_W, SHELF_H);
    lv_obj_clear_flag(g_ls_content, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    /* Top status pill (left) + battery readout (right). */
    lv_obj_t * status_chip = shelf_ui_box(g_ls_content, 24, 42, 114, 30);
    lv_obj_add_style(status_chip, &s_ls_chip_style, 0);
    lv_obj_clear_flag(status_chip, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t * chip_dot = shelf_ui_box(status_chip, 14, 11, 7, 7);
    lv_obj_add_style(chip_dot, &s_ls_accent_style, 0);
    lv_obj_clear_flag(chip_dot, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t * tag = shelf_ui_label(status_chip, "SHELF", SHELF_FONT_CAPTION, SHELF_DARK_ON_VARIANT);
    lv_obj_set_style_text_letter_space(tag, 2, 0);
    lv_obj_set_pos(tag, 30, 7);

    g_ls_batt = shelf_ui_label(g_ls_content, "", SHELF_FONT_CAPTION, SHELF_DARK_ON_VARIANT);
    lv_obj_set_style_text_align(g_ls_batt, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(g_ls_batt, 260, 49);
    lv_obj_set_size(g_ls_batt, 196, 20);

    /* Hero 72px Warm Ivory time + dynamic accent divider + date. */
    g_ls_time = shelf_ui_label(g_ls_content, "--:--", SHELF_FONT_HERO, SHELF_DARK_ON_SURFACE);
    lv_obj_set_style_text_align(g_ls_time, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(g_ls_time, 0, 152);
    lv_obj_set_size(g_ls_time, SHELF_W, 100);

    lv_obj_t * divider = shelf_ui_box(g_ls_content, (SHELF_W - 40) / 2, 266, 40, 3);
    lv_obj_add_style(divider, &s_ls_accent_style, 0);
    lv_obj_clear_flag(divider, LV_OBJ_FLAG_CLICKABLE);

    g_ls_date = shelf_ui_label(g_ls_content, "", SHELF_FONT_BODY_LG, SHELF_DARK_ON_VARIANT);
    lv_obj_set_style_text_align(g_ls_date, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(g_ls_date, 0, 286);
    lv_obj_set_size(g_ls_date, SHELF_W, 28);

    /* Subtle amber Pocket HOLD badge (tappable to unlock HOLD). */
    g_ls_hold_badge = shelf_ui_box(g_ls_content, (SHELF_W - 196) / 2, 334, 196, 36);
    lv_obj_add_style(g_ls_hold_badge, &s_ls_hold_style, 0);
    lv_obj_add_style(g_ls_hold_badge, &s_ls_hold_pressed_style, LV_STATE_PRESSED);
    lv_obj_add_flag(g_ls_hold_badge, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_ls_hold_badge, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_ls_hold_badge, hold_badge_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_set_flex_flow(g_ls_hold_badge, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_ls_hold_badge, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g_ls_hold_badge, 6, 0);
    uint32_t hold_fg = ls_hold_fg_col();
    shelf_ui_icon(g_ls_hold_badge, "lock", 0, 0, 16, hold_fg);
    shelf_ui_label(g_ls_hold_badge, "HOLD · 按键已锁定", SHELF_FONT_CAPTION, hold_fg);
    lv_obj_add_flag(g_ls_hold_badge, LV_OBJ_FLAG_HIDDEN);

    /* Interactive typography-only playback card (zero extra cover decode)
     * with horizontal shelf_swipe_deck_t glass peek & vertical unlock handoff. */
    g_ls_music_card = shelf_ui_box(g_ls_content, 24, 414, LS_MUSIC_CARD_W, 182);
    lv_obj_add_style(g_ls_music_card, &g_shelf_styles.card_dark, 0);
    lv_obj_set_style_clip_corner(g_ls_music_card, true, 0);
    lv_obj_add_flag(g_ls_music_card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_ls_music_card, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_ls_music_card, lock_backdrop_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(g_ls_music_card, lock_swipe_drag_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_ls_music_card, lock_swipe_drag_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(g_ls_music_card, lock_swipe_drag_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(g_ls_music_card, lock_swipe_drag_cb, LV_EVENT_PRESS_LOST, NULL);

    g_ls_music_host = shelf_ui_box(g_ls_music_card, 0, 0, LS_MUSIC_CARD_W, LS_MUSIC_SLIDE_H);
    lv_obj_set_style_clip_corner(g_ls_music_host, true, 0);
    lv_obj_clear_flag(g_ls_music_host, LV_OBJ_FLAG_CLICKABLE);

    g_ls_music_slide = shelf_ui_box(g_ls_music_host, 0, 0, LS_MUSIC_CARD_W, LS_MUSIC_SLIDE_H);
    lv_obj_set_style_bg_color(g_ls_music_slide, lv_color_hex(SHELF_DARK_SURFACE_LOW), 0);
    lv_obj_set_style_bg_opa(g_ls_music_slide, LV_OPA_COVER, 0);
    lv_obj_add_flag(g_ls_music_slide, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_ls_music_slide, LV_OBJ_FLAG_GESTURE_BUBBLE);

    lv_obj_t * icon_ring = shelf_ui_box(g_ls_music_slide, 18, 21, 44, 44);
    lv_obj_set_style_bg_color(icon_ring, lv_color_hex(SHELF_DARK_SURFACE), 0);
    lv_obj_set_style_bg_opa(icon_ring, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(icon_ring, 22, 0);
    lv_obj_clear_flag(icon_ring, LV_OBJ_FLAG_CLICKABLE);
    g_ls_music_icon = shelf_ui_icon(icon_ring, "music_note", 11, 11, 22, acc);

    g_ls_music_dot = shelf_ui_box(g_ls_music_slide, 76, 26, 7, 7);
    lv_obj_add_style(g_ls_music_dot, &s_ls_accent_style, 0);
    lv_obj_clear_flag(g_ls_music_dot, LV_OBJ_FLAG_CLICKABLE);

    g_ls_music_meta = shelf_ui_label(g_ls_music_slide, "", SHELF_FONT_CAPTION, acc);
    lv_obj_set_pos(g_ls_music_meta, 90, 21);
    lv_obj_set_width(g_ls_music_meta, LS_MUSIC_CARD_W - 108);
    lv_label_set_long_mode(g_ls_music_meta, LV_LABEL_LONG_DOT);
    lv_obj_clear_flag(g_ls_music_meta, LV_OBJ_FLAG_CLICKABLE);

    g_ls_music_title = shelf_ui_label(g_ls_music_slide, "", SHELF_FONT_BODY_LG,
                                      SHELF_DARK_ON_SURFACE);
    lv_obj_set_pos(g_ls_music_title, 76, 44);
    lv_obj_set_width(g_ls_music_title, LS_MUSIC_CARD_W - 94);
    lv_label_set_long_mode(g_ls_music_title, LV_LABEL_LONG_DOT);
    lv_obj_clear_flag(g_ls_music_title, LV_OBJ_FLAG_CLICKABLE);

    shelf_swipe_cfg_t mcfg;
    memset(&mcfg, 0, sizeof(mcfg));
    mcfg.host = g_ls_music_host;
    mcfg.card = g_ls_music_slide;
    mcfg.style = SHELF_SWIPE_STYLE_GLASS_DARK;
    mcfg.allow_left = true;
    mcfg.allow_right = true;
    mcfg.spring_in = true;
    mcfg.compact = false;
    mcfg.threshold_pct = 32;
    mcfg.on_peek = ls_music_peek_cb;
    mcfg.on_commit = ls_music_commit_cb;
    shelf_ui_swipe_deck_attach(&g_ls_music_swipe, &mcfg);

    /* Forward vertical upward drag on the music slide into lockscreen unlock! */
    lv_obj_add_event_cb(g_ls_music_slide, lock_swipe_drag_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_ls_music_slide, lock_swipe_drag_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(g_ls_music_slide, lock_swipe_drag_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(g_ls_music_slide, lock_swipe_drag_cb, LV_EVENT_PRESS_LOST, NULL);

    /* Clean 3px accent progress line. */
    lv_obj_t * prog_track = shelf_ui_box(g_ls_music_card, 18, 90, LS_PROG_W, 3);
    lv_obj_set_style_bg_color(prog_track, lv_color_hex(SHELF_DARK_SURFACE_HIGH), 0);
    lv_obj_set_style_bg_opa(prog_track, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(prog_track, 2, 0);
    lv_obj_clear_flag(prog_track, LV_OBJ_FLAG_CLICKABLE);

    g_ls_music_prog_fill = shelf_ui_box(prog_track, 0, 0, 0, 3);
    lv_obj_set_style_bg_color(g_ls_music_prog_fill, lv_color_hex(acc), 0);
    lv_obj_set_style_bg_opa(g_ls_music_prog_fill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_ls_music_prog_fill, 2, 0);
    lv_obj_clear_flag(g_ls_music_prog_fill, LV_OBJ_FLAG_CLICKABLE);

    /* 3 crisp 48x48 transport buttons: Prev / Play-Pause / Next. */
    shelf_ui_button(g_ls_music_card, 108, 112, 48, 48,
                    SHELF_BTN_ICON_DARK, "skip_previous_fill", NULL,
                    ls_transport_cb, (void *) "prev");

    lv_obj_t * play_btn = shelf_ui_button(g_ls_music_card, 192, 112, 48, 48,
                                          SHELF_BTN_FILLED, "play_arrow_fill", NULL,
                                          ls_transport_cb, (void *) "toggle");
    g_ls_music_play_icon = lv_obj_get_child_count(play_btn) > 0 ? lv_obj_get_child(play_btn, 0) : NULL;

    shelf_ui_button(g_ls_music_card, 276, 112, 48, 48,
                    SHELF_BTN_ICON_DARK, "skip_next_fill", NULL,
                    ls_transport_cb, (void *) "next");

    lv_obj_add_flag(g_ls_music_card, LV_OBJ_FLAG_HIDDEN);

    /* Swipe-up unlock pill (requires real upward drag >= 80px; never single-tap). */
    g_ls_hint = shelf_ui_box(g_ls_content, (SHELF_W - 224) / 2, LS_HINT_BASE_Y, 224, 52);
    lv_obj_add_style(g_ls_hint, &s_ls_hint_style, 0);
    lv_obj_add_style(g_ls_hint, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
    lv_obj_add_flag(g_ls_hint, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_ls_hint, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_ls_hint, lock_swipe_drag_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_ls_hint, lock_swipe_drag_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(g_ls_hint, lock_swipe_drag_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(g_ls_hint, lock_swipe_drag_cb, LV_EVENT_PRESS_LOST, NULL);

    lv_obj_set_flex_flow(g_ls_hint, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_ls_hint, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g_ls_hint, 8, 0);
    g_ls_hint_icon = shelf_ui_icon(g_ls_hint, "arrow_upward", 0, 0, 18, acc);
    shelf_ui_label(g_ls_hint, "向上滑动解锁", SHELF_FONT_BODY, SHELF_DARK_ON_SURFACE);

    /* Bottom visual indicator pill. */
    lv_obj_t * bar = shelf_ui_box(g_ls_content, (SHELF_W - 134) / 2, SHELF_HOME_PILL_Y, 134, 5);
    lv_obj_set_style_bg_color(bar, lv_color_hex(SHELF_DARK_ON_SURFACE), 0);
    lv_obj_set_style_bg_opa(bar, 120, 0);
    lv_obj_set_style_radius(bar, 3, 0);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_CLICKABLE);

    show_immediate(false);
    shelf_svc_add_theme_listener(apply_lockscreen_theme, NULL);
}

void shelf_lockscreen_set_locked(bool locked)
{
    g_ls_locked = locked;
    if (!locked && g_ls_visible) show_immediate(false);
}

bool shelf_lockscreen_is_locked(void)
{
    return g_ls_locked;
}

void shelf_lockscreen_show(bool show)
{
    if (!g_ls_inited) return;
    if (show) show_immediate(true);
    else show_immediate(false);
}

void shelf_lockscreen_lock_now(void)
{
    if (!g_ls_inited) return;
    g_ls_locked = true;
    show_immediate(true);
    shelf_log("lockscreen: locked");
}

#ifdef HOST_PREVIEW
void shelf_lockscreen_preview_peek(int dx)
{
    if (!g_ls_inited) return;
    shelf_ui_swipe_deck_preview_offset(&g_ls_music_swipe, dx);
}

void shelf_lockscreen_preview_drag(int dy)
{
    if (!g_ls_inited || !g_ls_visible) return;
    lv_anim_delete(g_ls_root, NULL);
    if (g_ls_content) lv_anim_delete(g_ls_content, NULL);
    if (g_ls_hint) lv_anim_delete(g_ls_hint, NULL);
    ls_apply_drag(dy);
}
#endif
