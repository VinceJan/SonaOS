#include "shelf_lockscreen.h"
#include "shelf_ui_kit.h"
#include "shelf_audio.h"
#include "shelf_keys.h"
#include "shelf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define LS_TEXT_ALABASTER  0xF5F3EE
#define LS_DISMISS_MS      220
#define LS_DISMISS_SHIFT_Y (-160)
#define LS_HINT_BASE_Y     678
#define LS_UNLOCK_DRAG_PX  60
#define LS_PROG_W          396
#define LS_HOLD_BG         0x342310
#define LS_HOLD_BG_PRESSED 0x4A3217
#define LS_HOLD_BORDER     0xC98229
#define LS_HOLD_FG         0xF4B35B

static lv_obj_t * g_ls_root;
static lv_obj_t * g_ls_time;
static lv_obj_t * g_ls_date;
static lv_obj_t * g_ls_batt;
static lv_obj_t * g_ls_hold_badge;
static lv_obj_t * g_ls_music_card;
static lv_obj_t * g_ls_music_dot;
static lv_obj_t * g_ls_music_meta;
static lv_obj_t * g_ls_music_title;
static lv_obj_t * g_ls_music_prog_fill;
static lv_obj_t * g_ls_music_play_icon;
static lv_obj_t * g_ls_hint;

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
static bool g_ls_drag_active;
static int32_t g_ls_drag_start_y;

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
    lv_style_set_bg_color(&s_ls_accent_style, lv_color_hex(SHELF_COL_PRIMARY));
    lv_style_set_bg_opa(&s_ls_accent_style, LV_OPA_COVER);
    lv_style_set_radius(&s_ls_accent_style, SHELF_RAD_PILL);

    lv_style_init(&s_ls_hold_style);
    lv_style_set_bg_color(&s_ls_hold_style, lv_color_hex(LS_HOLD_BG));
    lv_style_set_bg_opa(&s_ls_hold_style, LV_OPA_COVER);
    lv_style_set_radius(&s_ls_hold_style, SHELF_RAD_PILL);
    lv_style_set_border_width(&s_ls_hold_style, 1);
    lv_style_set_border_color(&s_ls_hold_style, lv_color_hex(LS_HOLD_BORDER));
    lv_style_set_border_opa(&s_ls_hold_style, LV_OPA_COVER);
    lv_style_set_shadow_width(&s_ls_hold_style, 0);

    lv_style_init(&s_ls_hold_pressed_style);
    lv_style_set_bg_color(&s_ls_hold_pressed_style, lv_color_hex(LS_HOLD_BG_PRESSED));
    lv_style_set_bg_opa(&s_ls_hold_pressed_style, LV_OPA_COVER);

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
        if (g_ls_have_bst && g_ls_bst.present && g_ls_bst.percent >= 0) {
            if (g_ls_bst.full) {
                snprintf(text, sizeof(text), "已充满 %d%%", g_ls_bst.percent);
                col = 0x4CD980;
            } else if (g_ls_bst.charging) {
                snprintf(text, sizeof(text), "%d%% · 充电中", g_ls_bst.percent);
                col = 0x4CD980;
            } else {
                snprintf(text, sizeof(text), "电量 %d%%", g_ls_bst.percent);
                col = g_ls_bst.percent < 10 ? SHELF_DARK_PRIMARY : SHELF_DARK_ON_VARIANT;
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
        bool show = shelf_audio_read_state(&st) &&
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
                    lv_color_hex(playing ? SHELF_DARK_PRIMARY : SHELF_DARK_ON_VARIANT), 0);
            }
            if (g_ls_music_title && strcmp(g_ls_last_music_title, st.title) != 0) {
                snprintf(g_ls_last_music_title, sizeof(g_ls_last_music_title), "%s", st.title);
                lv_label_set_text(g_ls_music_title, st.title);
            }
            if (g_ls_music_dot && playing != g_ls_last_music_playing) {
                lv_obj_set_style_bg_color(g_ls_music_dot,
                    lv_color_hex(playing ? SHELF_COL_PRIMARY : SHELF_DARK_ON_MUTED), 0);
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

void shelf_lockscreen_update(const shelf_battery_state_t * bst)
{
    if (bst) {
        g_ls_bst = *bst;
        g_ls_have_bst = true;
    }
    if (g_ls_inited && g_ls_visible) update_labels();
}

static void unlock_anim_done(lv_anim_t * a)
{
    (void) a;
    if (g_ls_locked) return;
    g_ls_visible = false;
    if (g_ls_root) {
        lv_obj_add_flag(g_ls_root, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_y(g_ls_root, 0);
        lv_obj_set_style_opa(g_ls_root, LV_OPA_COVER, 0);
    }
}

static void show_immediate(bool show)
{
    if (!g_ls_root) return;
    g_ls_drag_active = false;
    lv_anim_delete(g_ls_root, NULL);
    lv_obj_set_y(g_ls_root, 0);
    lv_obj_set_style_opa(g_ls_root, LV_OPA_COVER, 0);
    if (g_ls_hint) lv_obj_set_y(g_ls_hint, LS_HINT_BASE_Y);
    if (show) {
        lv_obj_remove_flag(g_ls_root, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(g_ls_root);
        g_ls_visible = true;
        update_labels();
    } else {
        lv_obj_add_flag(g_ls_root, LV_OBJ_FLAG_HIDDEN);
        g_ls_visible = false;
    }
}

static void begin_unlock(void)
{
    if (!g_ls_inited || !g_ls_visible) return;
    g_ls_drag_active = false;
    g_ls_locked = false;
    if (!g_ls_root) return;
    if (g_ls_hint) lv_obj_set_y(g_ls_hint, LS_HINT_BASE_Y);
    lv_anim_delete(g_ls_root, NULL);
    shelf_anim_move_y(g_ls_root, LS_DISMISS_SHIFT_Y, LS_DISMISS_MS, NULL);
    shelf_anim_opa(g_ls_root, LV_OPA_COVER, LV_OPA_TRANSP, LS_DISMISS_MS, unlock_anim_done);
}

static void lock_gesture_cb(lv_event_t * e)
{
    lv_indev_t * indev = lv_event_get_indev(e);
    if (!indev) return;
    if (lv_indev_get_gesture_dir(indev) == LV_DIR_TOP)
        begin_unlock();
}

static void lock_swipe_drag_cb(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t * indev = lv_indev_active();
    lv_point_t pt = {0, 0};
    if (indev) lv_indev_get_point(indev, &pt);

    if (code == LV_EVENT_PRESSED) {
        g_ls_drag_active = true;
        g_ls_drag_start_y = pt.y;
    } else if (code == LV_EVENT_PRESSING) {
        if (!g_ls_drag_active || !indev) return;
        int32_t dy = g_ls_drag_start_y - pt.y;
        if (dy >= LS_UNLOCK_DRAG_PX) {
            begin_unlock();
            return;
        }
        if (g_ls_hint) {
            int32_t shift = dy > 0 ? (dy / 3) : 0;
            if (shift > 22) shift = 22;
            lv_obj_set_y(g_ls_hint, LS_HINT_BASE_Y - shift);
        }
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (!g_ls_drag_active) return;
        g_ls_drag_active = false;
        if (code == LV_EVENT_RELEASED && indev &&
            (g_ls_drag_start_y - pt.y) >= LS_UNLOCK_DRAG_PX) {
            begin_unlock();
        } else if (g_ls_hint) {
            lv_obj_set_y(g_ls_hint, LS_HINT_BASE_Y);
        }
    }
}

static void hold_badge_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (!shelf_keys_is_hold()) return;
    shelf_keys_set_hold(false);
    update_labels();
    shelf_ui_show_toast("按键锁定已解除");
}

static void ls_transport_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    const char * cmd = (const char *) lv_event_get_user_data(e);
    if (cmd) shelf_audio_command("%s", cmd);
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
    load_cfg();
    init_ls_styles();

    /* Solid Warm Obsidian (#141312) — zero vertical gradients, zero banding. */
    g_ls_root = shelf_ui_box(lv_layer_top(), 0, 0, SHELF_W, SHELF_H);
    lv_obj_add_style(g_ls_root, &g_shelf_styles.page_dark, 0);
    lv_obj_add_flag(g_ls_root, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_ls_root, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_ls_root, lock_gesture_cb, LV_EVENT_GESTURE, NULL);
    lv_obj_add_event_cb(g_ls_root, lock_swipe_drag_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_ls_root, lock_swipe_drag_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(g_ls_root, lock_swipe_drag_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(g_ls_root, lock_swipe_drag_cb, LV_EVENT_PRESS_LOST, NULL);
    lv_obj_add_event_cb(g_ls_root, lock_backdrop_cb, LV_EVENT_SHORT_CLICKED, NULL);

    /* Top status pill (left) + battery readout (right). */
    lv_obj_t * status_chip = shelf_ui_box(g_ls_root, 24, 42, 114, 30);
    lv_obj_add_style(status_chip, &s_ls_chip_style, 0);
    lv_obj_clear_flag(status_chip, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t * chip_dot = shelf_ui_box(status_chip, 14, 11, 7, 7);
    lv_obj_add_style(chip_dot, &s_ls_accent_style, 0);
    lv_obj_clear_flag(chip_dot, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t * tag = shelf_ui_label(status_chip, "SHELF", SHELF_FONT_CAPTION, SHELF_DARK_ON_VARIANT);
    lv_obj_set_style_text_letter_space(tag, 2, 0);
    lv_obj_set_pos(tag, 30, 7);

    g_ls_batt = shelf_ui_label(g_ls_root, "", SHELF_FONT_CAPTION, SHELF_DARK_ON_VARIANT);
    lv_obj_set_style_text_align(g_ls_batt, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(g_ls_batt, 260, 49);
    lv_obj_set_size(g_ls_batt, 196, 20);

    /* Hero 72px Warm Alabaster time + Acoustic Terracotta accent divider + date. */
    g_ls_time = shelf_ui_label(g_ls_root, "--:--", SHELF_FONT_HERO, LS_TEXT_ALABASTER);
    lv_obj_set_style_text_align(g_ls_time, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(g_ls_time, 0, 152);
    lv_obj_set_size(g_ls_time, SHELF_W, 100);

    lv_obj_t * divider = shelf_ui_box(g_ls_root, (SHELF_W - 40) / 2, 266, 40, 3);
    lv_obj_add_style(divider, &s_ls_accent_style, 0);
    lv_obj_clear_flag(divider, LV_OBJ_FLAG_CLICKABLE);

    g_ls_date = shelf_ui_label(g_ls_root, "", SHELF_FONT_BODY_LG, SHELF_DARK_ON_VARIANT);
    lv_obj_set_style_text_align(g_ls_date, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(g_ls_date, 0, 286);
    lv_obj_set_size(g_ls_date, SHELF_W, 28);

    /* Subtle amber Pocket HOLD badge (tappable to unlock HOLD). */
    g_ls_hold_badge = shelf_ui_box(g_ls_root, (SHELF_W - 196) / 2, 334, 196, 36);
    lv_obj_add_style(g_ls_hold_badge, &s_ls_hold_style, 0);
    lv_obj_add_style(g_ls_hold_badge, &s_ls_hold_pressed_style, LV_STATE_PRESSED);
    lv_obj_add_flag(g_ls_hold_badge, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_ls_hold_badge, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_ls_hold_badge, hold_badge_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_set_flex_flow(g_ls_hold_badge, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_ls_hold_badge, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g_ls_hold_badge, 6, 0);
    shelf_ui_icon(g_ls_hold_badge, "lock", 0, 0, 16, LS_HOLD_FG);
    shelf_ui_label(g_ls_hold_badge, "HOLD · 按键已锁定", SHELF_FONT_CAPTION, LS_HOLD_FG);
    lv_obj_add_flag(g_ls_hold_badge, LV_OBJ_FLAG_HIDDEN);

    /* Interactive typography-only playback card (zero extra cover decode). */
    g_ls_music_card = shelf_ui_box(g_ls_root, 24, 418, SHELF_W - 48, 176);
    lv_obj_add_style(g_ls_music_card, &g_shelf_styles.card_dark, 0);
    lv_obj_add_flag(g_ls_music_card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_ls_music_card, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_ls_music_card, lock_backdrop_cb, LV_EVENT_SHORT_CLICKED, NULL);

    lv_obj_t * icon_ring = shelf_ui_box(g_ls_music_card, 18, 18, 44, 44);
    lv_obj_set_style_bg_color(icon_ring, lv_color_hex(SHELF_DARK_SURFACE), 0);
    lv_obj_set_style_bg_opa(icon_ring, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(icon_ring, 22, 0);
    lv_obj_clear_flag(icon_ring, LV_OBJ_FLAG_CLICKABLE);
    shelf_ui_icon(icon_ring, "music_note", 11, 11, 22, SHELF_DARK_PRIMARY);

    g_ls_music_dot = shelf_ui_box(g_ls_music_card, 76, 23, 7, 7);
    lv_obj_add_style(g_ls_music_dot, &s_ls_accent_style, 0);
    lv_obj_clear_flag(g_ls_music_dot, LV_OBJ_FLAG_CLICKABLE);

    g_ls_music_meta = shelf_ui_label(g_ls_music_card, "", SHELF_FONT_CAPTION, SHELF_DARK_PRIMARY);
    lv_obj_set_pos(g_ls_music_meta, 90, 18);
    lv_obj_set_width(g_ls_music_meta, SHELF_W - 48 - 108);
    lv_label_set_long_mode(g_ls_music_meta, LV_LABEL_LONG_DOT);

    g_ls_music_title = shelf_ui_label(g_ls_music_card, "", SHELF_FONT_BODY_LG, LS_TEXT_ALABASTER);
    lv_obj_set_pos(g_ls_music_title, 76, 41);
    lv_obj_set_width(g_ls_music_title, SHELF_W - 48 - 94);
    lv_label_set_long_mode(g_ls_music_title, LV_LABEL_LONG_DOT);

    /* Clean 3px Terracotta progress line. */
    lv_obj_t * prog_track = shelf_ui_box(g_ls_music_card, 18, 84, LS_PROG_W, 3);
    lv_obj_set_style_bg_color(prog_track, lv_color_hex(SHELF_DARK_SURFACE_HIGH), 0);
    lv_obj_set_style_bg_opa(prog_track, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(prog_track, 2, 0);
    lv_obj_clear_flag(prog_track, LV_OBJ_FLAG_CLICKABLE);

    g_ls_music_prog_fill = shelf_ui_box(prog_track, 0, 0, 0, 3);
    lv_obj_set_style_bg_color(g_ls_music_prog_fill, lv_color_hex(SHELF_DARK_PRIMARY), 0);
    lv_obj_set_style_bg_opa(g_ls_music_prog_fill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_ls_music_prog_fill, 2, 0);
    lv_obj_clear_flag(g_ls_music_prog_fill, LV_OBJ_FLAG_CLICKABLE);

    /* 3 crisp 48x48 transport buttons: Prev / Play-Pause / Next. */
    shelf_ui_button(g_ls_music_card, 108, 106, 48, 48,
                    SHELF_BTN_ICON_DARK, "skip_previous_fill", NULL,
                    ls_transport_cb, (void *) "prev");

    lv_obj_t * play_btn = shelf_ui_button(g_ls_music_card, 192, 106, 48, 48,
                                          SHELF_BTN_FILLED, "play_arrow_fill", NULL,
                                          ls_transport_cb, (void *) "toggle");
    g_ls_music_play_icon = lv_obj_get_child_count(play_btn) > 0 ? lv_obj_get_child(play_btn, 0) : NULL;

    shelf_ui_button(g_ls_music_card, 276, 106, 48, 48,
                    SHELF_BTN_ICON_DARK, "skip_next_fill", NULL,
                    ls_transport_cb, (void *) "next");

    lv_obj_add_flag(g_ls_music_card, LV_OBJ_FLAG_HIDDEN);

    /* Swipe-up unlock pill (requires real upward swipe >= 60px; never single-tap). */
    g_ls_hint = shelf_ui_box(g_ls_root, (SHELF_W - 224) / 2, LS_HINT_BASE_Y, 224, 52);
    lv_obj_add_style(g_ls_hint, &s_ls_hint_style, 0);
    lv_obj_add_style(g_ls_hint, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
    lv_obj_add_flag(g_ls_hint, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_ls_hint, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_ls_hint, lock_gesture_cb, LV_EVENT_GESTURE, NULL);
    lv_obj_add_event_cb(g_ls_hint, lock_swipe_drag_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_ls_hint, lock_swipe_drag_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(g_ls_hint, lock_swipe_drag_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(g_ls_hint, lock_swipe_drag_cb, LV_EVENT_PRESS_LOST, NULL);

    lv_obj_set_flex_flow(g_ls_hint, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_ls_hint, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g_ls_hint, 8, 0);
    shelf_ui_icon(g_ls_hint, "arrow_upward", 0, 0, 18, SHELF_DARK_PRIMARY);
    shelf_ui_label(g_ls_hint, "向上滑动解锁", SHELF_FONT_BODY, LS_TEXT_ALABASTER);

    /* Bottom visual indicator pill. */
    lv_obj_t * bar = shelf_ui_box(g_ls_root, (SHELF_W - 134) / 2, SHELF_HOME_PILL_Y, 134, 5);
    lv_obj_set_style_bg_color(bar, lv_color_hex(LS_TEXT_ALABASTER), 0);
    lv_obj_set_style_bg_opa(bar, 120, 0);
    lv_obj_set_style_radius(bar, 3, 0);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_CLICKABLE);

    show_immediate(false);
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
