#include "shelf_ui_kit.h"
#include "shelf_fx_ui.h"
#include "shelf_audioc.h"
#include "shelf_eq.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef SHELF_PI
#define SHELF_PI 3.14159265358979323846
#endif

static shelf_eq_config_t g_cfg;
static bool g_syncing;
static shelf_drag_bubble_t g_fx_bubble;

static void fx_bubble_init(void)
{
    shelf_ui_drag_bubble_init(&g_fx_bubble, lv_layer_top(), SHELF_BUBBLE_VALUE, false);
    g_fx_bubble.y_offset = 64;
}

/* =================================================== Audio FX (Master) */

enum {
    FX_CF = 0,
    FX_WIDTH,
    FX_FADE,
    FX_HAAS,
    FX_BASS,
    FX_ANTI,
    FX_COUNT,
};

static shelf_seg_tabs_t g_fx_tone_tabs;
static shelf_switch_t g_fx_switches[FX_COUNT];
static lv_obj_t * g_fx_slider[FX_COUNT];
static lv_obj_t * g_fx_val_pill[FX_COUNT];
static lv_obj_t * g_fx_value[FX_COUNT];
static lv_obj_t * g_fx_angle_chips[5];

static const char * const tone_mode_cmds[3] = {"graphic", "peq", "mseb"};
static const char * const tone_mode_names[3] = {"图形 EQ", "参数 PEQ", "MSEB"};
static const int cf_angles[5] = {0, 30, 45, 60, 90};

/* ========================================================= PEQ State */

#define PEQ_CURVE_SAMPLES 48
#define PEQ_PLOT_X        38
#define PEQ_PLOT_Y        14
#define PEQ_PLOT_W        386
#define PEQ_PLOT_H        74
#define PEQ_PLOT_ZERO_Y   (PEQ_PLOT_Y + PEQ_PLOT_H / 2) /* 51 */

static shelf_switch_t g_peq_switch;
static lv_obj_t * g_peq_toggle_sub;
static lv_obj_t * g_peq_curve_line;
static lv_obj_t * g_peq_sel_halo;
static lv_obj_t * g_peq_sel_dot;
static lv_point_precise_t g_peq_curve_pts[PEQ_CURVE_SAMPLES];

static lv_obj_t * g_peq_band_btns[SHELF_PEQ_BANDS];
static lv_obj_t * g_peq_band_lbls[SHELF_PEQ_BANDS];
static lv_obj_t * g_peq_band_dots[SHELF_PEQ_BANDS];
static lv_obj_t * g_peq_band_title;
static lv_obj_t * g_peq_type_chips[3];
static lv_obj_t * g_peq_freq_slider;
static lv_obj_t * g_peq_freq_pill;
static lv_obj_t * g_peq_freq_value;
static lv_obj_t * g_peq_gain_slider;
static lv_obj_t * g_peq_gain_pill;
static lv_obj_t * g_peq_gain_value;
static lv_obj_t * g_peq_q_slider;
static lv_obj_t * g_peq_q_pill;
static lv_obj_t * g_peq_q_value;
static lv_obj_t * g_peq_preamp_slider;
static lv_obj_t * g_peq_preamp_pill;
static lv_obj_t * g_peq_preamp_value;
static int g_peq_sel;

/* ======================================================== MSEB State */

static shelf_switch_t g_mseb_switch;
static lv_obj_t * g_mseb_toggle_sub;
static lv_obj_t * g_mseb_sliders[SHELF_MSEB_CONTROLS];
static lv_obj_t * g_mseb_val_pills[SHELF_MSEB_CONTROLS];
static lv_obj_t * g_mseb_values[SHELF_MSEB_CONTROLS];

static const char * const mseb_names[SHELF_MSEB_CONTROLS] = {
    "温度", "低音下潜", "低音质感", "厚度", "人声位置",
    "女声泛音", "低频齿音", "高频齿音", "瞬态冲击", "空气感",
};
static const char * const mseb_left_poles[SHELF_MSEB_CONTROLS] = {
    "冷", "浅", "轻", "清脆", "靠后",
    "收敛", "柔和", "顺滑", "舒缓", "克制",
};
static const char * const mseb_right_poles[SHELF_MSEB_CONTROLS] = {
    "暖", "深", "厚", "醇厚", "贴耳",
    "甜润", "清亮", "锐利", "凌厉", "通透",
};

static void load_cfg(void)
{
    shelf_eq_defaults(&g_cfg);
    shelf_eq_load(SHELF_AUDIOD_EQ, &g_cfg);
}

static lv_obj_t * make_value_pill(lv_obj_t * parent, int x, int y, int w, int h,
                                  const char * text, bool active, lv_obj_t ** out_lbl,
                                  lv_event_cb_t on_click, void * ud)
{
    lv_obj_t * pill = shelf_ui_box(parent, x, y, w, h);
    lv_obj_set_style_bg_color(pill, lv_color_hex(active ? SHELF_COL_PRIMARY_CONTAINER
                                                        : SHELF_COL_SURFACE_LOW), 0);
    lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(pill, SHELF_RAD_PILL, 0);
    if (on_click) {
        lv_obj_add_flag(pill, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(pill, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_set_ext_click_area(pill, 6);
        lv_obj_add_style(pill, &g_shelf_styles.pressed_tonal, LV_STATE_PRESSED);
        lv_obj_add_event_cb(pill, on_click, LV_EVENT_SHORT_CLICKED, ud);
    } else {
        lv_obj_clear_flag(pill, LV_OBJ_FLAG_CLICKABLE);
    }

    lv_obj_t * lbl = shelf_ui_label(pill, text, SHELF_FONT_CAPTION,
                                    active ? SHELF_COL_PRIMARY : SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_center(lbl);
    if (out_lbl) *out_lbl = lbl;
    return pill;
}

static void update_value_pill(lv_obj_t * pill, lv_obj_t * lbl, const char * text, bool active)
{
    if (pill) {
        lv_obj_set_style_bg_color(pill, lv_color_hex(active ? SHELF_COL_PRIMARY_CONTAINER
                                                            : SHELF_COL_SURFACE_LOW), 0);
    }
    if (lbl) {
        lv_label_set_text(lbl, text ? text : "");
        lv_obj_set_style_text_color(lbl, lv_color_hex(active ? SHELF_COL_PRIMARY
                                                             : SHELF_COL_ON_SURFACE_VARIANT), 0);
    }
}

/* =================================================== Master FX Page */

static bool fx_enabled(int id)
{
    switch (id) {
    case FX_FADE:  return g_cfg.fade_enabled;
    case FX_CF:    return g_cfg.crossfeed_enabled;
    case FX_WIDTH: return g_cfg.width_enabled;
    case FX_HAAS:  return g_cfg.haas_enabled;
    case FX_BASS:  return g_cfg.bass_enabled;
    case FX_ANTI:  return g_cfg.anti_enabled;
    default:       return false;
    }
}

static void fx_send_enable(int id, bool on)
{
    const char * s = on ? "on" : "off";
    switch (id) {
    case FX_FADE:  shelf_audioc_command("fade %s", s); break;
    case FX_CF:    shelf_audioc_command("crossfeed %s", s); break;
    case FX_WIDTH: shelf_audioc_command("width %s", s); break;
    case FX_HAAS:  shelf_audioc_command("haas %s", s); break;
    case FX_BASS:  shelf_audioc_command("bass %s", s); break;
    case FX_ANTI:  shelf_audioc_command("anti %s", s); break;
    default: break;
    }
}

static int fx_cfg_slider_value(int id)
{
    switch (id) {
    case FX_FADE:  return g_cfg.fade_ms;
    case FX_CF:    return (int) lroundf(g_cfg.crossfeed * 100.0f);
    case FX_WIDTH: return (int) lroundf(g_cfg.width * 100.0f);
    case FX_HAAS:  return g_cfg.haas_level;
    case FX_BASS:  return g_cfg.bass_level;
    case FX_ANTI:  return g_cfg.anti_level;
    default:       return 0;
    }
}

static void update_fx_value(int id)
{
    if (id < 0 || id >= FX_COUNT) return;
    char buf[24];
    switch (id) {
    case FX_FADE:  snprintf(buf, sizeof(buf), "%d ms", g_cfg.fade_ms); break;
    case FX_CF:    snprintf(buf, sizeof(buf), "%d%%", (int) lroundf(g_cfg.crossfeed * 100.0f)); break;
    case FX_WIDTH: snprintf(buf, sizeof(buf), "%d%%", (int) lroundf(g_cfg.width * 100.0f)); break;
    case FX_HAAS:  snprintf(buf, sizeof(buf), "%d%%", g_cfg.haas_level); break;
    case FX_BASS:  snprintf(buf, sizeof(buf), "%d%%", g_cfg.bass_level); break;
    case FX_ANTI:  snprintf(buf, sizeof(buf), "%d%%", g_cfg.anti_level); break;
    default:       buf[0] = '\0'; break;
    }
    update_value_pill(g_fx_val_pill[id], g_fx_value[id], buf, fx_enabled(id));
}

static void update_fx_state(int id, bool animate)
{
    if (id < 0 || id >= FX_COUNT) return;
    bool on = fx_enabled(id);
    shelf_ui_switch_set(&g_fx_switches[id], on, animate);
    if (g_fx_slider[id]) {
        uint32_t acc = on ? SHELF_COL_PRIMARY : SHELF_COL_OUTLINE;
        lv_obj_set_style_bg_color(g_fx_slider[id], lv_color_hex(acc), LV_PART_INDICATOR);
        lv_obj_set_style_border_color(g_fx_slider[id], lv_color_hex(acc), LV_PART_KNOB);
        shelf_ui_set_disabled(g_fx_slider[id], !on);
    }
    if (g_fx_val_pill[id]) {
        shelf_ui_set_disabled(g_fx_val_pill[id], !on);
    }
    if (id == FX_CF) {
        for (int i = 0; i < 5; i++) {
            if (g_fx_angle_chips[i]) shelf_ui_set_disabled(g_fx_angle_chips[i], !on);
        }
    }
    update_fx_value(id);
}

static void fx_val_reset_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int id = (int) (intptr_t) lv_event_get_user_data(e);
    if (id < 0 || id >= FX_COUNT || !fx_enabled(id)) return;
    int neutral = (id == FX_WIDTH) ? 100 : 0;
    g_syncing = true;
    if (g_fx_slider[id]) {
        shelf_anim_slider_to(g_fx_slider[id], neutral, 200, SHELF_CURVE_EASE_OUT);
    }
    g_syncing = false;
    switch (id) {
    case FX_FADE:  g_cfg.fade_ms = 0; shelf_audioc_command("fade 0"); break;
    case FX_CF:    g_cfg.crossfeed = 0.0f; shelf_audioc_command("crossfeed 0"); break;
    case FX_WIDTH: g_cfg.width = 1.0f; shelf_audioc_command("width 1.00"); break;
    case FX_HAAS:  g_cfg.haas_level = 0; shelf_audioc_command("haas 0"); break;
    case FX_BASS:  g_cfg.bass_level = 0; shelf_audioc_command("bass 0"); break;
    case FX_ANTI:  g_cfg.anti_level = 0; shelf_audioc_command("anti 0"); break;
    default: break;
    }
    update_fx_value(id);
}

static void fx_show_loupe(int id)
{
    if (id < 0 || id >= FX_COUNT || !g_fx_slider[id]) return;
    int v = (int) lv_slider_get_value(g_fx_slider[id]);
    int neutral = (id == FX_WIDTH) ? 100 : 0;
    char buf[24];
    if (id == FX_FADE) snprintf(buf, sizeof(buf), "%d ms", v);
    else snprintf(buf, sizeof(buf), "%d%%", v);
    uint32_t bg = (v == neutral) ? SHELF_COL_INK_PILL : SHELF_COL_PRIMARY;
    shelf_ui_drag_bubble_show_for_obj(&g_fx_bubble, g_fx_slider[id], buf, NULL, bg);
}

static void fx_slider_touch_cb(lv_event_t * e)
{
    int id = (int) (intptr_t) lv_event_get_user_data(e);
    if (id < 0 || id >= FX_COUNT || !g_fx_slider[id]) return;
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) {
        if (code == LV_EVENT_PRESSED) shelf_anim_cancel(g_fx_slider[id]);
        fx_show_loupe(id);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        shelf_ui_drag_bubble_hide(&g_fx_bubble, true);
    }
}

static void mode_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx > 2) return;
    g_cfg.tone_mode = idx;
    shelf_audioc_command("tone mode %s", tone_mode_cmds[idx]);
    shelf_ui_seg_tabs_set_active(&g_fx_tone_tabs, idx, true);
}

