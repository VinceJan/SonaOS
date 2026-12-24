#define _GNU_SOURCE
#include "settings_internal.h"

#include "shelf_battery.h"
#include "shelf_ime.h"
#include "shelf_keys.h"
#include "shelf_lockscreen.h"
#include "shelf_power.h"

#include <stdio.h>
#include <string.h>
#ifndef HOST_PREVIEW
#include <sys/statvfs.h>
#endif

static shelf_switch_t g_key_off_vol_sw;
static shelf_switch_t g_key_off_play_sw;
static shelf_switch_t g_key_hold_sw;
static lv_obj_t * g_key_action_labels[SHELF_KEY_COUNT][3];

static shelf_switch_t g_lock_switch;
static lv_obj_t * g_lock_sub_lbl;

static lv_obj_t * g_bright_slider;
static lv_obj_t * g_bright_value;
static lv_obj_t * g_bright_chips[4];
static lv_obj_t * g_auto_off_chips[5];
static lv_obj_t * g_idle_shut_chips[4];

static bool g_about_tech_open;
static lv_obj_t * g_about_tech_card;
static lv_obj_t * g_about_tech_body;
static lv_obj_t * g_about_tech_state_lbl;

void settings_system_reset(void)
{
    memset(&g_key_off_vol_sw, 0, sizeof(g_key_off_vol_sw));
    memset(&g_key_off_play_sw, 0, sizeof(g_key_off_play_sw));
    memset(&g_key_hold_sw, 0, sizeof(g_key_hold_sw));
    memset(g_key_action_labels, 0, sizeof(g_key_action_labels));

    memset(&g_lock_switch, 0, sizeof(g_lock_switch));
    g_lock_sub_lbl = NULL;

    g_bright_slider = NULL;
    g_bright_value = NULL;
    memset(g_bright_chips, 0, sizeof(g_bright_chips));
    memset(g_auto_off_chips, 0, sizeof(g_auto_off_chips));
    memset(g_idle_shut_chips, 0, sizeof(g_idle_shut_chips));

    g_about_tech_open = false;
    g_about_tech_card = NULL;
    g_about_tech_body = NULL;
    g_about_tech_state_lbl = NULL;
}

/* =================================================== Appearance & Theme Studio */

static bool color_is_bright(uint32_t hex)
{
    uint32_t r = (hex >> 16) & 0xFFu;
    uint32_t g = (hex >> 8) & 0xFFu;
    uint32_t b = hex & 0xFFu;
    return (r * 299u + g * 587u + b * 114u) > 175000u;
}

static void theme_preset_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int id = (int) (intptr_t) lv_event_get_user_data(e);
    if (id < 0 || id >= shelf_theme_preset_count()) return;
    if (id == shelf_theme_preset_get() && !shelf_theme_has_custom_overrides()) return;
    shelf_theme_preset_set(id);
}

static void theme_accent_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int id = (int) (intptr_t) lv_event_get_user_data(e);
    if (id < 0 || id >= shelf_theme_accent_count()) return;
    shelf_theme_accent_set(id);
}

static void theme_reload_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    bool ok = shelf_theme_reload();
    shelf_svc_toast(ok ? "已重新加载 theme.cfg" : "未找到自定义 theme.cfg");
}

static void theme_reset_custom_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (!shelf_theme_has_custom_overrides()) return;
    shelf_theme_reset_custom();
    shelf_svc_toast("已恢复内置预设配色");
}

