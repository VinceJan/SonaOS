#include "shelf_ui_kit.h"
#include "shelf_eq_ui.h"
#include "shelf_audioc.h"
#include "shelf_eq.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define EQ_BANDS SHELF_EQ_BANDS

static shelf_eq_config_t g_cfg;
static shelf_switch_t g_eq_switch;
static lv_obj_t * g_toggle_sub;
static lv_obj_t * g_preset_label;
static lv_obj_t * g_preset_sheet;
static lv_obj_t * g_sliders[EQ_BANDS];
static lv_obj_t * g_value_pills[EQ_BANDS];
static lv_obj_t * g_value_labels[EQ_BANDS];
static lv_obj_t * g_freq_labels[EQ_BANDS];
static lv_obj_t * g_active_col_hl;
static int g_active_band = -1;
static shelf_drag_bubble_t g_drag_bubble;
static bool g_syncing;
static const int g_arrow_prev = -1;
static const int g_arrow_next = 1;

static const char * short_frequency(int hz)
{
    switch (hz) {
    case 31:    return "31";
    case 62:    return "62";
    case 125:   return "125";
    case 250:   return "250";
    case 500:   return "500";
    case 1000:  return "1k";
    case 2000:  return "2k";
    case 4000:  return "4k";
    case 8000:  return "8k";
    case 16000: return "16k";
    default:    return "";
    }
}