static void fx_toggle_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int id = (int) (intptr_t) lv_event_get_user_data(e);
    if (id < 0 || id >= FX_COUNT) return;
    bool on = !fx_enabled(id);
    switch (id) {
    case FX_FADE:  g_cfg.fade_enabled = on; break;
    case FX_CF:    g_cfg.crossfeed_enabled = on; break;
    case FX_WIDTH: g_cfg.width_enabled = on; break;
    case FX_HAAS:  g_cfg.haas_enabled = on; break;
    case FX_BASS:  g_cfg.bass_enabled = on; break;
    case FX_ANTI:  g_cfg.anti_enabled = on; break;
    default: return;
    }
    fx_send_enable(id, on);
    update_fx_state(id, true);
}

static void fx_slider_cb(lv_event_t * e)
{
    if (g_syncing) return;
    int id = (int) (intptr_t) lv_event_get_user_data(e);
    if (id < 0 || id >= FX_COUNT || !g_fx_slider[id]) return;
    int v = (int) lv_slider_get_value(g_fx_slider[id]);
    bool turned_on = false;
    switch (id) {
    case FX_FADE:
        g_cfg.fade_ms = v;
        shelf_audioc_command("fade %d", v);
        if (!g_cfg.fade_enabled) {
            g_cfg.fade_enabled = true;
            fx_send_enable(id, true);
            turned_on = true;
        }
        break;
    case FX_CF:
        g_cfg.crossfeed = (float) v / 100.0f;
        shelf_audioc_command("crossfeed %d", v);
        if (v > 0 && !g_cfg.crossfeed_enabled) {
            g_cfg.crossfeed_enabled = true;
            fx_send_enable(id, true);
            turned_on = true;
        }
        break;
    case FX_WIDTH:
        g_cfg.width = (float) v / 100.0f;
        shelf_audioc_command("width %.2f", (double) g_cfg.width);
        if (!g_cfg.width_enabled) {
            g_cfg.width_enabled = true;
            fx_send_enable(id, true);
            turned_on = true;
        }
        break;
    case FX_HAAS:
        g_cfg.haas_level = v;
        shelf_audioc_command("haas %d", v);
        if (v > 0 && !g_cfg.haas_enabled) {
            g_cfg.haas_enabled = true;
            fx_send_enable(id, true);
            turned_on = true;
        }
        break;
    case FX_BASS:
        g_cfg.bass_level = v;
        shelf_audioc_command("bass %d", v);
        if (v > 0 && !g_cfg.bass_enabled) {
            g_cfg.bass_enabled = true;
            fx_send_enable(id, true);
            turned_on = true;
        }
        break;
    case FX_ANTI:
        g_cfg.anti_level = v;
        shelf_audioc_command("anti %d", v);
        if (v > 0 && !g_cfg.anti_enabled) {
            g_cfg.anti_enabled = true;
            fx_send_enable(id, true);
            turned_on = true;
        }
        break;
    default:
        break;
    }
    if (turned_on) update_fx_state(id, true);
    else update_fx_value(id);
    fx_show_loupe(id);
}

static void fx_angle_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int angle = (int) (intptr_t) lv_event_get_user_data(e);
    g_cfg.crossfeed_angle = angle;
    shelf_audioc_command("crossfeed angle %d", angle);
    for (int i = 0; i < 5; i++) {
        shelf_ui_chip_set_selected(g_fx_angle_chips[i], cf_angles[i] == angle);
    }
}