void settings_build_theme_page(void)
{
    settings_build_header("主题与配色", "预设主题、强调色与自定义配色");

    lv_obj_t * sc = settings_build_scroll();
    const shelf_palette_t * p = shelf_theme_active();
    int active_preset = shelf_theme_preset_get();
    int active_accent = shelf_theme_accent_get();
    bool has_custom = shelf_theme_has_custom_overrides();

    /* 1. Live Mini Preview Card (440x126, r=20) */
    lv_obj_t * preview = shelf_ui_box(sc, SHELF_MARGIN_X, 6, SHELF_CONTENT_W, 126);
    lv_obj_set_style_bg_color(preview, lv_color_hex(p->canvas), 0);
    lv_obj_set_style_bg_opa(preview, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(preview, SHELF_RAD_LG, 0);
    lv_obj_set_style_border_width(preview, 1, 0);
    lv_obj_set_style_border_color(preview, lv_color_hex(p->outline), 0);
    lv_obj_set_style_border_opa(preview, LV_OPA_COVER, 0);
    lv_obj_set_style_clip_corner(preview, true, 0);
    lv_obj_clear_flag(preview, LV_OBJ_FLAG_CLICKABLE);

    /* Miniature status strip */
    lv_obj_t * mini_time = shelf_ui_label(preview, "10:42", SHELF_FONT_CAPTION, p->on_surface_muted);
    lv_obj_set_pos(mini_time, 18, 7);

    lv_obj_t * mini_mode = shelf_ui_label(preview, p->is_dark ? "暗夜模式" : "日间模式",
                                          SHELF_FONT_CAPTION, p->on_surface_muted);
    lv_obj_set_pos(mini_mode, 336, 7);
    lv_obj_set_width(mini_mode, 86);
    lv_obj_set_style_text_align(mini_mode, LV_TEXT_ALIGN_RIGHT, 0);

    /* Miniature elevated surface card inside preview */
    lv_obj_t * pcard = shelf_ui_box(preview, 14, 28, SHELF_CONTENT_W - 28, 86);
    lv_obj_set_style_bg_color(pcard, lv_color_hex(p->surface_card), 0);
    lv_obj_set_style_bg_opa(pcard, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(pcard, SHELF_RAD_MD, 0);
    lv_obj_set_style_border_width(pcard, 1, 0);
    lv_obj_set_style_border_color(pcard, lv_color_hex(p->outline_subtle), 0);
    lv_obj_set_style_border_opa(pcard, LV_OPA_COVER, 0);
    lv_obj_clear_flag(pcard, LV_OBJ_FLAG_CLICKABLE);

    /* Tonal icon emblem */
    lv_obj_t * emblem = shelf_ui_box(pcard, 14, 14, 40, 40);
    lv_obj_set_style_bg_color(emblem, lv_color_hex(p->primary_container), 0);
    lv_obj_set_style_bg_opa(emblem, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(emblem, 12, 0);
    lv_obj_clear_flag(emblem, LV_OBJ_FLAG_CLICKABLE);
    shelf_ui_icon(emblem, "palette", 10, 10, 20, p->primary);

    /* Headline + muted caption */
    lv_obj_t * ptitle = shelf_ui_label(pcard, "SonaOS 实时预览", SHELF_FONT_BODY, p->on_surface);
    lv_obj_set_pos(ptitle, 66, 12);

    char psub_buf[64];
    snprintf(psub_buf, sizeof(psub_buf), "%s · %s%s",
             shelf_theme_preset_title(active_preset),
             shelf_theme_accent_title(active_accent),
             has_custom ? " · 自定义" : "");
    lv_obj_t * psub = shelf_ui_label(pcard, psub_buf, SHELF_FONT_CAPTION, p->on_surface_muted);
    lv_obj_set_pos(psub, 66, 33);
    lv_obj_set_size(psub, 264, 16);
    lv_label_set_long_mode(psub, LV_LABEL_LONG_DOT);

    /* Miniature active switch */
    lv_obj_t * msw = shelf_ui_box(pcard, 348, 16, 48, 26);
    lv_obj_set_style_bg_color(msw, lv_color_hex(p->primary), 0);
    lv_obj_set_style_bg_opa(msw, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(msw, SHELF_RAD_PILL, 0);
    lv_obj_clear_flag(msw, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t * mthumb = shelf_ui_box(msw, 25, 3, 20, 20);
    lv_obj_set_style_bg_color(mthumb, lv_color_hex(p->on_primary), 0);
    lv_obj_set_style_bg_opa(mthumb, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(mthumb, SHELF_RAD_PILL, 0);
    lv_obj_clear_flag(mthumb, LV_OBJ_FLAG_CLICKABLE);

    /* Miniature primary filled pill + tonal chip + secondary chip */
    lv_obj_t * mpill = shelf_ui_box(pcard, 66, 56, 78, 22);
    lv_obj_set_style_bg_color(mpill, lv_color_hex(p->primary), 0);
    lv_obj_set_style_bg_opa(mpill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(mpill, SHELF_RAD_PILL, 0);
    lv_obj_clear_flag(mpill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t * mpill_l = shelf_ui_label(mpill, "主要操作", SHELF_FONT_CAPTION, p->on_primary);
    lv_obj_center(mpill_l);

    lv_obj_t * mchip = shelf_ui_box(pcard, 152, 56, 78, 22);
    lv_obj_set_style_bg_color(mchip, lv_color_hex(p->primary_container), 0);
    lv_obj_set_style_bg_opa(mchip, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(mchip, SHELF_RAD_PILL, 0);
    lv_obj_clear_flag(mchip, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t * mchip_l = shelf_ui_label(mchip, "选中标签", SHELF_FONT_CAPTION, p->on_primary_container);
    lv_obj_center(mchip_l);

    lv_obj_t * mchip2 = shelf_ui_box(pcard, 238, 56, 72, 22);
    lv_obj_set_style_bg_color(mchip2, lv_color_hex(p->secondary_container), 0);
    lv_obj_set_style_bg_opa(mchip2, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(mchip2, SHELF_RAD_PILL, 0);
    lv_obj_clear_flag(mchip2, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t * mchip2_l = shelf_ui_label(mchip2, "连接态", SHELF_FONT_CAPTION, p->on_secondary_container);
    lv_obj_center(mchip2_l);

    /* 2. 2x2 Built-in Theme Preset Grid */
    lv_obj_t * sec_preset = shelf_ui_label(sc, "内置主题预设", SHELF_FONT_CAPTION,
                                           SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(sec_preset, 26, 146);

    int preset_cnt = shelf_theme_preset_count();
    const int tile_w = 214;
    const int tile_h = 104;
    const int grid_y = 168;

    for (int i = 0; i < preset_cnt; i++) {
        int col = i % 2;
        int row = i / 2;
        bool selected = (i == active_preset);

        uint32_t pv_canvas = 0, pv_card = 0, pv_ink = 0;
        bool pv_dark = false;
        shelf_theme_preset_preview_colors(i, &pv_canvas, &pv_card, &pv_ink, &pv_dark);
        uint32_t pv_acc = shelf_theme_accent_color(active_accent, pv_dark);

        lv_obj_t * tile = shelf_ui_box(sc, SHELF_MARGIN_X + col * (tile_w + 12),
                                       grid_y + row * (tile_h + 12), tile_w, tile_h);
        lv_obj_set_style_bg_color(tile, lv_color_hex(SHELF_COL_SURFACE_CARD), 0);
        lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(tile, 18, 0);
        lv_obj_set_style_border_width(tile, selected ? 2 : 1, 0);
        lv_obj_set_style_border_color(tile, lv_color_hex(selected ? SHELF_COL_PRIMARY
                                                                  : SHELF_COL_OUTLINE_SUBTLE), 0);
        lv_obj_set_style_border_opa(tile, LV_OPA_COVER, 0);
        lv_obj_add_flag(tile, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(tile, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_style(tile, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        shelf_ui_add_tactile(tile, SHELF_TACTILE_NUDGE);
        lv_obj_add_event_cb(tile, theme_preset_cb, LV_EVENT_SHORT_CLICKED, (void *) (intptr_t) i);

        /* Swatch mini-window */
        lv_obj_t * sw = shelf_ui_box(tile, 12, 12, tile_w - 24, 50);
        lv_obj_set_style_bg_color(sw, lv_color_hex(pv_canvas), 0);
        lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(sw, 12, 0);
        lv_obj_set_style_border_width(sw, 1, 0);
        lv_obj_set_style_border_color(sw, lv_color_hex(shelf_color_mix_hex(pv_ink, pv_canvas, 20)), 0);
        lv_obj_set_style_border_opa(sw, LV_OPA_COVER, 0);
        lv_obj_clear_flag(sw, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t * mini_c = shelf_ui_box(sw, 8, 8, 114, 34);
        lv_obj_set_style_bg_color(mini_c, lv_color_hex(pv_card), 0);
        lv_obj_set_style_bg_opa(mini_c, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(mini_c, 8, 0);
        lv_obj_clear_flag(mini_c, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t * bar1 = shelf_ui_box(mini_c, 8, 9, 62, 5);
        lv_obj_set_style_bg_color(bar1, lv_color_hex(pv_ink), 0);
        lv_obj_set_style_bg_opa(bar1, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(bar1, 3, 0);
        lv_obj_clear_flag(bar1, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t * bar2 = shelf_ui_box(mini_c, 8, 20, 40, 4);
        lv_obj_set_style_bg_color(bar2, lv_color_hex(shelf_color_mix_hex(pv_ink, pv_card, 42)), 0);
        lv_obj_set_style_bg_opa(bar2, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(bar2, 2, 0);
        lv_obj_clear_flag(bar2, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t * acc_pill = shelf_ui_box(sw, 130, 14, 48, 22);
        lv_obj_set_style_bg_color(acc_pill, lv_color_hex(pv_acc), 0);
        lv_obj_set_style_bg_opa(acc_pill, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(acc_pill, 11, 0);
        lv_obj_clear_flag(acc_pill, LV_OBJ_FLAG_CLICKABLE);

        /* Preset name & active ring indicator */
        lv_obj_t * nm = shelf_ui_label(tile, shelf_theme_preset_title(i),
                                       SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
        lv_obj_set_pos(nm, 14, 71);

        lv_obj_t * tag = shelf_ui_label(tile, pv_dark ? "暗夜" : "日间",
                                        SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(tag, 108, 73);

        if (selected) {
            shelf_ui_icon(tile, "check_circle_fill", tile_w - 32, 69, 20, SHELF_COL_PRIMARY);
        }
    }

    /* 3. 5 Circular Accent Swatches */
    int acc_sec_y = grid_y + ((preset_cnt + 1) / 2) * (tile_h + 12) + 6;
    lv_obj_t * sec_accent = shelf_ui_label(sc, "强调色", SHELF_FONT_CAPTION,
                                           SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(sec_accent, 26, acc_sec_y);

    lv_obj_t * acc_card = shelf_ui_card_group(sc, acc_sec_y + 22, 108);
    int accent_cnt = shelf_theme_accent_count();
    int slot_w = (SHELF_CONTENT_W - 20) / (accent_cnt > 0 ? accent_cnt : 1);

    for (int i = 0; i < accent_cnt; i++) {
        bool selected = (i == active_accent);
        uint32_t acc_hex = shelf_theme_accent_color(i, p->is_dark);

        lv_obj_t * slot = shelf_ui_box(acc_card, 10 + i * slot_w, 8, slot_w, 92);
        lv_obj_set_style_radius(slot, 14, 0);
        lv_obj_add_flag(slot, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(slot, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_style(slot, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        shelf_ui_add_tactile(slot, SHELF_TACTILE_NUDGE);
        lv_obj_add_event_cb(slot, theme_accent_cb, LV_EVENT_SHORT_CLICKED, (void *) (intptr_t) i);

        /* Outer ring (46x46) */
        lv_obj_t * ring = shelf_ui_box(slot, (slot_w - 46) / 2, 10, 46, 46);
        lv_obj_set_style_radius(ring, 23, 0);
        lv_obj_set_style_bg_color(ring, lv_color_hex(SHELF_COL_SURFACE_CARD), 0);
        lv_obj_set_style_bg_opa(ring, selected ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(ring, selected ? 2 : 0, 0);
        lv_obj_set_style_border_color(ring, lv_color_hex(acc_hex), 0);
        lv_obj_set_style_border_opa(ring, LV_OPA_COVER, 0);
        lv_obj_clear_flag(ring, LV_OBJ_FLAG_CLICKABLE);

        /* Inner circular color swatch (36x36) */
        lv_obj_t * dot = shelf_ui_box(ring, 5, 5, 36, 36);
        lv_obj_set_style_bg_color(dot, lv_color_hex(acc_hex), 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(dot, 18, 0);
        lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_center(dot);

        if (selected) {
            uint32_t chk_col = color_is_bright(acc_hex) ? SHELF_LIGHT_ON_SURFACE
                                                        : SHELF_LIGHT_ON_PRIMARY;
            lv_obj_t * chk = shelf_ui_icon(dot, "check", 0, 0, 18, chk_col);
            lv_obj_center(chk);
        }

        lv_obj_t * albl = shelf_ui_label(slot, shelf_theme_accent_title(i), SHELF_FONT_CAPTION,
                                         selected ? SHELF_COL_PRIMARY : SHELF_COL_ON_SURFACE_VARIANT);
        lv_obj_set_pos(albl, 0, 64);
        lv_obj_set_width(albl, slot_w);
        lv_obj_set_style_text_align(albl, LV_TEXT_ALIGN_CENTER, 0);
    }

    /* 4. User Custom Theme (theme.cfg) Card */
    int cfg_sec_y = acc_sec_y + 22 + 108 + 16;
    lv_obj_t * sec_cfg = shelf_ui_label(sc, "自定义色表", SHELF_FONT_CAPTION,
                                        SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(sec_cfg, 26, cfg_sec_y);

    lv_obj_t * cfg_card = shelf_ui_card_group(sc, cfg_sec_y + 22, 160);
    settings_make_cat_badge(cfg_card, 16, 16, "tune",
                            SHELF_COL_CAT_SYSTEM_BG, SHELF_COL_CAT_SYSTEM_FG);

    lv_obj_t * ct = shelf_ui_label(cfg_card,
                                   has_custom ? "已启用自定义色表" : "使用内置预设",
                                   SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(ct, 64, 14);

    lv_obj_t * cpath = shelf_ui_label(cfg_card, "/opt/shelf/theme.cfg",
                                      SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(cpath, 64, 40);

    lv_obj_t * cbadge = shelf_ui_badge(cfg_card, has_custom ? "自定义" : "预设",
                                       has_custom ? SHELF_COL_PRIMARY_CONTAINER : SHELF_COL_SURFACE_LOW,
                                       has_custom ? SHELF_COL_ON_PRIMARY_CONTAINER : SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_align(cbadge, LV_ALIGN_TOP_RIGHT, -16, 18);

    lv_obj_t * chint = shelf_ui_label(cfg_card,
                                      "可编辑 theme.cfg 覆盖 canvas、surface_card、primary 等色值",
                                      SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_set_pos(chint, 18, 66);
    lv_obj_set_size(chint, SHELF_CONTENT_W - 36, 20);
    lv_label_set_long_mode(chint, LV_LABEL_LONG_DOT);

    shelf_ui_button(cfg_card, 16, 100, 198, 44, SHELF_BTN_TONAL,
                    "refresh", "重新加载", theme_reload_cb, NULL);

    lv_obj_t * reset_btn = shelf_ui_button(cfg_card, 226, 100, 198, 44, SHELF_BTN_OUTLINED,
                                           NULL, "恢复预设", theme_reset_custom_cb, NULL);
    shelf_ui_set_disabled(reset_btn, !has_custom);

    shelf_ui_box(sc, 0, cfg_sec_y + 22 + 160 + 12, 1, 24);
}

/* =================================================== Hardware Keys Page */

static void key_binding_refresh_row(int key, int gesture)
{
    lv_obj_t * label = g_key_action_labels[key][gesture];
    if (!label) return;
    const shelf_keys_config_t * cfg = shelf_keys_config();
    shelf_key_action_t act = gesture == 0 ? cfg->tap[key] :
                             gesture == 1 ? cfg->double_tap[key] : cfg->hold[key];
    lv_label_set_text(label, shelf_key_action_title(act));
}

static void key_binding_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int code = (int) (intptr_t) lv_event_get_user_data(e);
    int key = code / 3;
    int gesture = code % 3;
    if (key < 0 || key >= SHELF_KEY_COUNT || gesture < 0 || gesture > 2) return;
    const shelf_keys_config_t * cfg = shelf_keys_config();
    shelf_key_action_t cur = gesture == 0 ? cfg->tap[key] :
                             gesture == 1 ? cfg->double_tap[key] : cfg->hold[key];
    shelf_key_action_t next = (shelf_key_action_t) (((int) cur + 1) % SHELF_ACT_COUNT);
    shelf_keys_set_binding((shelf_key_t) key, gesture, next);
    shelf_keys_save_config();
    key_binding_refresh_row(key, gesture);
}

static void key_off_vol_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    bool next = !shelf_keys_config()->screen_off_vol;
    shelf_keys_set_screen_off_vol(next);
    shelf_ui_switch_set(&g_key_off_vol_sw, next, true);
}

static void key_off_play_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    bool next = !shelf_keys_config()->screen_off_play;
    shelf_keys_set_screen_off_play(next);
    shelf_ui_switch_set(&g_key_off_play_sw, next, true);
}

static void key_hold_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    bool next = !shelf_keys_is_hold();
    shelf_keys_set_hold(next);
    shelf_ui_switch_set(&g_key_hold_sw, next, true);
    shelf_svc_toast(next ? "按键已锁定 (HOLD)" : "已解除按键锁定");
}

void settings_build_keys_page(void)
{
    settings_build_header("按键设置", "熄屏盲操、口袋锁定与物理按键映射");

    lv_obj_t * sc = settings_build_scroll();
    const shelf_keys_config_t * cfg = shelf_keys_config();

    int y = 6;
    lv_obj_t * off_hdr = shelf_ui_label(sc, "熄屏按键响应", SHELF_FONT_CAPTION, SHELF_COL_PRIMARY);
    lv_obj_set_pos(off_hdr, 26, y);
    y += 22;

    const int sw_row_h = 68;
    lv_obj_t * off_card = shelf_ui_card_group(sc, y, sw_row_h * 3);

    lv_obj_t * rv = shelf_ui_box(off_card, 0, 0, SHELF_CONTENT_W, sw_row_h);
    lv_obj_add_flag(rv, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(rv, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(rv, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_event_cb(rv, key_off_vol_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_t * rvt = shelf_ui_label(rv, "音量键", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(rvt, 20, 12);
    lv_obj_t * rvs = shelf_ui_label(rv, "熄屏时静默调节音量，不点亮屏幕",
                                    SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(rvs, 20, 40);
    shelf_ui_switch_create(&g_key_off_vol_sw, rv, SHELF_CONTENT_W - 56 - 14, (sw_row_h - 48) / 2,
                           cfg->screen_off_vol, SHELF_COL_PRIMARY, key_off_vol_cb, NULL);
    shelf_ui_divider(rv, 20, sw_row_h - 1, SHELF_CONTENT_W - 40, false);

    lv_obj_t * rp = shelf_ui_box(off_card, 0, sw_row_h, SHELF_CONTENT_W, sw_row_h);
    lv_obj_add_flag(rp, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(rp, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(rp, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_event_cb(rp, key_off_play_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_t * rpt = shelf_ui_label(rp, "播放切歌键", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(rpt, 20, 12);
    lv_obj_t * rps = shelf_ui_label(rp, "熄屏时控制播放暂停与切歌",
                                    SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(rps, 20, 40);
    shelf_ui_switch_create(&g_key_off_play_sw, rp, SHELF_CONTENT_W - 56 - 14, (sw_row_h - 48) / 2,
                           cfg->screen_off_play, SHELF_COL_PRIMARY, key_off_play_cb, NULL);
    shelf_ui_divider(rp, 20, sw_row_h - 1, SHELF_CONTENT_W - 40, false);

    lv_obj_t * rh = shelf_ui_box(off_card, 0, sw_row_h * 2, SHELF_CONTENT_W, sw_row_h);
    lv_obj_add_flag(rh, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(rh, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(rh, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_event_cb(rh, key_hold_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_t * rht = shelf_ui_label(rh, "按键锁定 (HOLD)", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(rht, 20, 12);
    lv_obj_t * rhs = shelf_ui_label(rh, "防误触模式，锁定时仅电源键可唤醒",
                                    SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(rhs, 20, 40);
    shelf_ui_switch_create(&g_key_hold_sw, rh, SHELF_CONTENT_W - 56 - 14, (sw_row_h - 48) / 2,
                           shelf_keys_is_hold(), SHELF_COL_WARNING, key_hold_cb, NULL);

    y += sw_row_h * 3 + 20;

    static const char * const key_titles[SHELF_KEY_COUNT] = {
        "电源键", "播放键", "下一曲键", "音量 +", "音量 -"
    };
    static const char * const gesture_names[3] = {"单击", "双击", "长按"};
    const int row_h = 56;
    for (int key = 0; key < SHELF_KEY_COUNT; key++) {
        lv_obj_t * heading = shelf_ui_label(sc, key_titles[key], SHELF_FONT_CAPTION,
                                            SHELF_COL_PRIMARY);
        lv_obj_set_pos(heading, 26, y);
        y += 22;

        lv_obj_t * card = shelf_ui_card_group(sc, y, row_h * 3);
        for (int gesture = 0; gesture < 3; gesture++) {
            int code = key * 3 + gesture;
            lv_obj_t * row = shelf_ui_box(card, 0, gesture * row_h, SHELF_CONTENT_W, row_h);
            lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_clear_flag(row, LV_OBJ_FLAG_GESTURE_BUBBLE);
            lv_obj_add_style(row, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
            lv_obj_add_event_cb(row, key_binding_cb, LV_EVENT_SHORT_CLICKED,
                                (void *) (intptr_t) code);

            lv_obj_t * gl = shelf_ui_label(row, gesture_names[gesture], SHELF_FONT_BODY,
                                           SHELF_COL_ON_SURFACE_VARIANT);
            lv_obj_set_pos(gl, 20, (row_h - 18) / 2);

            lv_obj_t * pill = shelf_ui_box(row, SHELF_CONTENT_W - 196, (row_h - 30) / 2, 178, 30);
            lv_obj_set_style_bg_color(pill, lv_color_hex(SHELF_COL_SURFACE_LOW), 0);
            lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
            lv_obj_set_style_radius(pill, 15, 0);
            lv_obj_clear_flag(pill, LV_OBJ_FLAG_CLICKABLE);

            lv_obj_t * act = shelf_ui_label(pill, "", SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
            lv_obj_center(act);
            g_key_action_labels[key][gesture] = act;
            key_binding_refresh_row(key, gesture);

            if (gesture < 2) shelf_ui_divider(row, 20, row_h - 1, SHELF_CONTENT_W - 40, false);
        }
        y += row_h * 3 + 16;
    }
    shelf_ui_box(sc, 0, y, 1, 24);
}

/* =================================================== Lockscreen Page */

static void lock_refresh_ui(bool animate)
{
    bool on = shelf_lockscreen_enabled_get();
    shelf_ui_switch_set(&g_lock_switch, on, animate);
    if (g_lock_sub_lbl) {
        lv_label_set_text(g_lock_sub_lbl,
                          on ? "熄屏后自动锁定，点亮屏幕时需上滑解锁"
                             : "关闭后仅熄灭屏幕，点亮后直接回到原界面");
    }
}

static void lock_toggle_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_lockscreen_set_enabled(!shelf_lockscreen_enabled_get());
    lock_refresh_ui(true);
}

static void lock_now_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_ime_hide();
    shelf_lockscreen_lock_now();
}

void settings_build_lock_page(void)
{
    settings_build_header("锁屏", "锁屏时钟、日期与上滑解锁");

    lv_obj_t * row = shelf_ui_box(g_settings.root, SHELF_MARGIN_X, 128, SHELF_CONTENT_W, 74);
    lv_obj_add_style(row, &g_shelf_styles.card_md, 0);
    lv_obj_add_style(row, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(row, lock_toggle_cb, LV_EVENT_SHORT_CLICKED, NULL);

    settings_make_cat_badge(row, 16, 19, "lock", SHELF_COL_CAT_SYSTEM_BG, SHELF_COL_CAT_SYSTEM_FG);
    lv_obj_t * t = shelf_ui_label(row, "熄屏时自动锁定", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(t, 64, 14);
    g_lock_sub_lbl = shelf_ui_label(row, "", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(g_lock_sub_lbl, 64, 42);
    lv_obj_set_size(g_lock_sub_lbl, 294, 18);
    lv_label_set_long_mode(g_lock_sub_lbl, LV_LABEL_LONG_DOT);

    shelf_ui_switch_create(&g_lock_switch, row, SHELF_CONTENT_W - 56 - 12, 13,
                           shelf_lockscreen_enabled_get(), SHELF_COL_PRIMARY, lock_toggle_cb, NULL);

    shelf_ui_button(g_settings.root, SHELF_MARGIN_X, 218, SHELF_CONTENT_W, 54,
                    SHELF_BTN_FILLED, "lock", "立即锁屏", lock_now_cb, NULL);

    lv_obj_t * info = shelf_ui_card_group(g_settings.root, 290, 234);
    lv_obj_t * it = shelf_ui_label(info, "锁屏说明", SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(it, 20, 18);

    lv_obj_t * body = shelf_ui_label(info,
        "· 电源键短按锁定并熄屏；点亮后向上滑动解锁。\n"
        "· 锁屏界面实时展示时间、日期、电量与正在播放曲目。\n"
        "· 锁屏状态下仍可直接通过物理音量键与播放键控音。\n"
        "· 长按电源键约 2 秒可直接关机。\n"
        "· 设置自动保存于存储卡 lockscreen.cfg。",
        SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_set_style_text_line_space(body, 9, 0);
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
    lv_obj_set_pos(body, 20, 48);
    lv_obj_set_size(body, SHELF_CONTENT_W - 40, 174);

    lock_refresh_ui(false);
}

/* =================================================== Display Subpage */

static const int g_bright_presets[4] = {25, 50, 75, 100};
static const int g_auto_off_presets[5] = {30, 60, 120, 300, 0};
static const int g_idle_shut_presets[4] = {15, 30, 60, 0};

static void display_update_bright_ui(int pct)
{
    if (g_bright_value) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d%%", pct);
        lv_label_set_text(g_bright_value, buf);
    }
    for (int i = 0; i < 4; i++) {
        shelf_ui_chip_set_selected(g_bright_chips[i], pct == g_bright_presets[i]);
    }
}

static void display_bright_slider_cb(lv_event_t * e)
{
    (void) e;
    if (!g_bright_slider) return;
    int pct = (int) lv_slider_get_value(g_bright_slider);
    shelf_power_brightness_set(pct);
    display_update_bright_ui(pct);
}

static void display_bright_chip_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int pct = (int) (intptr_t) lv_event_get_user_data(e);
    shelf_power_brightness_set(pct);
    if (g_bright_slider) lv_slider_set_value(g_bright_slider, pct, LV_ANIM_OFF);
    display_update_bright_ui(pct);
}

static void display_auto_off_chip_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int sec = (int) (intptr_t) lv_event_get_user_data(e);
    shelf_power_auto_screen_off_set(sec);
    for (int i = 0; i < 5; i++) {
        shelf_ui_chip_set_selected(g_auto_off_chips[i], g_auto_off_presets[i] == sec);
    }
}

static void display_idle_shut_chip_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int min = (int) (intptr_t) lv_event_get_user_data(e);
    shelf_power_idle_shutdown_set(min);
    for (int i = 0; i < 4; i++) {
        shelf_ui_chip_set_selected(g_idle_shut_chips[i], g_idle_shut_presets[i] == min);
    }
}

static void display_screen_off_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_svc_screen_off();
}

static void display_goto_theme_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    g_settings.back_page = PAGE_DISPLAY;
    settings_request_page(PAGE_THEME, +1);
}

static void display_goto_lock_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    g_settings.back_page = PAGE_DISPLAY;
    settings_request_page(PAGE_LOCK, +1);
}

void settings_build_display_page(void)
{
    settings_build_header("显示", "屏幕背光亮度、主题外观与电源策略");

    lv_obj_t * sc = settings_build_scroll();

    int pct = shelf_power_brightness_get();
    if (pct < 5) pct = 5;
    if (pct > 100) pct = 100;

    /* Brightness Card */
    lv_obj_t * bcard = shelf_ui_card_group(sc, 6, 190);
    settings_make_cat_badge(bcard, 16, 16, "brightness_6",
                            SHELF_COL_CAT_SYSTEM_BG, SHELF_COL_CAT_SYSTEM_FG);

    lv_obj_t * bl = shelf_ui_label(bcard, "屏幕亮度", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(bl, 64, 14);
    lv_obj_t * bs = shelf_ui_label(bcard, "调节屏幕背光亮度",
                                   SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(bs, 64, 38);

    char btxt[16];
    snprintf(btxt, sizeof(btxt), "%d%%", pct);
    g_bright_value = shelf_ui_label(bcard, btxt, SHELF_FONT_BODY_LG, SHELF_COL_PRIMARY);
    lv_obj_set_pos(g_bright_value, 356, 22);
    lv_obj_set_width(g_bright_value, 66);
    lv_obj_set_style_text_align(g_bright_value, LV_TEXT_ALIGN_RIGHT, 0);

    g_bright_slider = shelf_ui_slider(bcard, 18, 72, SHELF_CONTENT_W - 36, 36,
                                      SHELF_SLIDER_PRECISION, 5, 100, pct,
                                      SHELF_COL_PRIMARY, display_bright_slider_cb, NULL);

    static const char * const preset_lbls[4] = {"25%", "50%", "75%", "100%"};
    for (int i = 0; i < 4; i++) {
        g_bright_chips[i] = shelf_ui_chip(bcard, 18 + i * 103, 126, 95, 44,
                                          preset_lbls[i], pct == g_bright_presets[i],
                                          display_bright_chip_cb,
                                          (void *) (intptr_t) g_bright_presets[i]);
    }

    /* Auto Screen-Off Card */
    int auto_off = shelf_power_auto_screen_off_get();
    lv_obj_t * acard = shelf_ui_card_group(sc, 210, 124);
    lv_obj_t * al = shelf_ui_label(acard, "自动熄屏", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(al, 18, 14);
    lv_obj_t * as = shelf_ui_label(acard, "无操作后自动关闭屏幕背光",
                                   SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(as, 18, 40);

    static const char * const auto_off_lbls[5] = {"30秒", "1分", "2分", "5分", "永不"};
    for (int i = 0; i < 5; i++) {
        g_auto_off_chips[i] = shelf_ui_chip(acard, 14 + i * 83, 66, 79, 44,
                                            auto_off_lbls[i], auto_off == g_auto_off_presets[i],
                                            display_auto_off_chip_cb,
                                            (void *) (intptr_t) g_auto_off_presets[i]);
    }

    /* Idle Auto-Shutdown Card */
    int idle_shut = shelf_power_idle_shutdown_get();
    lv_obj_t * icard = shelf_ui_card_group(sc, 348, 124);
    lv_obj_t * il = shelf_ui_label(icard, "闲置自动关机", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(il, 18, 14);
    lv_obj_t * is = shelf_ui_label(icard, "熄屏且未播放、未充电时自动关机省电",
                                   SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(is, 18, 40);

    static const char * const idle_shut_lbls[4] = {"15分", "30分", "60分", "关闭"};
    for (int i = 0; i < 4; i++) {
        g_idle_shut_chips[i] = shelf_ui_chip(icard, 18 + i * 103, 66, 95, 44,
                                             idle_shut_lbls[i], idle_shut == g_idle_shut_presets[i],
                                             display_idle_shut_chip_cb,
                                             (void *) (intptr_t) g_idle_shut_presets[i]);
    }

    /* Appearance & Screen Behavior Card */
    char theme_sub[64];
    snprintf(theme_sub, sizeof(theme_sub), "%s · %s",
             shelf_theme_preset_title(shelf_theme_preset_get()),
             shelf_theme_accent_title(shelf_theme_accent_get()));

    lv_obj_t * scard = shelf_ui_card_group(sc, 486, 204);
    shelf_ui_list_row(scard, 0, 68, false, "palette",
                      SHELF_COL_PRIMARY_CONTAINER, SHELF_COL_PRIMARY,
                      "主题与配色", theme_sub,
                      NULL, true, display_goto_theme_cb, NULL);

    shelf_ui_list_row(scard, 68, 68, false, "power_settings_new",
                      SHELF_COL_CAT_SYSTEM_BG, SHELF_COL_CAT_SYSTEM_FG,
                      "立即熄屏", "关闭背光以节省电量，按电源键唤醒",
                      NULL, true, display_screen_off_cb, NULL);

    shelf_ui_list_row(scard, 136, 68, true, "lock",
                      SHELF_COL_CAT_SYSTEM_BG, SHELF_COL_CAT_SYSTEM_FG,
                      "锁屏与息屏行为", shelf_lockscreen_enabled_get() ? "熄屏时自动锁定" : "仅熄屏不锁定",
                      NULL, true, display_goto_lock_cb, NULL);

    shelf_ui_box(sc, 0, 702, 1, 24);
}

/* =================================================== About Device Subpage */

static void read_mem_summary(char * buf, size_t len)
{
#ifdef HOST_PREVIEW
    snprintf(buf, len, "64 MB RAM（预览环境）");
#else
    FILE * f = fopen("/proc/meminfo", "r");
    if (!f) {
        snprintf(buf, len, "64 MB RAM");
        return;
    }
    unsigned long total_kb = 0, avail_kb = 0, free_kb = 0;
    char line[128];
    while (fgets(line, sizeof(line), f)) {
        if (sscanf(line, "MemTotal: %lu kB", &total_kb) == 1) continue;
        if (sscanf(line, "MemAvailable: %lu kB", &avail_kb) == 1) continue;
        if (sscanf(line, "MemFree: %lu kB", &free_kb) == 1) continue;
    }
    fclose(f);
    if (total_kb > 0) {
        unsigned long av = avail_kb > 0 ? avail_kb : free_kb;
        snprintf(buf, len, "%.1f / %.0f MB 可用",
                 (double) av / 1024.0, (double) total_kb / 1024.0);
    } else {
        snprintf(buf, len, "64 MB RAM");
    }
#endif
}

static void read_storage_summary(char * buf, size_t len)
{
#ifdef HOST_PREVIEW
    snprintf(buf, len, "存储卡就绪（预览环境）");
#else
    struct statvfs st;
    if (statvfs(shelf_root(), &st) == 0 && st.f_blocks > 0) {
        double total_gb = (double) st.f_blocks * (double) st.f_frsize / (1024.0 * 1024.0 * 1024.0);
        double avail_gb = (double) st.f_bavail * (double) st.f_frsize / (1024.0 * 1024.0 * 1024.0);
        if (total_gb >= 1.0)
            snprintf(buf, len, "可用 %.1f / %.1f GB", avail_gb, total_gb);
        else
            snprintf(buf, len, "可用 %.0f / %.0f MB", avail_gb * 1024.0, total_gb * 1024.0);
    } else {
        snprintf(buf, len, "存储卡就绪");
    }
#endif
}

static void about_tech_toggle_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    g_about_tech_open = !g_about_tech_open;
    if (g_about_tech_body) {
        if (g_about_tech_open) lv_obj_remove_flag(g_about_tech_body, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_about_tech_body, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_about_tech_card) {
        lv_obj_set_height(g_about_tech_card, g_about_tech_open ? (58 + 4 * 50) : 58);
    }
    if (g_about_tech_state_lbl) {
        lv_label_set_text(g_about_tech_state_lbl, g_about_tech_open ? "收起" : "展开");
    }
}

void settings_build_about_page(void)
{
    settings_build_header("关于本机", "设备与系统信息");

    lv_obj_t * sc = settings_build_scroll();

    /* Consumer Brand Hero Card */
    lv_obj_t * hero = shelf_ui_card_group(sc, 6, 122);
    lv_obj_t * logo = shelf_ui_box(hero, 20, 25, 72, 72);
    lv_obj_set_style_bg_color(logo, lv_color_hex(SHELF_COL_PRIMARY), 0);
    lv_obj_set_style_bg_opa(logo, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(logo, 18, 0);
    lv_obj_clear_flag(logo, LV_OBJ_FLAG_CLICKABLE);
    shelf_ui_icon(logo, "headphones", 18, 18, 36, SHELF_COL_ON_PRIMARY);

    lv_obj_t * name = shelf_ui_label(hero, "HiBy R1 · Shelf OS", SHELF_FONT_TITLE_MD,
                                     SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(name, 110, 24);
    lv_obj_set_width(name, 314);
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);

    lv_obj_t * sub = shelf_ui_label(hero, "便携无损音乐播放器系统",
                                    SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_set_pos(sub, 110, 56);

    lv_obj_t * ver = shelf_ui_badge(hero, "v3.0",
                                    SHELF_COL_PRIMARY_CONTAINER, SHELF_COL_ON_PRIMARY_CONTAINER);
    lv_obj_set_pos(ver, 110, 82);

    char mem_str[48];
    read_mem_summary(mem_str, sizeof(mem_str));

    char storage_str[48];
    read_storage_summary(storage_str, sizeof(storage_str));

    char bat_str[40];
    shelf_battery_state_t bst;
    memset(&bst, 0, sizeof(bst));
    shelf_battery_poll(&bst, NULL);
    if (bst.present && bst.percent >= 0) {
        snprintf(bat_str, sizeof(bat_str), "%d%%%s", bst.percent,
                 bst.charging ? " · 充电中" : "");
    } else {
        snprintf(bat_str, sizeof(bat_str), "已连接电源");
    }

    const struct { const char * k; const char * v; } specs[] = {
        {"设备型号", "HiBy R1"},
        {"系统版本", "Shelf OS v3.0"},
        {"存储空间", storage_str},
        {"运行内存", mem_str},
        {"电池状态", bat_str},
    };
    const int n = (int) (sizeof(specs) / sizeof(specs[0]));
    const int row_h = 56;
    lv_obj_t * card = shelf_ui_card_group(sc, 144, n * row_h);

    for (int i = 0; i < n; i++) {
        lv_obj_t * row = shelf_ui_box(card, 0, i * row_h, SHELF_CONTENT_W, row_h);
        lv_obj_t * kl = shelf_ui_label(row, specs[i].k, SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_VARIANT);
        lv_obj_set_pos(kl, 20, (row_h - 18) / 2);

        lv_obj_t * vl = shelf_ui_label(row, specs[i].v, SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
        lv_obj_set_pos(vl, 140, (row_h - 18) / 2);
        lv_obj_set_width(vl, SHELF_CONTENT_W - 160);
        lv_obj_set_style_text_align(vl, LV_TEXT_ALIGN_RIGHT, 0);
        lv_label_set_long_mode(vl, LV_LABEL_LONG_DOT);

        if (i < n - 1) shelf_ui_divider(row, 20, row_h - 1, SHELF_CONTENT_W - 40, false);
    }

    /* Collapsible "技术详情" Card (collapsed by default) */
    g_about_tech_open = false;
    int tech_y = 144 + n * row_h + 16;
    g_about_tech_card = shelf_ui_card_group(sc, tech_y, 58);

    lv_obj_t * hdr = shelf_ui_box(g_about_tech_card, 0, 0, SHELF_CONTENT_W, 58);
    lv_obj_add_flag(hdr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(hdr, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(hdr, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_event_cb(hdr, about_tech_toggle_cb, LV_EVENT_SHORT_CLICKED, NULL);

    lv_obj_t * th = shelf_ui_label(hdr, "技术详情", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(th, 20, (58 - 22) / 2);

    g_about_tech_state_lbl = shelf_ui_label(hdr, "展开", SHELF_FONT_BODY,
                                            SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(g_about_tech_state_lbl, SHELF_CONTENT_W - 86, (58 - 18) / 2);
    lv_obj_set_width(g_about_tech_state_lbl, 66);
    lv_obj_set_style_text_align(g_about_tech_state_lbl, LV_TEXT_ALIGN_RIGHT, 0);

    static const struct { const char * k; const char * v; } tech_specs[] = {
        {"硬件平台", "HiBy R1 · MIPS32r2"},
        {"显示面板", "480 × 800 · RGB565"},
        {"图形框架", "LVGL 9.5 · Software"},
        {"音频管线", "shelf-audiod · 10-Band DSP"},
    };
    const int tn = (int) (sizeof(tech_specs) / sizeof(tech_specs[0]));
    g_about_tech_body = shelf_ui_box(g_about_tech_card, 0, 58, SHELF_CONTENT_W, tn * 50);
    lv_obj_add_flag(g_about_tech_body, LV_OBJ_FLAG_HIDDEN);

    for (int i = 0; i < tn; i++) {
        shelf_ui_divider(g_about_tech_body, 20, i * 50, SHELF_CONTENT_W - 40, false);
        lv_obj_t * tr = shelf_ui_box(g_about_tech_body, 0, i * 50, SHELF_CONTENT_W, 50);
        lv_obj_t * kl = shelf_ui_label(tr, tech_specs[i].k, SHELF_FONT_CAPTION,
                                       SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(kl, 20, (50 - 15) / 2);

        lv_obj_t * vl = shelf_ui_label(tr, tech_specs[i].v, SHELF_FONT_CAPTION,
                                       SHELF_COL_ON_SURFACE_VARIANT);
        lv_obj_set_pos(vl, 130, (50 - 15) / 2);
        lv_obj_set_width(vl, SHELF_CONTENT_W - 150);
        lv_obj_set_style_text_align(vl, LV_TEXT_ALIGN_RIGHT, 0);
        lv_label_set_long_mode(vl, LV_LABEL_LONG_DOT);
    }

    shelf_ui_box(sc, 0, tech_y + 276, 1, 24);
}