static void update_value_label(int band)
{
    if (band < 0 || band >= EQ_BANDS || !g_value_labels[band]) return;
    int db = g_cfg.gain_db[band];
    char text[16];
    if (db > 0) snprintf(text, sizeof(text), "+%d", db);
    else snprintf(text, sizeof(text), "%d", db);
    lv_label_set_text(g_value_labels[band], text);

    bool lit = g_cfg.enabled && db != 0;
    uint32_t col = lit ? SHELF_COL_PRIMARY :
                   (db != 0 ? SHELF_COL_ON_SURFACE_VARIANT : SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_style_text_color(g_value_labels[band], lv_color_hex(col), 0);
    if (g_value_pills[band]) {
        lv_obj_set_style_bg_color(g_value_pills[band],
                                  lv_color_hex(lit ? SHELF_COL_PRIMARY_CONTAINER
                                                   : SHELF_COL_SURFACE_LOW), 0);
    }
}

static void update_preset_label(void)
{
    if (g_preset_label) {
        lv_label_set_text(g_preset_label, shelf_eq_preset_name(g_cfg.preset));
    }
}

static void update_toggle_ui(bool animate)
{
    shelf_ui_switch_set(&g_eq_switch, g_cfg.enabled, animate);
    if (g_toggle_sub) {
        lv_label_set_text(g_toggle_sub,
                          g_cfg.enabled ? "图形均衡 · 已启用" : "当前直通 · 未启用");
        lv_obj_set_style_text_color(g_toggle_sub,
                                    lv_color_hex(g_cfg.enabled ? SHELF_COL_PRIMARY
                                                               : SHELF_COL_ON_SURFACE_MUTED), 0);
    }
    uint32_t accent = g_cfg.enabled ? SHELF_COL_PRIMARY : SHELF_COL_OUTLINE;
    for (int i = 0; i < EQ_BANDS; i++) {
        if (g_sliders[i]) {
            lv_obj_set_style_bg_color(g_sliders[i], lv_color_hex(accent), LV_PART_INDICATOR);
            lv_obj_set_style_bg_color(g_sliders[i], lv_color_hex(accent), LV_PART_KNOB);
            lv_obj_set_style_border_color(g_sliders[i], lv_color_hex(SHELF_COL_SURFACE_CARD),
                                          LV_PART_KNOB);
        }
        update_value_label(i);
    }
}

static void eq_clear_active_band(bool animate_hide)
{
    if (g_active_band >= 0 && g_active_band < EQ_BANDS && g_freq_labels[g_active_band]) {
        lv_obj_set_style_text_color(g_freq_labels[g_active_band],
                                    lv_color_hex(SHELF_COL_ON_SURFACE_VARIANT), 0);
    }
    g_active_band = -1;
    if (g_active_col_hl && lv_obj_is_valid(g_active_col_hl)) {
        lv_obj_add_flag(g_active_col_hl, LV_OBJ_FLAG_HIDDEN);
    }
    shelf_ui_drag_bubble_hide(&g_drag_bubble, animate_hide);
}

static void eq_show_band_loupe(int band)
{
    if (band < 0 || band >= EQ_BANDS || !g_sliders[band]) return;
    if (g_active_band != band) {
        if (g_active_band >= 0 && g_active_band < EQ_BANDS && g_freq_labels[g_active_band]) {
            lv_obj_set_style_text_color(g_freq_labels[g_active_band],
                                        lv_color_hex(SHELF_COL_ON_SURFACE_VARIANT), 0);
        }
        g_active_band = band;
        if (g_freq_labels[band]) {
            lv_obj_set_style_text_color(g_freq_labels[band],
                                        lv_color_hex(SHELF_COL_PRIMARY), 0);
        }
    }
    if (g_active_col_hl && lv_obj_is_valid(g_active_col_hl)) {
        lv_obj_set_pos(g_active_col_hl, 30 + band * 40, 6);
        lv_obj_remove_flag(g_active_col_hl, LV_OBJ_FLAG_HIDDEN);
    }

    int db = (int) lv_slider_get_value(g_sliders[band]);
    char val_txt[20];
    if (db > 0) snprintf(val_txt, sizeof(val_txt), "+%d dB", db);
    else snprintf(val_txt, sizeof(val_txt), "%d dB", db);

    const char * freq = short_frequency(shelf_eq_frequency_hz(band));
    uint32_t bg = (db == 0) ? SHELF_COL_INK_PILL : SHELF_COL_PRIMARY;
    shelf_ui_drag_bubble_show_for_obj(&g_drag_bubble, g_sliders[band], val_txt, freq, bg);
}

static void apply_config_to_widgets(bool animate)
{
    g_syncing = true;
    for (int i = 0; i < EQ_BANDS; i++) {
        if (g_sliders[i]) {
            if (animate) {
                shelf_anim_slider_to(g_sliders[i], g_cfg.gain_db[i], 200, SHELF_CURVE_EASE_OUT);
            } else {
                shelf_anim_cancel(g_sliders[i]);
                lv_slider_set_value(g_sliders[i], g_cfg.gain_db[i], LV_ANIM_OFF);
            }
        }
        update_value_label(i);
    }
    g_syncing = false;
    update_preset_label();
    update_toggle_ui(animate);
}

static void toggle_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    g_cfg.enabled = !g_cfg.enabled;
    if (g_cfg.enabled) {
        g_cfg.tone_mode = SHELF_TONE_GRAPHIC;
        shelf_audioc_command("tone mode graphic");
        shelf_audioc_command("eq on");
    } else {
        shelf_audioc_command("eq off");
    }
    update_toggle_ui(true);
}

static void preset_sheet_close(void)
{
    if (g_preset_sheet) {
        lv_obj_delete(g_preset_sheet);
        g_preset_sheet = NULL;
    }
}

static void preset_sheet_close_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    preset_sheet_close();
}

static void preset_pick_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= shelf_eq_preset_count()) return;
    shelf_eq_set_preset(&g_cfg, idx);
    shelf_audioc_command("eq preset %d", idx);
    apply_config_to_widgets(true);
    preset_sheet_close();
}