static int build_fx_card(lv_obj_t * parent, int y, int id, const char * title,
                         const char * sub, int min, int max)
{
    int card_h = (id == FX_CF) ? 196 : 124;
    lv_obj_t * card = shelf_ui_card_create(parent, SHELF_MARGIN_X, y, SHELF_CONTENT_W, card_h);

    /* Clickable header row with real M3 switch */
    lv_obj_t * header = shelf_ui_box(card, 0, 0, SHELF_CONTENT_W, 64);
    lv_obj_add_flag(header, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(header, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(header, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_event_cb(header, fx_toggle_cb, LV_EVENT_SHORT_CLICKED, (void *) (intptr_t) id);

    lv_obj_t * tl = shelf_ui_label(header, title, SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(tl, 18, 11);
    lv_obj_set_width(tl, 336);
    lv_label_set_long_mode(tl, LV_LABEL_LONG_DOT);

    lv_obj_t * sl = shelf_ui_label(header, sub, SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(sl, 18, 37);
    lv_obj_set_width(sl, 336);
    lv_label_set_long_mode(sl, LV_LABEL_LONG_DOT);

    shelf_ui_switch_create(&g_fx_switches[id], header, SHELF_CONTENT_W - 56 - 12, 8,
                           fx_enabled(id), SHELF_COL_PRIMARY, fx_toggle_cb,
                           (void *) (intptr_t) id);

    shelf_ui_divider(card, 18, 64, SHELF_CONTENT_W - 36, false);

    /* Precision slider + live unit pill badge */
    int init = fx_cfg_slider_value(id);
    g_fx_slider[id] = shelf_ui_slider(card, 18, 76, 318, 36,
                                      SHELF_SLIDER_PRECISION, min, max, init,
                                      fx_enabled(id) ? SHELF_COL_PRIMARY : SHELF_COL_OUTLINE,
                                      fx_slider_cb, (void *) (intptr_t) id);
    lv_obj_add_event_cb(g_fx_slider[id], fx_slider_touch_cb, LV_EVENT_PRESSED, (void *) (intptr_t) id);
    lv_obj_add_event_cb(g_fx_slider[id], fx_slider_touch_cb, LV_EVENT_PRESSING, (void *) (intptr_t) id);
    lv_obj_add_event_cb(g_fx_slider[id], fx_slider_touch_cb, LV_EVENT_RELEASED, (void *) (intptr_t) id);
    lv_obj_add_event_cb(g_fx_slider[id], fx_slider_touch_cb, LV_EVENT_PRESS_LOST, (void *) (intptr_t) id);

    g_fx_val_pill[id] = make_value_pill(card, 348, 80, 74, 28, "", fx_enabled(id),
                                        &g_fx_value[id], fx_val_reset_cb,
                                        (void *) (intptr_t) id);

    /* Visible >=44px Crossfeed angle chips */
    if (id == FX_CF) {
        lv_obj_t * al = shelf_ui_label(card, "延迟角度", SHELF_FONT_CAPTION,
                                       SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(al, 18, 118);

        for (int i = 0; i < 5; i++) {
            char buf[12];
            if (cf_angles[i] == 0) snprintf(buf, sizeof(buf), "0°");
            else snprintf(buf, sizeof(buf), "%d°", cf_angles[i]);
            bool sel = (g_cfg.crossfeed_angle == cf_angles[i]);
            g_fx_angle_chips[i] = shelf_ui_chip(card, 18 + i * 82, 138, 76, 44,
                                                buf, sel, fx_angle_cb,
                                                (void *) (intptr_t) cf_angles[i]);
        }
    }

    return y + card_h + 12;
}

void shelf_fx_ui_build_master(lv_obj_t * parent)
{
    shelf_fx_ui_reset();
    if (!g_shelf_styles.initialized) shelf_theme_init();
    load_cfg();
    fx_bubble_init();

    /* Active Tone Engine segmented tabs */
    lv_obj_t * lbl = shelf_ui_label(parent, "当前音色引擎", SHELF_FONT_CAPTION,
                                    SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(lbl, 24, 6);

    shelf_ui_seg_tabs_create(&g_fx_tone_tabs, parent, SHELF_MARGIN_X, 26,
                             SHELF_CONTENT_W, 48, tone_mode_names, 3,
                             g_cfg.tone_mode, true, mode_cb);

    int y = 88;
    y = build_fx_card(parent, y, FX_CF, "交叉馈送",
                      "近似音箱自然串扰，减轻耳机听感疲劳", 0, 100);
    y = build_fx_card(parent, y, FX_WIDTH, "立体声宽度",
                      "0% 单声道 · 100% 原始 · 200% 加宽", 0, 200);
    y = build_fx_card(parent, y, FX_FADE, "淡入淡出",
                      "曲目切换与暂停恢复平滑过渡", 0, 2000);
    y = build_fx_card(parent, y, FX_HAAS, "哈斯环绕",
                      "微延时对侧通道以扩展横向声场", 0, 100);
    y = build_fx_card(parent, y, FX_BASS, "感知低音增强",
                      "生成低频谐波，小单元亦具扎实低频", 0, 100);
    y = build_fx_card(parent, y, FX_ANTI, "声学抗疲劳",
                      "柔和衰减 3 kHz / 8.5 kHz 刺耳能量", 0, 100);

    shelf_ui_box(parent, 0, y, 1, 24);

    g_syncing = true;
    for (int id = 0; id < FX_COUNT; id++) {
        if (g_fx_slider[id]) {
            lv_slider_set_value(g_fx_slider[id], fx_cfg_slider_value(id), LV_ANIM_OFF);
        }
        update_fx_state(id, false);
    }
    g_syncing = false;
}

/* =================================================== 10-Band PEQ Page */

static const char * peq_type_name(int type)
{
    if (type == SHELF_PEQ_TYPE_LOW_SHELF) return "低架";
    if (type == SHELF_PEQ_TYPE_HIGH_SHELF) return "高架";
    return "峰值";
}

static int freq_to_slider(int hz)
{
    if (hz < 20) hz = 20;
    if (hz > 20000) hz = 20000;
    return (int) lround(log((double) hz / 20.0) / log(1000.0) * 1000.0);
}

static int slider_to_freq(int v)
{
    double f = 20.0 * pow(1000.0, (double) v / 1000.0);
    return (int) lround(f);
}

/* Lightweight biquad magnitude response (matches shelf_dsp.c @ 48 kHz) */
static bool peq_bq_coeff(int type, double freq, double gain_db, double q, double c[5])
{
    const double rate = 48000.0;
    if (q <= 0.01) q = 0.01;
    if (freq < 10.0) freq = 10.0;
    if (freq > 0.45 * rate) freq = 0.45 * rate;

    double A = pow(10.0, gain_db / 40.0);
    double w0 = 2.0 * SHELF_PI * freq / rate;
    double cosw = cos(w0);
    double alpha = sin(w0) / (2.0 * q);
    double b0, b1, b2, a0, a1, a2;

    if (type == SHELF_PEQ_TYPE_LOW_SHELF) {
        double k = 2.0 * sqrt(A) * alpha;
        b0 = A * ((A + 1.0) - (A - 1.0) * cosw + k);
        b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cosw);
        b2 = A * ((A + 1.0) - (A - 1.0) * cosw - k);
        a0 = (A + 1.0) + (A - 1.0) * cosw + k;
        a1 = -2.0 * ((A - 1.0) + (A + 1.0) * cosw);
        a2 = (A + 1.0) + (A - 1.0) * cosw - k;
    } else if (type == SHELF_PEQ_TYPE_HIGH_SHELF) {
        double k = 2.0 * sqrt(A) * alpha;
        b0 = A * ((A + 1.0) + (A - 1.0) * cosw + k);
        b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cosw);
        b2 = A * ((A + 1.0) + (A - 1.0) * cosw - k);
        a0 = (A + 1.0) - (A - 1.0) * cosw + k;
        a1 = 2.0 * ((A - 1.0) - (A + 1.0) * cosw);
        a2 = (A + 1.0) - (A - 1.0) * cosw - k;
    } else {
        b0 = 1.0 + alpha * A;
        b1 = -2.0 * cosw;
        b2 = 1.0 - alpha * A;
        a0 = 1.0 + alpha / A;
        a1 = -2.0 * cosw;
        a2 = 1.0 - alpha / A;
    }
    if (fabs(a0) < 1e-12) return false;
    c[0] = b0 / a0;
    c[1] = b1 / a0;
    c[2] = b2 / a0;
    c[3] = a1 / a0;
    c[4] = a2 / a0;
    return true;
}

static double peq_bq_response_db(const double c[5], double freq)
{
    const double rate = 48000.0;
    double w = 2.0 * SHELF_PI * freq / rate;
    double cw = cos(w), sw = sin(w);
    double c2w = 2.0 * cw * cw - 1.0;
    double s2w = 2.0 * sw * cw;
    double nr = c[0] + c[1] * cw + c[2] * c2w;
    double ni = -c[1] * sw - c[2] * s2w;
    double dr = 1.0 + c[3] * cw + c[4] * c2w;
    double di = -c[3] * sw - c[4] * s2w;
    double num = nr * nr + ni * ni;
    double den = dr * dr + di * di;
    if (num < 1e-30) num = 1e-30;
    if (den < 1e-30) den = 1e-30;
    return 10.0 * log10(num / den);
}

static double peq_db_to_plot_y(double db)
{
    if (db > 13.0) db = 13.0;
    if (db < -13.0) db = -13.0;
    return (double) PEQ_PLOT_ZERO_Y - (db / 12.0) * ((double) PEQ_PLOT_H * 0.5);
}

static double peq_freq_to_plot_x(double freq)
{
    if (freq < 20.0) freq = 20.0;
    if (freq > 20000.0) freq = 20000.0;
    double t = log10(freq / 20.0) / 3.0;
    return (double) PEQ_PLOT_X + t * (double) PEQ_PLOT_W;
}

static void peq_halo_hide_done(lv_anim_t * a)
{
    lv_obj_t * halo = (lv_obj_t *) a->var;
    if (halo && lv_obj_is_valid(halo)) {
        lv_obj_add_flag(halo, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_opa(halo, LV_OPA_COVER, 0);
    }
}

static void peq_update_curve(bool animate)
{
    if (!g_peq_curve_line) return;

    double coeffs[SHELF_PEQ_BANDS][5];
    bool active[SHELF_PEQ_BANDS];
    for (int b = 0; b < SHELF_PEQ_BANDS; b++) {
        const shelf_peq_band_t * pb = &g_cfg.peq[b];
        if (pb->enabled && fabsf(pb->gain_db) > 0.01f) {
            active[b] = peq_bq_coeff(pb->type, (double) pb->freq_hz,
                                     (double) pb->gain_db, (double) pb->q, coeffs[b]);
        } else {
            active[b] = false;
        }
    }

    for (int i = 0; i < PEQ_CURVE_SAMPLES; i++) {
        double t = (double) i / (double) (PEQ_CURVE_SAMPLES - 1);
        double freq = 20.0 * pow(1000.0, t);
        double total_db = (double) g_cfg.peq_preamp_db;
        for (int b = 0; b < SHELF_PEQ_BANDS; b++) {
            if (active[b]) total_db += peq_bq_response_db(coeffs[b], freq);
        }
        g_peq_curve_pts[i].x = (lv_value_precise_t) lround((double) PEQ_PLOT_X + t * (double) PEQ_PLOT_W);
        g_peq_curve_pts[i].y = (lv_value_precise_t) lround(peq_db_to_plot_y(total_db));
    }

    lv_line_set_points(g_peq_curve_line, g_peq_curve_pts, PEQ_CURVE_SAMPLES);
    lv_obj_set_style_line_color(g_peq_curve_line,
                                lv_color_hex(g_cfg.peq_enabled ? SHELF_COL_PRIMARY
                                                               : SHELF_COL_OUTLINE), 0);

    if (g_peq_sel_dot && g_peq_sel >= 0 && g_peq_sel < SHELF_PEQ_BANDS) {
        double sf = (double) g_cfg.peq[g_peq_sel].freq_hz;
        double total_db = (double) g_cfg.peq_preamp_db;
        for (int b = 0; b < SHELF_PEQ_BANDS; b++) {
            if (active[b]) total_db += peq_bq_response_db(coeffs[b], sf);
        }
        int dx = (int) lround(peq_freq_to_plot_x(sf)) - 6;
        int dy = (int) lround(peq_db_to_plot_y(total_db)) - 6;
        if (animate) {
            shelf_anim_move_x_ex(g_peq_sel_dot, dx, SHELF_ANIM_SLIDE_MS,
                                 SHELF_CURVE_EASE_OUT, NULL);
            shelf_anim_move_y_ex(g_peq_sel_dot, dy, SHELF_ANIM_SLIDE_MS,
                                 SHELF_CURVE_EASE_OUT, NULL);
            if (g_peq_sel_halo && lv_obj_is_valid(g_peq_sel_halo) && g_cfg.peq_enabled) {
                shelf_anim_cancel(g_peq_sel_halo);
                lv_obj_set_pos(g_peq_sel_halo, dx - 3, dy - 3);
                lv_obj_remove_flag(g_peq_sel_halo, LV_OBJ_FLAG_HIDDEN);
                shelf_anim_opa(g_peq_sel_halo, 220, LV_OPA_TRANSP, 260, peq_halo_hide_done);
            }
        } else {
            shelf_anim_cancel(g_peq_sel_dot);
            lv_obj_set_pos(g_peq_sel_dot, dx, dy);
        }
        lv_obj_set_style_bg_color(g_peq_sel_dot,
                                  lv_color_hex(g_cfg.peq_enabled ? SHELF_COL_PRIMARY
                                                                 : SHELF_COL_OUTLINE), 0);
        shelf_ui_set_disabled(g_peq_sel_dot, !g_cfg.peq_enabled);
    }
}

static void peq_sync_disabled_states(void)
{
    bool off = !g_cfg.peq_enabled;
    shelf_ui_set_disabled(g_peq_freq_slider, off);
    shelf_ui_set_disabled(g_peq_gain_slider, off);
    shelf_ui_set_disabled(g_peq_q_slider, off);
    shelf_ui_set_disabled(g_peq_preamp_slider, off);
    shelf_ui_set_disabled(g_peq_freq_pill, off);
    shelf_ui_set_disabled(g_peq_gain_pill, off);
    shelf_ui_set_disabled(g_peq_q_pill, off);
    shelf_ui_set_disabled(g_peq_preamp_pill, off);
    for (int t = 0; t < 3; t++) {
        shelf_ui_set_disabled(g_peq_type_chips[t], off);
    }
    if (g_peq_freq_pill) {
        update_value_pill(g_peq_freq_pill, g_peq_freq_value,
                          g_peq_freq_value ? lv_label_get_text(g_peq_freq_value) : "", !off);
    }
    if (g_peq_gain_pill) {
        update_value_pill(g_peq_gain_pill, g_peq_gain_value,
                          g_peq_gain_value ? lv_label_get_text(g_peq_gain_value) : "", !off);
    }
    if (g_peq_q_pill) {
        update_value_pill(g_peq_q_pill, g_peq_q_value,
                          g_peq_q_value ? lv_label_get_text(g_peq_q_value) : "", !off);
    }
    if (g_peq_preamp_pill) {
        update_value_pill(g_peq_preamp_pill, g_peq_preamp_value,
                          g_peq_preamp_value ? lv_label_get_text(g_peq_preamp_value) : "", !off);
    }
    for (int i = 0; i < SHELF_PEQ_BANDS; i++) {
        if (g_peq_band_dots[i]) {
            lv_obj_set_style_bg_color(g_peq_band_dots[i],
                                      lv_color_hex(off ? SHELF_COL_OUTLINE : SHELF_COL_PRIMARY), 0);
        }
    }
}

static void peq_update_toggle(bool animate)
{
    shelf_ui_switch_set(&g_peq_switch, g_cfg.peq_enabled, animate);
    if (g_peq_toggle_sub) {
        lv_label_set_text(g_peq_toggle_sub,
                          g_cfg.peq_enabled ? "10 段参数均衡 · 已启用" : "当前未启用 · 开启开关以调节");
        lv_obj_set_style_text_color(g_peq_toggle_sub,
                                    lv_color_hex(g_cfg.peq_enabled ? SHELF_COL_PRIMARY
                                                                   : SHELF_COL_ON_SURFACE_MUTED), 0);
    }
    peq_sync_disabled_states();
    peq_update_curve(false);
}

static void peq_ensure_active(void)
{
    bool changed = false;
    if (!g_cfg.peq_enabled) {
        g_cfg.peq_enabled = true;
        shelf_audioc_command("peq on");
        changed = true;
    }
    if (g_cfg.tone_mode != SHELF_TONE_PEQ) {
        g_cfg.tone_mode = SHELF_TONE_PEQ;
        shelf_audioc_command("tone mode peq");
    }
    if (changed) peq_update_toggle(true);
}

static void peq_send_band(void)
{
    const shelf_peq_band_t * b = &g_cfg.peq[g_peq_sel];
    peq_ensure_active();
    shelf_audioc_command("peq band %d %d %.1f %.2f %d", g_peq_sel,
                         b->freq_hz, (double) b->gain_db, (double) b->q, b->type);
}

static void peq_show_loupe(int which)
{
    char buf[32];
    if (which == 0 && g_peq_freq_slider) {
        int hz = slider_to_freq((int) lv_slider_get_value(g_peq_freq_slider));
        if (hz >= 1000) snprintf(buf, sizeof(buf), "%.2f kHz", (double) hz / 1000.0);
        else snprintf(buf, sizeof(buf), "%d Hz", hz);
        shelf_ui_drag_bubble_show_for_obj(&g_fx_bubble, g_peq_freq_slider,
                                          buf, "频率", SHELF_COL_PRIMARY);
    } else if (which == 1 && g_peq_gain_slider) {
        int v = (int) lv_slider_get_value(g_peq_gain_slider);
        snprintf(buf, sizeof(buf), "%+.1f dB", (double) v / 10.0);
        uint32_t bg = (v == 0) ? SHELF_COL_INK_PILL : SHELF_COL_PRIMARY;
        shelf_ui_drag_bubble_show_for_obj(&g_fx_bubble, g_peq_gain_slider, buf, "增益", bg);
    } else if (which == 2 && g_peq_q_slider) {
        int v = (int) lv_slider_get_value(g_peq_q_slider);
        snprintf(buf, sizeof(buf), "Q %.2f", (double) v / 100.0);
        shelf_ui_drag_bubble_show_for_obj(&g_fx_bubble, g_peq_q_slider,
                                          buf, "Q 值", SHELF_COL_PRIMARY);
    } else if (which == 3 && g_peq_preamp_slider) {
        int v = (int) lv_slider_get_value(g_peq_preamp_slider);
        snprintf(buf, sizeof(buf), "%+.1f dB", (double) v / 10.0);
        uint32_t bg = (v == 0) ? SHELF_COL_INK_PILL : SHELF_COL_PRIMARY;
        shelf_ui_drag_bubble_show_for_obj(&g_fx_bubble, g_peq_preamp_slider, buf, "前级", bg);
    }
}

static void peq_slider_touch_cb(lv_event_t * e)
{
    int which = (int) (intptr_t) lv_event_get_user_data(e);
    lv_obj_t * target = lv_event_get_target_obj(e);
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) {
        if (code == LV_EVENT_PRESSED && target) shelf_anim_cancel(target);
        peq_show_loupe(which);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        shelf_ui_drag_bubble_hide(&g_fx_bubble, true);
    }
}

static void peq_update_band_ui(bool animate)
{
    const shelf_peq_band_t * b = &g_cfg.peq[g_peq_sel];
    char buf[64];
    snprintf(buf, sizeof(buf), "频段 %d · %s", g_peq_sel + 1, peq_type_name(b->type));
    if (g_peq_band_title) lv_label_set_text(g_peq_band_title, buf);

    for (int t = 0; t < 3; t++) {
        shelf_ui_chip_set_selected(g_peq_type_chips[t], b->type == t);
    }

    g_syncing = true;
    if (g_peq_freq_slider) {
        int fv = freq_to_slider(b->freq_hz);
        if (animate) shelf_anim_slider_to(g_peq_freq_slider, fv, 180, SHELF_CURVE_EASE_OUT);
        else lv_slider_set_value(g_peq_freq_slider, fv, LV_ANIM_OFF);
    }
    if (g_peq_freq_value) {
        if (b->freq_hz >= 1000)
            snprintf(buf, sizeof(buf), "%.2f kHz", (double) b->freq_hz / 1000.0);
        else
            snprintf(buf, sizeof(buf), "%d Hz", b->freq_hz);
        lv_label_set_text(g_peq_freq_value, buf);
    }
    if (g_peq_gain_slider) {
        int gv = (int) lroundf(b->gain_db * 10.0f);
        if (animate) shelf_anim_slider_to(g_peq_gain_slider, gv, 180, SHELF_CURVE_EASE_OUT);
        else lv_slider_set_value(g_peq_gain_slider, gv, LV_ANIM_OFF);
    }
    if (g_peq_gain_value) {
        snprintf(buf, sizeof(buf), "%+.1f dB", (double) b->gain_db);
        lv_label_set_text(g_peq_gain_value, buf);
    }
    if (g_peq_q_slider) {
        int qv = (int) lroundf(b->q * 100.0f);
        if (animate) shelf_anim_slider_to(g_peq_q_slider, qv, 180, SHELF_CURVE_EASE_OUT);
        else lv_slider_set_value(g_peq_q_slider, qv, LV_ANIM_OFF);
    }
    if (g_peq_q_value) {
        snprintf(buf, sizeof(buf), "Q %.2f", (double) b->q);
        lv_label_set_text(g_peq_q_value, buf);
    }
    g_syncing = false;

    for (int i = 0; i < SHELF_PEQ_BANDS; i++) {
        bool sel = (i == g_peq_sel);
        bool has_gain = g_cfg.peq[i].enabled && fabsf(g_cfg.peq[i].gain_db) >= 0.05f;
        if (g_peq_band_btns[i]) {
            lv_obj_set_style_bg_color(g_peq_band_btns[i],
                                      lv_color_hex(sel ? SHELF_COL_INK_PILL : SHELF_COL_SURFACE_CARD), 0);
            lv_obj_set_style_border_color(g_peq_band_btns[i],
                                          lv_color_hex(sel ? SHELF_COL_INK_PILL : SHELF_COL_OUTLINE_SUBTLE), 0);
        }
        if (g_peq_band_lbls[i]) {
            lv_obj_set_style_text_color(g_peq_band_lbls[i],
                                        lv_color_hex(sel ? SHELF_COL_ON_INK_PILL : SHELF_COL_ON_SURFACE), 0);
        }
        if (g_peq_band_dots[i]) {
            if (has_gain) lv_obj_remove_flag(g_peq_band_dots[i], LV_OBJ_FLAG_HIDDEN);
            else lv_obj_add_flag(g_peq_band_dots[i], LV_OBJ_FLAG_HIDDEN);
        }
    }

    peq_update_curve(animate);
}

static void peq_toggle_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    g_cfg.peq_enabled = !g_cfg.peq_enabled;
    if (g_cfg.peq_enabled) {
        g_cfg.tone_mode = SHELF_TONE_PEQ;
        shelf_audioc_command("tone mode peq");
        shelf_audioc_command("peq on");
    } else {
        shelf_audioc_command("peq off");
    }
    peq_update_toggle(true);
}

static void peq_preamp_cb(lv_event_t * e)
{
    (void) e;
    if (g_syncing || !g_peq_preamp_slider) return;
    int raw = (int) lv_slider_get_value(g_peq_preamp_slider);
    int v = (int) shelf_ui_slider_snap_zero(raw, 3);
    if (v != raw) {
        g_syncing = true;
        lv_slider_set_value(g_peq_preamp_slider, v, LV_ANIM_OFF);
        g_syncing = false;
    }
    float db = (float) v / 10.0f;
    g_cfg.peq_preamp_db = db;
    shelf_audioc_command("peq preamp %.2f", (double) db);
    char buf[24];
    snprintf(buf, sizeof(buf), "%+.1f dB", (double) db);
    if (g_peq_preamp_value) lv_label_set_text(g_peq_preamp_value, buf);
    peq_show_loupe(3);
    peq_update_curve(false);
}

static void peq_preamp_reset_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (!g_cfg.peq_enabled) return;
    g_cfg.peq_preamp_db = 0.0f;
    g_syncing = true;
    if (g_peq_preamp_slider) {
        shelf_anim_slider_to(g_peq_preamp_slider, 0, 200, SHELF_CURVE_EASE_OUT);
    }
    g_syncing = false;
    if (g_peq_preamp_value) lv_label_set_text(g_peq_preamp_value, "+0.0 dB");
    shelf_audioc_command("peq preamp 0.00");
    peq_update_curve(true);
}

static void peq_band_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= SHELF_PEQ_BANDS) return;
    g_peq_sel = idx;
    peq_update_band_ui(true);
}

static void peq_type_chip_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (!g_cfg.peq_enabled) return;
    int type = (int) (intptr_t) lv_event_get_user_data(e);
    if (type < 0 || type > 2) return;
    g_cfg.peq[g_peq_sel].type = type;
    peq_send_band();
    peq_update_band_ui(false);
}

static void peq_freq_cb(lv_event_t * e)
{
    (void) e;
    if (g_syncing || !g_peq_freq_slider) return;
    g_cfg.peq[g_peq_sel].freq_hz = slider_to_freq((int) lv_slider_get_value(g_peq_freq_slider));
    peq_send_band();
    peq_show_loupe(0);
    peq_update_band_ui(false);
}

static void peq_freq_reset_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (!g_cfg.peq_enabled) return;
    g_cfg.peq[g_peq_sel].freq_hz = shelf_eq_frequency_hz(g_peq_sel);
    peq_send_band();
    peq_update_band_ui(true);
}

static void peq_gain_cb(lv_event_t * e)
{
    (void) e;
    if (g_syncing || !g_peq_gain_slider) return;
    int raw = (int) lv_slider_get_value(g_peq_gain_slider);
    int v = (int) shelf_ui_slider_snap_zero(raw, 3);
    if (v != raw) {
        g_syncing = true;
        lv_slider_set_value(g_peq_gain_slider, v, LV_ANIM_OFF);
        g_syncing = false;
    }
    g_cfg.peq[g_peq_sel].gain_db = (float) v / 10.0f;
    peq_send_band();
    peq_show_loupe(1);
    peq_update_band_ui(false);
}

static void peq_gain_reset_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (!g_cfg.peq_enabled) return;
    g_cfg.peq[g_peq_sel].gain_db = 0.0f;
    peq_send_band();
    peq_update_band_ui(true);
}