static void preset_sheet_open_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    preset_sheet_close();

    int count = shelf_eq_preset_count();
    const int row_h = 52;
    int sheet_h = 96 + count * row_h + 16;
    if (sheet_h > SHELF_H - 64) sheet_h = SHELF_H - 64;

    lv_obj_t * card = NULL;
    g_preset_sheet = shelf_ui_bottom_sheet(lv_layer_top(), sheet_h, false,
                                           "音效预设", "点选立即应用全局十段均衡",
                                           preset_sheet_close_cb, &card);
    if (!card) return;

    lv_obj_t * list_card = shelf_ui_card_create(card, SHELF_MARGIN_X, 92,
                                                SHELF_CONTENT_W, count * row_h);
    for (int i = 0; i < count; i++) {
        bool sel = (g_cfg.preset == i);
        lv_obj_t * row = shelf_ui_box(list_card, 0, i * row_h, SHELF_CONTENT_W, row_h);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_GESTURE_BUBBLE);
        if (sel) {
            lv_obj_set_style_bg_color(row, lv_color_hex(SHELF_COL_ROW_SEL_WARM), 0);
            lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        }
        lv_obj_add_style(row, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        lv_obj_add_event_cb(row, preset_pick_cb, LV_EVENT_SHORT_CLICKED,
                            (void *) (intptr_t) i);

        lv_obj_t * name = shelf_ui_label(row, shelf_eq_preset_name(i), SHELF_FONT_BODY_LG,
                                         sel ? SHELF_COL_PRIMARY : SHELF_COL_ON_SURFACE);
        lv_obj_set_pos(name, 20, (row_h - 22) / 2);

        if (sel) {
            shelf_ui_icon(row, "check_circle_fill", SHELF_CONTENT_W - 40, (row_h - 22) / 2,
                          22, SHELF_COL_PRIMARY);
        }
        if (i < count - 1) {
            shelf_ui_divider(row, 20, row_h - 1, SHELF_CONTENT_W - 40, false);
        }
    }
}

static void preset_arrow_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    const int * dir = (const int *) lv_event_get_user_data(e);
    if (!dir) return;
    int count = shelf_eq_preset_count();
    int next;
    if (g_cfg.preset < 0) next = *dir > 0 ? 0 : count - 1;
    else next = (g_cfg.preset + *dir + count) % count;
    shelf_eq_set_preset(&g_cfg, next);
    shelf_audioc_command("eq preset %d", next);
    apply_config_to_widgets(true);
}

static void band_reset_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int band = (int) (intptr_t) lv_event_get_user_data(e);
    if (band < 0 || band >= EQ_BANDS || !g_sliders[band]) return;
    if (g_cfg.gain_db[band] == 0) return;
    g_cfg.gain_db[band] = 0;
    g_cfg.preset = -1;
    g_syncing = true;
    shelf_anim_slider_to(g_sliders[band], 0, 200, SHELF_CURVE_EASE_OUT);
    g_syncing = false;
    update_value_label(band);
    update_preset_label();
    shelf_audioc_command("eq band %d 0", band);
}

static void band_touch_cb(lv_event_t * e)
{
    int band = (int) (intptr_t) lv_event_get_user_data(e);
    if (band < 0 || band >= EQ_BANDS || !g_sliders[band]) return;
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) {
        if (code == LV_EVENT_PRESSED) shelf_anim_cancel(g_sliders[band]);
        eq_show_band_loupe(band);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        eq_clear_active_band(true);
    }
}

static void band_cb(lv_event_t * e)
{
    if (g_syncing) return;
    int band = (int) (intptr_t) lv_event_get_user_data(e);
    if (band < 0 || band >= EQ_BANDS || !g_sliders[band]) return;
    int raw = (int) lv_slider_get_value(g_sliders[band]);
    int value = (int) shelf_ui_slider_snap_zero(raw, 1);
    if (value != raw) {
        g_syncing = true;
        lv_slider_set_value(g_sliders[band], value, LV_ANIM_OFF);
        g_syncing = false;
    }
    g_cfg.gain_db[band] = value;
    g_cfg.preset = -1;
    if (!g_cfg.enabled) {
        g_cfg.enabled = true;
        g_cfg.tone_mode = SHELF_TONE_GRAPHIC;
        shelf_audioc_command("tone mode graphic");
        shelf_audioc_command("eq on");
        update_toggle_ui(true);
    } else {
        update_value_label(band);
    }
    update_preset_label();
    eq_show_band_loupe(band);
    shelf_audioc_command("eq band %d %d", band, value);
}

static void reset_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    bool enabled = g_cfg.enabled;
    shelf_eq_defaults(&g_cfg);
    g_cfg.enabled = enabled;
    shelf_audioc_command("eq reset");
    apply_config_to_widgets(true);
}