static void peq_q_cb(lv_event_t * e)
{
    (void) e;
    if (g_syncing || !g_peq_q_slider) return;
    g_cfg.peq[g_peq_sel].q = (float) lv_slider_get_value(g_peq_q_slider) / 100.0f;
    peq_send_band();
    peq_show_loupe(2);
    peq_update_band_ui(false);
}

static void peq_q_reset_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (!g_cfg.peq_enabled) return;
    g_cfg.peq[g_peq_sel].q = 0.70f;
    peq_send_band();
    peq_update_band_ui(true);
}

static void peq_reset_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_audioc_command("peq reset");
    load_cfg();
    g_syncing = true;
    if (g_peq_preamp_slider) {
        shelf_anim_slider_to(g_peq_preamp_slider,
                             (int) lroundf(g_cfg.peq_preamp_db * 10.0f),
                             200, SHELF_CURVE_EASE_OUT);
    }
    if (g_peq_preamp_value) {
        char buf[24];
        snprintf(buf, sizeof(buf), "%+.1f dB", (double) g_cfg.peq_preamp_db);
        lv_label_set_text(g_peq_preamp_value, buf);
    }
    g_syncing = false;
    peq_update_toggle(true);
    peq_update_band_ui(true);
}

static void build_peq_curve_card(lv_obj_t * parent, int y)
{
    lv_obj_t * card = shelf_ui_card_create(parent, SHELF_MARGIN_X, y, SHELF_CONTENT_W, 112);

    /* Horizontal dB gridlines: +12 / 0 / -12 */
    lv_obj_t * h_top = shelf_ui_divider(card, PEQ_PLOT_X, PEQ_PLOT_Y, PEQ_PLOT_W, false);
    lv_obj_set_style_bg_opa(h_top, 140, 0);

    lv_obj_t * h_zero = shelf_ui_box(card, PEQ_PLOT_X, PEQ_PLOT_ZERO_Y, PEQ_PLOT_W, 1);
    lv_obj_set_style_bg_color(h_zero, lv_color_hex(SHELF_COL_OUTLINE), 0);
    lv_obj_set_style_bg_opa(h_zero, LV_OPA_COVER, 0);
    lv_obj_clear_flag(h_zero, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t * h_bot = shelf_ui_divider(card, PEQ_PLOT_X, PEQ_PLOT_Y + PEQ_PLOT_H, PEQ_PLOT_W, false);
    lv_obj_set_style_bg_opa(h_bot, 140, 0);

    /* Vertical log decade gridlines: 100 Hz, 1 kHz, 10 kHz */
    static const double dec_freqs[3] = {100.0, 1000.0, 10000.0};
    for (int i = 0; i < 3; i++) {
        int vx = (int) lround(peq_freq_to_plot_x(dec_freqs[i]));
        lv_obj_t * vl = shelf_ui_box(card, vx, PEQ_PLOT_Y, 1, PEQ_PLOT_H);
        lv_obj_set_style_bg_color(vl, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);
        lv_obj_set_style_bg_opa(vl, 150, 0);
        lv_obj_clear_flag(vl, LV_OBJ_FLAG_CLICKABLE);
    }

    /* Left dB labels */
    lv_obj_t * l_hi = shelf_ui_label(card, "+12", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(l_hi, 4, PEQ_PLOT_Y - 7);
    lv_obj_set_width(l_hi, 28);
    lv_obj_set_style_text_align(l_hi, LV_TEXT_ALIGN_RIGHT, 0);

    lv_obj_t * l_0 = shelf_ui_label(card, "0", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_set_pos(l_0, 4, PEQ_PLOT_ZERO_Y - 7);
    lv_obj_set_width(l_0, 28);
    lv_obj_set_style_text_align(l_0, LV_TEXT_ALIGN_RIGHT, 0);

    lv_obj_t * l_lo = shelf_ui_label(card, "-12", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(l_lo, 4, PEQ_PLOT_Y + PEQ_PLOT_H - 7);
    lv_obj_set_width(l_lo, 28);
    lv_obj_set_style_text_align(l_lo, LV_TEXT_ALIGN_RIGHT, 0);

    /* Bottom frequency labels */
    static const struct { double f; const char * txt; } ticks[5] = {
        {20.0, "20"}, {100.0, "100"}, {1000.0, "1k"}, {10000.0, "10k"}, {20000.0, "20k"}
    };
    for (int i = 0; i < 5; i++) {
        int tx = (int) lround(peq_freq_to_plot_x(ticks[i].f)) - 16;
        if (i == 0) tx = PEQ_PLOT_X - 2;
        else if (i == 4) tx = PEQ_PLOT_X + PEQ_PLOT_W - 28;
        lv_obj_t * fl = shelf_ui_label(card, ticks[i].txt, SHELF_FONT_CAPTION,
                                       SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(fl, tx, 92);
        lv_obj_set_width(fl, 32);
        lv_obj_set_style_text_align(fl, i == 0 ? LV_TEXT_ALIGN_LEFT :
                                        i == 4 ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_CENTER, 0);
    }

    /* Composite live frequency-response curve (zero heap allocation!) */
    g_peq_curve_line = lv_line_create(card);
    lv_obj_set_pos(g_peq_curve_line, 0, 0);
    lv_obj_set_style_line_width(g_peq_curve_line, 3, 0);
    lv_obj_set_style_line_color(g_peq_curve_line, lv_color_hex(SHELF_COL_PRIMARY), 0);
    lv_obj_set_style_line_rounded(g_peq_curve_line, true, 0);
    lv_obj_clear_flag(g_peq_curve_line, LV_OBJ_FLAG_CLICKABLE);

    /* Subtle pulsing halo ring behind active PEQ band dot on band switch */
    g_peq_sel_halo = shelf_ui_box(card, PEQ_PLOT_X - 9, PEQ_PLOT_ZERO_Y - 9, 18, 18);
    lv_obj_set_style_bg_color(g_peq_sel_halo, lv_color_hex(SHELF_COL_PRIMARY_CONTAINER), 0);
    lv_obj_set_style_bg_opa(g_peq_sel_halo, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_peq_sel_halo, 2, 0);
    lv_obj_set_style_border_color(g_peq_sel_halo, lv_color_hex(SHELF_COL_PRIMARY), 0);
    lv_obj_set_style_radius(g_peq_sel_halo, 9, 0);
    lv_obj_clear_flag(g_peq_sel_halo, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(g_peq_sel_halo, LV_OBJ_FLAG_HIDDEN);

    /* Highlighted Terracotta marker dot for the active band */
    g_peq_sel_dot = shelf_ui_box(card, PEQ_PLOT_X - 6, PEQ_PLOT_ZERO_Y - 6, 12, 12);
    lv_obj_set_style_bg_color(g_peq_sel_dot, lv_color_hex(SHELF_COL_PRIMARY), 0);
    lv_obj_set_style_bg_opa(g_peq_sel_dot, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_peq_sel_dot, 2, 0);
    lv_obj_set_style_border_color(g_peq_sel_dot, lv_color_hex(SHELF_COL_SURFACE_CARD), 0);
    lv_obj_set_style_radius(g_peq_sel_dot, 6, 0);
    lv_obj_clear_flag(g_peq_sel_dot, LV_OBJ_FLAG_CLICKABLE);
}

static void build_peq_slider_row(lv_obj_t * card, int y, const char * title,
                                 shelf_slider_kind_t kind, int min, int max, int val,
                                 const char * val_txt, int loupe_id, lv_event_cb_t cb,
                                 lv_event_cb_t reset_cb,
                                 lv_obj_t ** out_slider, lv_obj_t ** out_pill,
                                 lv_obj_t ** out_val)
{
    lv_obj_t * tl = shelf_ui_label(card, title, SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(tl, 18, y);

    lv_obj_t * pill = make_value_pill(card, 326, y - 4, 96, 26, val_txt, g_cfg.peq_enabled,
                                      out_val, reset_cb, NULL);
    if (out_pill) *out_pill = pill;

    *out_slider = shelf_ui_slider(card, 18, y + 26, SHELF_CONTENT_W - 36, 32,
                                  kind, min, max, val, SHELF_COL_PRIMARY, cb, NULL);
    lv_obj_add_event_cb(*out_slider, peq_slider_touch_cb, LV_EVENT_PRESSED, (void *) (intptr_t) loupe_id);
    lv_obj_add_event_cb(*out_slider, peq_slider_touch_cb, LV_EVENT_PRESSING, (void *) (intptr_t) loupe_id);
    lv_obj_add_event_cb(*out_slider, peq_slider_touch_cb, LV_EVENT_RELEASED, (void *) (intptr_t) loupe_id);
    lv_obj_add_event_cb(*out_slider, peq_slider_touch_cb, LV_EVENT_PRESS_LOST, (void *) (intptr_t) loupe_id);
}

void shelf_fx_ui_build_peq(lv_obj_t * parent)
{
    shelf_fx_ui_reset();
    if (!g_shelf_styles.initialized) shelf_theme_init();
    load_cfg();
    fx_bubble_init();
    g_peq_sel = 0;

    /* 1. Master PEQ Switch Card */
    lv_obj_t * top = shelf_ui_box(parent, SHELF_MARGIN_X, 4, SHELF_CONTENT_W, 60);
    lv_obj_add_style(top, &g_shelf_styles.card_md, 0);
    lv_obj_add_style(top, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_flag(top, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(top, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(top, peq_toggle_cb, LV_EVENT_SHORT_CLICKED, NULL);

    lv_obj_t * badge = shelf_ui_box(top, 14, 12, 36, 36);
    lv_obj_set_style_bg_color(badge, lv_color_hex(SHELF_COL_CAT_AUDIO_BG), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(badge, 10, 0);
    lv_obj_clear_flag(badge, LV_OBJ_FLAG_CLICKABLE);
    shelf_ui_icon(badge, "tune", 7, 7, 22, SHELF_COL_CAT_AUDIO_FG);

    lv_obj_t * tl = shelf_ui_label(top, "参数均衡 PEQ", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(tl, 62, 9);

    g_peq_toggle_sub = shelf_ui_label(top, "", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(g_peq_toggle_sub, 62, 35);

    shelf_ui_switch_create(&g_peq_switch, top, SHELF_CONTENT_W - 56 - 12, 6,
                           g_cfg.peq_enabled, SHELF_COL_PRIMARY, peq_toggle_cb, NULL);

    /* 2. Live Frequency-Response Curve Preview Card (440x112) */
    build_peq_curve_card(parent, 72);

    /* 3. 10 Band Selector Pills (2 rows x 5 cols, 44px tall) */
    for (int i = 0; i < SHELF_PEQ_BANDS; i++) {
        int col = i % 5;
        int row = i / 5;
        lv_obj_t * b = shelf_ui_box(parent, SHELF_MARGIN_X + col * 89, 192 + row * 50, 84, 44);
        lv_obj_add_style(b, &g_shelf_styles.card_sm, 0);
        lv_obj_set_style_radius(b, 14, 0);
        lv_obj_add_style(b, &g_shelf_styles.pressed_tonal, LV_STATE_PRESSED);
        lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(b, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_event_cb(b, peq_band_cb, LV_EVENT_SHORT_CLICKED, (void *) (intptr_t) i);

        char num[8];
        snprintf(num, sizeof(num), "%d", i + 1);
        lv_obj_t * l = shelf_ui_label(b, num, SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
        lv_obj_center(l);

        lv_obj_t * dot = shelf_ui_box(b, 71, 6, 6, 6);
        lv_obj_set_style_bg_color(dot, lv_color_hex(SHELF_COL_PRIMARY), 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(dot, 3, 0);
        lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(dot, LV_OBJ_FLAG_HIDDEN);

        g_peq_band_btns[i] = b;
        g_peq_band_lbls[i] = l;
        g_peq_band_dots[i] = dot;
    }

    /* 4. Band Parameter Editor Card (bottom at y=614 -> screen y=734, clears y=754 cleanly) */
    lv_obj_t * card = shelf_ui_card_create(parent, SHELF_MARGIN_X, 294, SHELF_CONTENT_W, 320);

    g_peq_band_title = shelf_ui_label(card, "频段 1 · 低架", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(g_peq_band_title, 18, 14);

    /* Visible filter-type chips: 峰值 / 低架 / 高架 (44px tall) */
    static const char * const type_names[3] = {"峰值", "低架", "高架"};
    for (int t = 0; t < 3; t++) {
        g_peq_type_chips[t] = shelf_ui_chip(card, 18 + t * 137, 46, 130, 44,
                                            type_names[t], g_cfg.peq[0].type == t,
                                            peq_type_chip_cb, (void *) (intptr_t) t);
    }

    shelf_ui_divider(card, 18, 100, SHELF_CONTENT_W - 36, false);

    const shelf_peq_band_t * b0 = &g_cfg.peq[0];
    char buf[32];
    if (b0->freq_hz >= 1000) snprintf(buf, sizeof(buf), "%.2f kHz", (double) b0->freq_hz / 1000.0);
    else snprintf(buf, sizeof(buf), "%d Hz", b0->freq_hz);
    build_peq_slider_row(card, 112, "频率", SHELF_SLIDER_PRECISION,
                         0, 1000, freq_to_slider(b0->freq_hz), buf, 0,
                         peq_freq_cb, peq_freq_reset_cb,
                         &g_peq_freq_slider, &g_peq_freq_pill, &g_peq_freq_value);

    snprintf(buf, sizeof(buf), "%+.1f dB", (double) b0->gain_db);
    build_peq_slider_row(card, 178, "增益", SHELF_SLIDER_BIPOLAR,
                         -120, 120, (int) lroundf(b0->gain_db * 10.0f), buf, 1,
                         peq_gain_cb, peq_gain_reset_cb,
                         &g_peq_gain_slider, &g_peq_gain_pill, &g_peq_gain_value);

    snprintf(buf, sizeof(buf), "Q %.2f", (double) b0->q);
    build_peq_slider_row(card, 244, "Q 值", SHELF_SLIDER_PRECISION,
                         20, 600, (int) lroundf(b0->q * 100.0f), buf, 2,
                         peq_q_cb, peq_q_reset_cb,
                         &g_peq_q_slider, &g_peq_q_pill, &g_peq_q_value);

    /* 5. Preamp Card */
    snprintf(buf, sizeof(buf), "%+.1f dB", (double) g_cfg.peq_preamp_db);
    lv_obj_t * pre = shelf_ui_card_create(parent, SHELF_MARGIN_X, 626, SHELF_CONTENT_W, 84);
    build_peq_slider_row(pre, 16, "前级增益 Preamp", SHELF_SLIDER_BIPOLAR,
                         -120, 120, (int) lroundf(g_cfg.peq_preamp_db * 10.0f), buf, 3,
                         peq_preamp_cb, peq_preamp_reset_cb,
                         &g_peq_preamp_slider, &g_peq_preamp_pill, &g_peq_preamp_value);

    /* 6. Reset Button */
    shelf_ui_button(parent, 140, 724, 200, SHELF_TOUCH_MIN,
                    SHELF_BTN_SECONDARY, "refresh", "恢复默认 PEQ",
                    peq_reset_cb, NULL);
    shelf_ui_box(parent, 0, 784, 1, 24);

    peq_update_toggle(false);
    peq_update_band_ui(false);
}

/* ======================================================== MSEB Page */

static void mseb_update_row_val(int idx)
{
    if (idx < 0 || idx >= SHELF_MSEB_CONTROLS) return;
    int v = g_cfg.mseb[idx];
    char buf[16];
    if (v > 0) snprintf(buf, sizeof(buf), "+%d", v);
    else snprintf(buf, sizeof(buf), "%d", v);
    update_value_pill(g_mseb_val_pills[idx], g_mseb_values[idx], buf, g_cfg.mseb_enabled && v != 0);
}

static void mseb_update_toggle(bool animate)
{
    shelf_ui_switch_set(&g_mseb_switch, g_cfg.mseb_enabled, animate);
    if (g_mseb_toggle_sub) {
        lv_label_set_text(g_mseb_toggle_sub,
                          g_cfg.mseb_enabled ? "10 项音色引擎 · 已启用" : "当前未启用 · 开启开关以调节");
        lv_obj_set_style_text_color(g_mseb_toggle_sub,
                                    lv_color_hex(g_cfg.mseb_enabled ? SHELF_COL_PRIMARY
                                                                    : SHELF_COL_ON_SURFACE_MUTED), 0);
    }
    uint32_t acc = g_cfg.mseb_enabled ? SHELF_COL_PRIMARY : SHELF_COL_OUTLINE;
    for (int i = 0; i < SHELF_MSEB_CONTROLS; i++) {
        if (g_mseb_sliders[i]) {
            lv_obj_set_style_bg_color(g_mseb_sliders[i], lv_color_hex(acc), LV_PART_INDICATOR);
            lv_obj_set_style_border_color(g_mseb_sliders[i], lv_color_hex(acc), LV_PART_KNOB);
            shelf_ui_set_disabled(g_mseb_sliders[i], !g_cfg.mseb_enabled);
        }
        if (g_mseb_val_pills[i]) {
            shelf_ui_set_disabled(g_mseb_val_pills[i], !g_cfg.mseb_enabled);
        }
        mseb_update_row_val(i);
    }
}

static void mseb_ensure_active(void)
{
    bool changed = false;
    if (!g_cfg.mseb_enabled) {
        g_cfg.mseb_enabled = true;
        shelf_audioc_command("mseb on");
        changed = true;
    }
    if (g_cfg.tone_mode != SHELF_TONE_MSEB) {
        g_cfg.tone_mode = SHELF_TONE_MSEB;
        shelf_audioc_command("tone mode mseb");
    }
    if (changed) mseb_update_toggle(true);
}

static void mseb_toggle_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    g_cfg.mseb_enabled = !g_cfg.mseb_enabled;
    if (g_cfg.mseb_enabled) {
        g_cfg.tone_mode = SHELF_TONE_MSEB;
        shelf_audioc_command("tone mode mseb");
        shelf_audioc_command("mseb on");
    } else {
        shelf_audioc_command("mseb off");
    }
    mseb_update_toggle(true);
}

static void mseb_show_loupe(int idx)
{
    if (idx < 0 || idx >= SHELF_MSEB_CONTROLS || !g_mseb_sliders[idx]) return;
    int v = (int) lv_slider_get_value(g_mseb_sliders[idx]);
    char buf[32];
    if (v > 0) snprintf(buf, sizeof(buf), "%s +%d", mseb_right_poles[idx], v);
    else if (v < 0) snprintf(buf, sizeof(buf), "%s %d", mseb_left_poles[idx], v);
    else snprintf(buf, sizeof(buf), "中性 0");
    uint32_t bg = (v == 0) ? SHELF_COL_INK_PILL : SHELF_COL_PRIMARY;
    shelf_ui_drag_bubble_show_for_obj(&g_fx_bubble, g_mseb_sliders[idx], buf, mseb_names[idx], bg);
}

static void mseb_slider_touch_cb(lv_event_t * e)
{
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= SHELF_MSEB_CONTROLS || !g_mseb_sliders[idx]) return;
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) {
        if (code == LV_EVENT_PRESSED) shelf_anim_cancel(g_mseb_sliders[idx]);
        mseb_show_loupe(idx);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        shelf_ui_drag_bubble_hide(&g_fx_bubble, true);
    }
}

static void mseb_slider_cb(lv_event_t * e)
{
    if (g_syncing) return;
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= SHELF_MSEB_CONTROLS || !g_mseb_sliders[idx]) return;
    int raw = (int) lv_slider_get_value(g_mseb_sliders[idx]);
    int v = (int) shelf_ui_slider_snap_zero(raw, 3);
    if (v != raw) {
        g_syncing = true;
        lv_slider_set_value(g_mseb_sliders[idx], v, LV_ANIM_OFF);
        g_syncing = false;
    }
    g_cfg.mseb[idx] = v;
    shelf_audioc_command("mseb %d %d", idx, v);
    mseb_ensure_active();
    mseb_update_row_val(idx);
    mseb_show_loupe(idx);
}

static void mseb_val_reset_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= SHELF_MSEB_CONTROLS || !g_cfg.mseb_enabled) return;
    if (g_cfg.mseb[idx] == 0) return;
    g_cfg.mseb[idx] = 0;
    g_syncing = true;
    if (g_mseb_sliders[idx]) {
        shelf_anim_slider_to(g_mseb_sliders[idx], 0, 200, SHELF_CURVE_EASE_OUT);
    }
    g_syncing = false;
    shelf_audioc_command("mseb %d 0", idx);
    mseb_update_row_val(idx);
}

static void mseb_reset_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_audioc_command("mseb reset");
    load_cfg();
    g_syncing = true;
    for (int i = 0; i < SHELF_MSEB_CONTROLS; i++) {
        if (g_mseb_sliders[i]) {
            shelf_anim_slider_to(g_mseb_sliders[i], g_cfg.mseb[i], 200, SHELF_CURVE_EASE_OUT);
        }
    }
    g_syncing = false;
    mseb_update_toggle(true);
}

static int build_mseb_group(lv_obj_t * parent, int y, const char * heading,
                            int start_idx, int count)
{
    lv_obj_t * hl = shelf_ui_label(parent, heading, SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(hl, 26, y);
    y += 22;

    const int row_h = 80;
    lv_obj_t * card = shelf_ui_card_create(parent, SHELF_MARGIN_X, y, SHELF_CONTENT_W, count * row_h);

    for (int k = 0; k < count; k++) {
        int idx = start_idx + k;
        int ry = k * row_h;

        lv_obj_t * nl = shelf_ui_label(card, mseb_names[idx], SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
        lv_obj_set_pos(nl, 18, ry + 11);

        g_mseb_val_pills[idx] = make_value_pill(card, SHELF_CONTENT_W - 76, ry + 8, 58, 24,
                                                "0", false, &g_mseb_values[idx],
                                                mseb_val_reset_cb, (void *) (intptr_t) idx);

        /* Acoustic pole labels + center zero tick + bipolar slider */
        lv_obj_t * lp = shelf_ui_label(card, mseb_left_poles[idx], SHELF_FONT_CAPTION,
                                       SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(lp, 18, ry + 45);
        lv_obj_set_width(lp, 44);

        /* Subtle 2x14 center zero-reference tick behind slider */
        lv_obj_t * ztick = shelf_ui_box(card, 68 + 152 - 1, ry + 45, 2, 14);
        lv_obj_set_style_bg_color(ztick, lv_color_hex(SHELF_COL_OUTLINE), 0);
        lv_obj_set_style_bg_opa(ztick, LV_OPA_COVER, 0);
        lv_obj_clear_flag(ztick, LV_OBJ_FLAG_CLICKABLE);

        g_mseb_sliders[idx] = shelf_ui_slider(card, 68, ry + 36, 304, 32,
                                              SHELF_SLIDER_BIPOLAR, -100, 100,
                                              g_cfg.mseb[idx], SHELF_COL_PRIMARY,
                                              mseb_slider_cb, (void *) (intptr_t) idx);
        lv_obj_add_event_cb(g_mseb_sliders[idx], mseb_slider_touch_cb, LV_EVENT_PRESSED, (void *) (intptr_t) idx);
        lv_obj_add_event_cb(g_mseb_sliders[idx], mseb_slider_touch_cb, LV_EVENT_PRESSING, (void *) (intptr_t) idx);
        lv_obj_add_event_cb(g_mseb_sliders[idx], mseb_slider_touch_cb, LV_EVENT_RELEASED, (void *) (intptr_t) idx);
        lv_obj_add_event_cb(g_mseb_sliders[idx], mseb_slider_touch_cb, LV_EVENT_PRESS_LOST, (void *) (intptr_t) idx);

        lv_obj_t * rp = shelf_ui_label(card, mseb_right_poles[idx], SHELF_FONT_CAPTION,
                                       SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(rp, SHELF_CONTENT_W - 62, ry + 45);
        lv_obj_set_width(rp, 44);
        lv_obj_set_style_text_align(rp, LV_TEXT_ALIGN_RIGHT, 0);

        if (k < count - 1) {
            shelf_ui_divider(card, 18, ry + row_h - 1, SHELF_CONTENT_W - 36, false);
        }
    }

    return y + count * row_h + 16;
}

void shelf_fx_ui_build_mseb(lv_obj_t * parent)
{
    shelf_fx_ui_reset();
    if (!g_shelf_styles.initialized) shelf_theme_init();
    load_cfg();
    fx_bubble_init();

    /* 1. Master MSEB Switch Card */
    lv_obj_t * top = shelf_ui_box(parent, SHELF_MARGIN_X, 6, SHELF_CONTENT_W, 64);
    lv_obj_add_style(top, &g_shelf_styles.card_md, 0);
    lv_obj_add_style(top, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_flag(top, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(top, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(top, mseb_toggle_cb, LV_EVENT_SHORT_CLICKED, NULL);

    lv_obj_t * badge = shelf_ui_box(top, 14, 14, 36, 36);
    lv_obj_set_style_bg_color(badge, lv_color_hex(SHELF_COL_CAT_AUDIO_BG), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(badge, 10, 0);
    lv_obj_clear_flag(badge, LV_OBJ_FLAG_CLICKABLE);
    shelf_ui_icon(badge, "waves", 7, 7, 22, SHELF_COL_CAT_AUDIO_FG);

    lv_obj_t * tl = shelf_ui_label(top, "MSEB 音色调节", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(tl, 62, 11);

    g_mseb_toggle_sub = shelf_ui_label(top, "", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(g_mseb_toggle_sub, 62, 37);

    shelf_ui_switch_create(&g_mseb_switch, top, SHELF_CONTENT_W - 56 - 12, 8,
                           g_cfg.mseb_enabled, SHELF_COL_PRIMARY, mseb_toggle_cb, NULL);

    /* 2. Grouped Porcelain Cards with Bipolar Center-Zero Sliders */
    int y = 84;
    y = build_mseb_group(parent, y, "音色温度与低频", 0, 4);
    y = build_mseb_group(parent, y, "人声、高频与瞬态", 4, 6);

    /* 3. Reset Button */
    shelf_ui_button(parent, 140, y, 200, SHELF_TOUCH_MIN,
                    SHELF_BTN_SECONDARY, "refresh", "恢复中性",
                    mseb_reset_cb, NULL);
    shelf_ui_box(parent, 0, y + 60, 1, 24);

    mseb_update_toggle(false);
}

void shelf_fx_ui_reset(void)
{
    for (int i = 0; i < FX_COUNT; i++) {
        if (g_fx_slider[i] && lv_obj_is_valid(g_fx_slider[i])) shelf_anim_cancel(g_fx_slider[i]);
    }
    if (g_peq_freq_slider && lv_obj_is_valid(g_peq_freq_slider)) shelf_anim_cancel(g_peq_freq_slider);
    if (g_peq_gain_slider && lv_obj_is_valid(g_peq_gain_slider)) shelf_anim_cancel(g_peq_gain_slider);
    if (g_peq_q_slider && lv_obj_is_valid(g_peq_q_slider)) shelf_anim_cancel(g_peq_q_slider);
    if (g_peq_preamp_slider && lv_obj_is_valid(g_peq_preamp_slider)) shelf_anim_cancel(g_peq_preamp_slider);
    if (g_peq_sel_dot && lv_obj_is_valid(g_peq_sel_dot)) shelf_anim_cancel(g_peq_sel_dot);
    if (g_peq_sel_halo && lv_obj_is_valid(g_peq_sel_halo)) shelf_anim_cancel(g_peq_sel_halo);
    for (int i = 0; i < SHELF_MSEB_CONTROLS; i++) {
        if (g_mseb_sliders[i] && lv_obj_is_valid(g_mseb_sliders[i])) shelf_anim_cancel(g_mseb_sliders[i]);
    }
    if (g_fx_bubble.box && lv_obj_is_valid(g_fx_bubble.box)) {
        shelf_anim_cancel(g_fx_bubble.box);
        lv_obj_delete(g_fx_bubble.box);
    }
    memset(&g_fx_bubble, 0, sizeof(g_fx_bubble));

    memset(&g_fx_tone_tabs, 0, sizeof(g_fx_tone_tabs));
    memset(g_fx_switches, 0, sizeof(g_fx_switches));
    memset(g_fx_slider, 0, sizeof(g_fx_slider));
    memset(g_fx_val_pill, 0, sizeof(g_fx_val_pill));
    memset(g_fx_value, 0, sizeof(g_fx_value));
    memset(g_fx_angle_chips, 0, sizeof(g_fx_angle_chips));

    memset(&g_peq_switch, 0, sizeof(g_peq_switch));
    g_peq_toggle_sub = NULL;
    g_peq_curve_line = NULL;
    g_peq_sel_halo = NULL;
    g_peq_sel_dot = NULL;
    memset(g_peq_band_btns, 0, sizeof(g_peq_band_btns));
    memset(g_peq_band_lbls, 0, sizeof(g_peq_band_lbls));
    memset(g_peq_band_dots, 0, sizeof(g_peq_band_dots));
    g_peq_band_title = NULL;
    memset(g_peq_type_chips, 0, sizeof(g_peq_type_chips));
    g_peq_freq_slider = NULL;
    g_peq_freq_pill = NULL;
    g_peq_freq_value = NULL;
    g_peq_gain_slider = NULL;
    g_peq_gain_pill = NULL;
    g_peq_gain_value = NULL;
    g_peq_q_slider = NULL;
    g_peq_q_pill = NULL;
    g_peq_q_value = NULL;
    g_peq_preamp_slider = NULL;
    g_peq_preamp_pill = NULL;
    g_peq_preamp_value = NULL;

    memset(&g_mseb_switch, 0, sizeof(g_mseb_switch));
    g_mseb_toggle_sub = NULL;
    memset(g_mseb_sliders, 0, sizeof(g_mseb_sliders));
    memset(g_mseb_val_pills, 0, sizeof(g_mseb_val_pills));
    memset(g_mseb_values, 0, sizeof(g_mseb_values));
    g_syncing = false;
}