static void build_console_card(lv_obj_t * parent)
{
    /* Braun/Neve precision 10-band studio mixing console card */
    lv_obj_t * card = shelf_ui_card_create(parent, SHELF_MARGIN_X, 266, SHELF_CONTENT_W, 398);

    /* Single shared active band column highlight behind sliders */
    g_active_col_hl = shelf_ui_box(card, 30, 6, 40, 368);
    lv_obj_set_style_bg_color(g_active_col_hl, lv_color_hex(SHELF_COL_PRIMARY_CONTAINER), 0);
    lv_obj_set_style_bg_opa(g_active_col_hl, 150, 0);
    lv_obj_set_style_radius(g_active_col_hl, 12, 0);
    lv_obj_clear_flag(g_active_col_hl, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(g_active_col_hl, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_background(g_active_col_hl);

    const int slider_y = 44;
    const int slider_h = 294;
    const int zero_y   = slider_y + slider_h / 2; /* 191 */
    const int q_hi_y   = slider_y + slider_h / 4; /* 117 */
    const int q_lo_y   = slider_y + (slider_h * 3) / 4; /* 264 */
    const int bot_y    = slider_y + slider_h;     /* 338 */

    /* Horizontal reference hairlines behind all 10 faders */
    const int line_x = 30;
    const int line_w = 398;

    lv_obj_t * hl_top = shelf_ui_divider(card, line_x, slider_y, line_w, false);
    lv_obj_set_style_bg_opa(hl_top, 140, 0);

    lv_obj_t * hl_hi = shelf_ui_divider(card, line_x, q_hi_y, line_w, false);
    lv_obj_set_style_bg_opa(hl_hi, 90, 0);

    /* Crisp 1px 0 dB center unity hairline */
    lv_obj_t * hl_zero = shelf_ui_box(card, line_x, zero_y, line_w, 1);
    lv_obj_set_style_bg_color(hl_zero, lv_color_hex(SHELF_COL_OUTLINE), 0);
    lv_obj_set_style_bg_opa(hl_zero, LV_OPA_COVER, 0);
    lv_obj_clear_flag(hl_zero, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t * hl_lo = shelf_ui_divider(card, line_x, q_lo_y, line_w, false);
    lv_obj_set_style_bg_opa(hl_lo, 90, 0);

    lv_obj_t * hl_bot = shelf_ui_divider(card, line_x, bot_y, line_w, false);
    lv_obj_set_style_bg_opa(hl_bot, 140, 0);

    /* Left-edge dB scale ticks (+12 / 0 / -12 / Hz) */
    lv_obj_t * t_pos = shelf_ui_label(card, "+12", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(t_pos, 2, slider_y - 7);
    lv_obj_set_width(t_pos, 24);
    lv_obj_set_style_text_align(t_pos, LV_TEXT_ALIGN_RIGHT, 0);

    lv_obj_t * t_zero = shelf_ui_label(card, "0", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_set_pos(t_zero, 2, zero_y - 7);
    lv_obj_set_width(t_zero, 24);
    lv_obj_set_style_text_align(t_zero, LV_TEXT_ALIGN_RIGHT, 0);

    lv_obj_t * t_neg = shelf_ui_label(card, "-12", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(t_neg, 2, bot_y - 7);
    lv_obj_set_width(t_neg, 24);
    lv_obj_set_style_text_align(t_neg, LV_TEXT_ALIGN_RIGHT, 0);

    lv_obj_t * t_hz = shelf_ui_label(card, "Hz", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(t_hz, 2, 356);
    lv_obj_set_width(t_hz, 24);
    lv_obj_set_style_text_align(t_hz, LV_TEXT_ALIGN_RIGHT, 0);

    /* 10 studio vertical faders (col_w=40, x=30..430) */
    for (int i = 0; i < EQ_BANDS; i++) {
        int cx = 30 + i * 40;

        /* Tappable dB readout pill above each fader (tap resets band to 0 dB) */
        lv_obj_t * pill = shelf_ui_box(card, cx + 2, 10, 36, 24);
        lv_obj_set_style_bg_color(pill, lv_color_hex(SHELF_COL_SURFACE_LOW), 0);
        lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(pill, 12, 0);
        lv_obj_add_style(pill, &g_shelf_styles.pressed_tonal, LV_STATE_PRESSED);
        lv_obj_add_flag(pill, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(pill, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_set_ext_click_area(pill, 4);
        lv_obj_add_event_cb(pill, band_reset_cb, LV_EVENT_SHORT_CLICKED,
                            (void *) (intptr_t) i);
        g_value_pills[i] = pill;

        lv_obj_t * val = shelf_ui_label(pill, "0", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_center(val);
        g_value_labels[i] = val;

        /* Studio bipolar vertical fader */
        lv_obj_t * s = shelf_ui_slider(card, cx, slider_y, 40, slider_h,
                                       SHELF_SLIDER_VERTICAL_EQ,
                                       SHELF_EQ_BAND_MIN_DB, SHELF_EQ_BAND_MAX_DB,
                                       g_cfg.gain_db[i], SHELF_COL_PRIMARY,
                                       band_cb, (void *) (intptr_t) i);
        lv_slider_set_orientation(s, LV_SLIDER_ORIENTATION_VERTICAL);
        lv_obj_add_event_cb(s, band_touch_cb, LV_EVENT_PRESSED, (void *) (intptr_t) i);
        lv_obj_add_event_cb(s, band_touch_cb, LV_EVENT_PRESSING, (void *) (intptr_t) i);
        lv_obj_add_event_cb(s, band_touch_cb, LV_EVENT_RELEASED, (void *) (intptr_t) i);
        lv_obj_add_event_cb(s, band_touch_cb, LV_EVENT_PRESS_LOST, (void *) (intptr_t) i);
        g_sliders[i] = s;

        /* Frequency label below each fader */
        lv_obj_t * freq = shelf_ui_label(card, short_frequency(shelf_eq_frequency_hz(i)),
                                         SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_VARIANT);
        lv_obj_set_pos(freq, cx, 356);
        lv_obj_set_width(freq, 40);
        lv_obj_set_style_text_align(freq, LV_TEXT_ALIGN_CENTER, 0);
        g_freq_labels[i] = freq;
    }
}

static void build_panel(lv_obj_t * parent)
{
    if (!g_shelf_styles.initialized) shelf_theme_init();

    /* 1. Master Enable Card with tactile M3 switch */
    lv_obj_t * toggle = shelf_ui_box(parent, SHELF_MARGIN_X, 124, SHELF_CONTENT_W, 64);
    lv_obj_add_style(toggle, &g_shelf_styles.card_md, 0);
    lv_obj_add_style(toggle, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_flag(toggle, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(toggle, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(toggle, toggle_cb, LV_EVENT_SHORT_CLICKED, NULL);

    lv_obj_t * badge = shelf_ui_box(toggle, 14, 14, 36, 36);
    lv_obj_set_style_bg_color(badge, lv_color_hex(SHELF_COL_CAT_AUDIO_BG), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(badge, 10, 0);
    lv_obj_clear_flag(badge, LV_OBJ_FLAG_CLICKABLE);
    shelf_ui_icon(badge, "graphic_eq", 7, 7, 22, SHELF_COL_CAT_AUDIO_FG);

    lv_obj_t * tlabel = shelf_ui_label(toggle, "均衡器", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(tlabel, 62, 11);

    g_toggle_sub = shelf_ui_label(toggle, "当前直通 · 未启用", SHELF_FONT_CAPTION,
                                  SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(g_toggle_sub, 62, 37);

    shelf_ui_switch_create(&g_eq_switch, toggle, SHELF_CONTENT_W - 56 - 12, 8,
                           g_cfg.enabled, SHELF_COL_PRIMARY, toggle_cb, NULL);

    /* 2. Symmetric Preset Selector Bar (48x48 arrows at x=7 and x=385) */
    lv_obj_t * preset = shelf_ui_box(parent, SHELF_MARGIN_X, 198, SHELF_CONTENT_W, 58);
    lv_obj_add_style(preset, &g_shelf_styles.card_md, 0);

    shelf_ui_button(preset, 7, 5, SHELF_TOUCH_MIN, SHELF_TOUCH_MIN,
                    SHELF_BTN_ICON_TONAL, "chevron_left", NULL,
                    preset_arrow_cb, (void *) &g_arrow_prev);

    shelf_ui_button(preset, SHELF_CONTENT_W - 7 - SHELF_TOUCH_MIN, 5,
                    SHELF_TOUCH_MIN, SHELF_TOUCH_MIN,
                    SHELF_BTN_ICON_TONAL, "chevron_right", NULL,
                    preset_arrow_cb, (void *) &g_arrow_next);

    /* Tappable center preset picker (opens Porcelain bottom sheet with all 8 presets) */
    lv_obj_t * pick = shelf_ui_box(preset, 62, 4, SHELF_CONTENT_W - 124, 50);
    lv_obj_set_style_radius(pick, 14, 0);
    lv_obj_add_style(pick, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_flag(pick, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(pick, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(pick, preset_sheet_open_cb, LV_EVENT_SHORT_CLICKED, NULL);

    lv_obj_t * plabel = shelf_ui_label(pick, "音效预设 · 点选列表", SHELF_FONT_CAPTION,
                                       SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(plabel, 0, 3);
    lv_obj_set_width(plabel, SHELF_CONTENT_W - 124);
    lv_obj_set_style_text_align(plabel, LV_TEXT_ALIGN_CENTER, 0);

    g_preset_label = shelf_ui_label(pick, shelf_eq_preset_name(g_cfg.preset),
                                    SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(g_preset_label, 0, 21);
    lv_obj_set_width(g_preset_label, SHELF_CONTENT_W - 124);
    lv_obj_set_style_text_align(g_preset_label, LV_TEXT_ALIGN_CENTER, 0);

    /* 3. 10-Band Vertical Studio Fader Console */
    build_console_card(parent);

    /* 4. Secondary Reset Pill (clears y=756 home strip) */
    shelf_ui_button(parent, 144, 680, 192, SHELF_TOUCH_MIN,
                    SHELF_BTN_SECONDARY, "refresh", "重置",
                    reset_cb, NULL);
}

void shelf_eq_ui_build_panel(lv_obj_t * parent)
{
    shelf_eq_ui_reset();
    shelf_eq_defaults(&g_cfg);
    shelf_eq_load(SHELF_AUDIOD_EQ, &g_cfg);
    if (g_cfg.tone_mode != SHELF_TONE_GRAPHIC) g_cfg.enabled = false;
    shelf_ui_drag_bubble_init(&g_drag_bubble, lv_layer_top(), SHELF_BUBBLE_VALUE, false);
    g_drag_bubble.y_offset = 64;
    build_panel(parent);
    apply_config_to_widgets(false);
}

#ifdef HOST_PREVIEW
void shelf_eq_ui_preview_drag_band(int band_idx)
{
    if (band_idx < 0) band_idx = 0;
    if (band_idx >= EQ_BANDS) band_idx = EQ_BANDS - 1;
    if (!g_sliders[band_idx] || !lv_obj_is_valid(g_sliders[band_idx])) return;
    lv_obj_t * p = lv_obj_get_parent(g_sliders[band_idx]);
    if (p) lv_obj_update_layout(p);
    lv_obj_update_layout(g_sliders[band_idx]);
    eq_show_band_loupe(band_idx);
}
#endif

void shelf_eq_ui_reset(void)
{
    preset_sheet_close();
    for (int i = 0; i < EQ_BANDS; i++) {
        if (g_sliders[i] && lv_obj_is_valid(g_sliders[i])) {
            shelf_anim_cancel(g_sliders[i]);
        }
    }
    if (g_drag_bubble.box && lv_obj_is_valid(g_drag_bubble.box)) {
        shelf_anim_cancel(g_drag_bubble.box);
        lv_obj_delete(g_drag_bubble.box);
    }
    memset(&g_drag_bubble, 0, sizeof(g_drag_bubble));
    memset(&g_eq_switch, 0, sizeof(g_eq_switch));
    g_toggle_sub = NULL;
    g_preset_label = NULL;
    g_active_col_hl = NULL;
    g_active_band = -1;
    g_syncing = false;
    memset(g_sliders, 0, sizeof(g_sliders));
    memset(g_value_pills, 0, sizeof(g_value_pills));
    memset(g_value_labels, 0, sizeof(g_value_labels));
    memset(g_freq_labels, 0, sizeof(g_freq_labels));
}
