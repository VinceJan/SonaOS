#define _GNU_SOURCE
#include "settings_internal.h"

#include "shelf_artist.h"
#include "shelf_audio.h"
#include "shelf_audioc.h"
#include "shelf_bt.h"
#include "shelf_eq_ui.h"
#include "shelf_fx_ui.h"
#include "shelf_music_style.h"
#include "shelf_wps.h"

#include <stdio.h>
#include <string.h>

static const char * const g_rgain_keys[] = {"off", "track", "album"};
static const char * const g_rgain_titles[] = {"关闭", "按单曲增益", "按专辑增益"};
static const char * const g_rgain_subs[] = {
    "不调整音量，保持文件原始电平",
    "使用每首曲目的 ReplayGain 音轨增益",
    "使用 ReplayGain 专辑增益（整张专辑电平一致）",
};
static const char * const g_output_keys[] = {"internal", "usb_dac", "bluetooth"};
static const char * const g_output_titles[] = {"内置音频", "外接 USB DAC", "蓝牙耳机"};
static const char * const g_output_icons[] = {"speaker", "usb", "bluetooth"};
static const int g_boot_vol_presets[5] = {0, 30, 40, 50, 60};

static const unsigned g_artist_pill_bits[10] = {
    SHELF_ARTIST_SEP_SEMICOLON, SHELF_ARTIST_SEP_SLASH, SHELF_ARTIST_SEP_AMPERSAND,
    SHELF_ARTIST_SEP_COMMA, SHELF_ARTIST_SEP_FEAT, SHELF_ARTIST_SEP_VS,
    SHELF_ARTIST_SEP_X, SHELF_ARTIST_SEP_PLUS, SHELF_ARTIST_SEP_WITH,
    SHELF_ARTIST_SEP_AND,
};
static const char * const g_artist_pill_labels[10] = {
    ";", "/", "&", ",", "feat.", "vs.", "x", "+", "with", "and",
};

static lv_obj_t * g_volume_slider;
static lv_obj_t * g_volume_value;
static lv_obj_t * g_max_vol_slider;
static lv_obj_t * g_max_vol_value;
static lv_obj_t * g_boot_vol_chips[5];
static lv_obj_t * g_rgain_rows[3];
static lv_obj_t * g_rgain_checks[3];
static shelf_switch_t g_play_autopause_sw;
static lv_obj_t * g_output_rows[3];
static lv_obj_t * g_output_checks[3];
static lv_obj_t * g_output_subs[3];
static shelf_switch_t g_artist_switches[2];
static lv_obj_t * g_artist_pills[10];
static lv_obj_t * g_style_rows[3];
static lv_obj_t * g_style_checks[3];
static lv_obj_t * g_wps_rows[SHELF_WPS_COUNT];
static lv_obj_t * g_wps_checks[SHELF_WPS_COUNT];
static int g_last_audio_sel = -2;

void settings_audio_reset(void)
{
    g_volume_slider = NULL;
    g_volume_value = NULL;
    g_max_vol_slider = NULL;
    g_max_vol_value = NULL;
    memset(g_boot_vol_chips, 0, sizeof(g_boot_vol_chips));
    memset(g_rgain_rows, 0, sizeof(g_rgain_rows));
    memset(g_rgain_checks, 0, sizeof(g_rgain_checks));
    memset(&g_play_autopause_sw, 0, sizeof(g_play_autopause_sw));
    memset(g_output_rows, 0, sizeof(g_output_rows));
    memset(g_output_checks, 0, sizeof(g_output_checks));
    memset(g_output_subs, 0, sizeof(g_output_subs));
    memset(g_artist_switches, 0, sizeof(g_artist_switches));
    memset(g_artist_pills, 0, sizeof(g_artist_pills));
    memset(g_style_rows, 0, sizeof(g_style_rows));
    memset(g_style_checks, 0, sizeof(g_style_checks));
    memset(g_wps_rows, 0, sizeof(g_wps_rows));
    memset(g_wps_checks, 0, sizeof(g_wps_checks));
    g_last_audio_sel = -2;
}

/* =================================================== Audio DSP Pages */

void settings_build_eq_page(void)
{
    settings_build_header("音效", "全局十段均衡器 · 单位 dB");
    shelf_eq_ui_build_panel(g_settings.root);
}

void settings_build_peq_page(void)
{
    settings_build_header("参数均衡", "10 段可调频率 / 增益 / Q 值");
    shelf_fx_ui_build_peq(settings_build_scroll());
}

void settings_build_mseb_page(void)
{
    settings_build_header("MSEB", "10 项音色调节 · 自动切换音色引擎");
    shelf_fx_ui_build_mseb(settings_build_scroll());
}

void settings_build_fx_page(void)
{
    settings_build_header("音质增强", "声场、低音、抗疲劳与淡入淡出");
    shelf_fx_ui_build_master(settings_build_scroll());
}

/* =================================================== Audio Output Page */

static void volume_changed_cb(lv_event_t * e)
{
    (void) e;
    if (!g_volume_slider || !g_volume_value) return;
    int v = (int) lv_slider_get_value(g_volume_slider);
    int cap = g_max_vol_slider ? (int) lv_slider_get_value(g_max_vol_slider) : 100;
    if (cap >= 50 && cap < 100 && v > cap) {
        v = cap;
        lv_slider_set_value(g_volume_slider, v, LV_ANIM_OFF);
    }
    char text[16];
    snprintf(text, sizeof(text), "%d%%", v);
    lv_label_set_text(g_volume_value, text);
    shelf_audioc_command("set_volume %d", v);
    shelf_svc_invalidate_states();
}

static void audio_output_refresh(void)
{
    shelf_audioc_state_t st;
    bool ok = shelf_svc_audio_state(&st, false);
    int sel = 0;
    if (ok) {
        if (strcmp(st.output, "usb_dac") == 0) sel = 1;
        else if (strcmp(st.output, "bluetooth") == 0) sel = 2;
        else sel = 0;
    }
    if (sel != g_last_audio_sel) {
        g_last_audio_sel = sel;
        for (int i = 0; i < 3; i++) {
            settings_set_radio_row_state(g_output_rows[i], g_output_checks[i], i == sel);
        }
    }
    if (g_output_subs[1]) {
        char text[80];
        if (!ok || !st.usb_dac)
            snprintf(text, sizeof(text), "未检测到 USB DAC");
        else if (st.usb_dac_name[0])
            snprintf(text, sizeof(text), "%s", st.usb_dac_name);
        else
            snprintf(text, sizeof(text), "已连接");
        settings_set_label_changed(g_output_subs[1], text);
    }
    if (g_output_subs[2]) {
        shelf_bt_state_t bt;
        shelf_bt_get_state(&bt);
        char text[96];
        if (bt.dac_mode)
            snprintf(text, sizeof(text), "蓝牙 DAC 接收模式中");
        else if (bt.audio_connected)
            snprintf(text, sizeof(text), "%s", bt.conn_name[0] ? bt.conn_name : bt.conn_mac);
        else
            snprintf(text, sizeof(text), "未连接蓝牙音频（先在蓝牙页配对）");
        settings_set_label_changed(g_output_subs[2], text);
    }
}

void settings_audio_tick(void)
{
    if (g_settings.page != PAGE_AUDIO) return;
    uint32_t now = lv_tick_get();
    if (now - g_settings.last_refresh < 500) return;
    g_settings.last_refresh = now;
    audio_output_refresh();
}

static void output_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx > 2) return;
    if (idx == 1) {
        shelf_audioc_state_t st;
        if (!shelf_svc_audio_state(&st, true) || !st.usb_dac) {
            shelf_svc_toast("未检测到 USB DAC");
            audio_output_refresh();
            return;
        }
    }
    if (idx == 2) {
        shelf_bt_state_t bt;
        shelf_bt_get_state(&bt);
        if (!bt.audio_connected || bt.dac_mode) {
            shelf_svc_toast(bt.dac_mode ? "请先关闭蓝牙 DAC 接收模式" : "请先连接蓝牙耳机");
            audio_output_refresh();
            return;
        }
    }
    shelf_audioc_command("set_output %s", g_output_keys[idx]);
    shelf_svc_invalidate_states();
    g_last_audio_sel = -2;
    audio_output_refresh();
}

static void max_vol_changed_cb(lv_event_t * e)
{
    (void) e;
    if (!g_max_vol_slider || !g_max_vol_value) return;
    int v = (int) lv_slider_get_value(g_max_vol_slider);
    char text[16];
    snprintf(text, sizeof(text), "%d%%", v);
    lv_label_set_text(g_max_vol_value, text);
    shelf_audioc_set_max_volume(v);
    shelf_svc_invalidate_states();
    if (g_volume_slider && lv_slider_get_value(g_volume_slider) > v) {
        lv_slider_set_value(g_volume_slider, v, LV_ANIM_OFF);
        if (g_volume_value) lv_label_set_text(g_volume_value, text);
    }
}

static void boot_vol_chip_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int limit = (int) (intptr_t) lv_event_get_user_data(e);
    shelf_audioc_set_boot_volume_limit(limit);
    shelf_svc_invalidate_states();
    for (int i = 0; i < 5; i++) {
        shelf_ui_chip_set_selected(g_boot_vol_chips[i], g_boot_vol_presets[i] == limit);
    }
}

void settings_build_audio_page(void)
{
    settings_build_header("音频输出", "系统音量、输出路由与听力保护");

    lv_obj_t * sc = settings_build_scroll();

    int volume = 60;
    int max_vol = 100;
    int boot_limit = 0;
    shelf_audioc_state_t state;
    if (shelf_svc_audio_state(&state, false)) {
        if (state.volume >= 0 && state.volume <= 100) volume = state.volume;
        if (state.max_volume >= 50 && state.max_volume <= 100) max_vol = state.max_volume;
        if (state.boot_vol_limit == 0 || (state.boot_vol_limit >= 20 && state.boot_vol_limit <= 80))
            boot_limit = state.boot_vol_limit;
    }

    /* Volume Card */
    lv_obj_t * vol_card = shelf_ui_card_group(sc, 6, 122);
    settings_make_cat_badge(vol_card, 16, 16, "volume_up",
                            SHELF_COL_CAT_AUDIO_BG, SHELF_COL_CAT_AUDIO_FG);

    lv_obj_t * vl = shelf_ui_label(vol_card, "系统音量", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(vl, 64, 14);
    lv_obj_t * vh = shelf_ui_label(vol_card, "内置 / USB DAC / 蓝牙音量独立记忆",
                                   SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(vh, 64, 38);

    char vtxt[16];
    snprintf(vtxt, sizeof(vtxt), "%d%%", volume);
    g_volume_value = shelf_ui_label(vol_card, vtxt, SHELF_FONT_BODY_LG, SHELF_COL_PRIMARY);
    lv_obj_set_pos(g_volume_value, 356, 22);
    lv_obj_set_width(g_volume_value, 66);
    lv_obj_set_style_text_align(g_volume_value, LV_TEXT_ALIGN_RIGHT, 0);

    g_volume_slider = shelf_ui_slider(vol_card, 18, 72, SHELF_CONTENT_W - 36, 36,
                                      SHELF_SLIDER_PRECISION, 0, 100, volume,
                                      SHELF_COL_PRIMARY, volume_changed_cb, NULL);

    /* Output Route Group */
    lv_obj_t * sec = shelf_ui_label(sc, "输出设备", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(sec, 26, 142);

    const int row_h = 78;
    lv_obj_t * card = shelf_ui_card_group(sc, 164, row_h * 3);
    for (int i = 0; i < 3; i++) {
        lv_obj_t * row = shelf_ui_box(card, 0, i * row_h, SHELF_CONTENT_W, row_h);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_style(row, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        lv_obj_add_event_cb(row, output_cb, LV_EVENT_SHORT_CLICKED, (void *) (intptr_t) i);
        g_output_rows[i] = row;

        uint32_t bg = (i == 0) ? SHELF_COL_CAT_AUDIO_BG : SHELF_COL_CAT_CONNECT_BG;
        uint32_t fg = (i == 0) ? SHELF_COL_CAT_AUDIO_FG : SHELF_COL_CAT_CONNECT_FG;
        settings_make_cat_badge(row, 16, (row_h - 36) / 2, g_output_icons[i], bg, fg);

        lv_obj_t * title = shelf_ui_label(row, g_output_titles[i], SHELF_FONT_BODY_LG,
                                          SHELF_COL_ON_SURFACE);
        lv_obj_set_pos(title, 66, 15);

        const char * sub_text = i == 0 ? "耳机 / 线路输出" :
                                i == 1 ? "未检测到 USB DAC" : "未连接蓝牙音频";
        lv_obj_t * sub = shelf_ui_label(row, sub_text, SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(sub, 66, 44);
        lv_obj_set_size(sub, 314, 18);
        lv_label_set_long_mode(sub, LV_LABEL_LONG_DOT);
        g_output_subs[i] = sub;

        g_output_checks[i] = settings_make_radio_check(row, SHELF_CONTENT_W - 40, (row_h - 22) / 2,
                                                       SHELF_COL_PRIMARY, false);
        if (i < 2) shelf_ui_divider(row, 66, row_h - 1, SHELF_CONTENT_W - 82, false);
    }

    lv_obj_t * out_hint = shelf_ui_label(sc, "内置 / USB DAC / 蓝牙音量独立记忆 · 切换输出不中断播放",
                                         SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(out_hint, 26, 408);
    lv_obj_set_width(out_hint, SHELF_CONTENT_W - 12);
    lv_label_set_long_mode(out_hint, LV_LABEL_LONG_WRAP);

    /* Volume Protection Card */
    lv_obj_t * psec = shelf_ui_label(sc, "听力保护", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(psec, 26, 442);

    lv_obj_t * pcard = shelf_ui_card_group(sc, 464, 246);

    lv_obj_t * ml = shelf_ui_label(pcard, "最大音量限制", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(ml, 18, 16);
    lv_obj_t * ms = shelf_ui_label(pcard, "限制各输出通道最高音量（50%–100%）",
                                   SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(ms, 18, 42);

    char mtxt[16];
    snprintf(mtxt, sizeof(mtxt), "%d%%", max_vol);
    g_max_vol_value = shelf_ui_label(pcard, mtxt, SHELF_FONT_BODY_LG, SHELF_COL_PRIMARY);
    lv_obj_set_pos(g_max_vol_value, 356, 22);
    lv_obj_set_width(g_max_vol_value, 66);
    lv_obj_set_style_text_align(g_max_vol_value, LV_TEXT_ALIGN_RIGHT, 0);

    g_max_vol_slider = shelf_ui_slider(pcard, 18, 72, SHELF_CONTENT_W - 36, 36,
                                       SHELF_SLIDER_PRECISION, 50, 100, max_vol,
                                       SHELF_COL_PRIMARY, max_vol_changed_cb, NULL);

    shelf_ui_divider(pcard, 18, 120, SHELF_CONTENT_W - 36, false);

    lv_obj_t * btl = shelf_ui_label(pcard, "开机安全音量", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(btl, 18, 134);
    lv_obj_t * bts = shelf_ui_label(pcard, "开机时若上次音量过高则自动回落至安全值",
                                    SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(bts, 18, 160);

    static const char * const boot_lbls[5] = {"关闭", "30%", "40%", "50%", "60%"};
    for (int i = 0; i < 5; i++) {
        g_boot_vol_chips[i] = shelf_ui_chip(pcard, 14 + i * 83, 188, 79, 44,
                                            boot_lbls[i], boot_limit == g_boot_vol_presets[i],
                                            boot_vol_chip_cb,
                                            (void *) (intptr_t) g_boot_vol_presets[i]);
    }

    shelf_ui_box(sc, 0, 722, 1, 24);

    g_last_audio_sel = -2;
    audio_output_refresh();
}

/* =================================================== Playback (ReplayGain) */

static void rgain_apply_marks(int sel)
{
    for (int i = 0; i < 3; i++) {
        settings_set_radio_row_state(g_rgain_rows[i], g_rgain_checks[i], i == sel);
    }
}

static void rgain_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx > 2) return;
    shelf_audio_command("rgain %s", g_rgain_keys[idx]);
    shelf_svc_invalidate_states();
    rgain_apply_marks(idx);
}

static void play_autopause_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    bool next = !shelf_ui_switch_get(&g_play_autopause_sw);
    shelf_audioc_set_auto_pause(next);
    shelf_svc_invalidate_states();
    shelf_ui_switch_set(&g_play_autopause_sw, next, true);
}

static void play_rescan_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_audio_rescan();
    shelf_svc_invalidate_states();
    shelf_svc_toast("已开始后台重新扫描曲库");
}

void settings_build_play_page(void)
{
    settings_build_header("播放", "音量平衡、自动暂停与曲库扫描");

    lv_obj_t * sc = settings_build_scroll();

    lv_obj_t * desc = shelf_ui_label(sc, "ReplayGain · 按标签自动平衡不同曲目或专辑响度",
                                     SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(desc, 26, 6);

    int sel = 0;
    shelf_audio_state_t st;
    if (shelf_svc_music_state(&st, false)) {
        for (int i = 0; i < 3; i++)
            if (strcmp(st.rgain, g_rgain_keys[i]) == 0) sel = i;
    }

    const int row_h = 84;
    lv_obj_t * card = shelf_ui_card_group(sc, 30, row_h * 3);
    for (int i = 0; i < 3; i++) {
        lv_obj_t * row = shelf_ui_box(card, 0, i * row_h, SHELF_CONTENT_W, row_h);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_style(row, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        lv_obj_add_event_cb(row, rgain_cb, LV_EVENT_SHORT_CLICKED, (void *) (intptr_t) i);
        g_rgain_rows[i] = row;

        lv_obj_t * title = shelf_ui_label(row, g_rgain_titles[i], SHELF_FONT_BODY_LG,
                                          SHELF_COL_ON_SURFACE);
        lv_obj_set_pos(title, 20, 16);

        lv_obj_t * sub = shelf_ui_label(row, g_rgain_subs[i], SHELF_FONT_CAPTION,
                                        SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(sub, 20, 46);
        lv_obj_set_size(sub, 360, 20);
        lv_label_set_long_mode(sub, LV_LABEL_LONG_DOT);

        g_rgain_checks[i] = settings_make_radio_check(row, SHELF_CONTENT_W - 40, (row_h - 22) / 2,
                                                      SHELF_COL_PRIMARY, i == sel);
        settings_set_radio_row_state(row, g_rgain_checks[i], i == sel);
        if (i < 2) shelf_ui_divider(row, 20, row_h - 1, SHELF_CONTENT_W - 40, false);
    }

    /* Auto-Pause on Disconnect & Manual Library Rescan */
    lv_obj_t * psec = shelf_ui_label(sc, "播放保护与曲库", SHELF_FONT_CAPTION,
                                     SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(psec, 26, 298);

    bool auto_pause = true;
    shelf_audioc_state_t ast;
    if (shelf_svc_audio_state(&ast, false)) auto_pause = ast.auto_pause_disconnect;

    const int pr_h = 74;
    lv_obj_t * pcard = shelf_ui_card_group(sc, 322, pr_h * 2);

    lv_obj_t * ap_row = shelf_ui_box(pcard, 0, 0, SHELF_CONTENT_W, pr_h);
    lv_obj_add_flag(ap_row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(ap_row, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(ap_row, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_event_cb(ap_row, play_autopause_cb, LV_EVENT_SHORT_CLICKED, NULL);

    lv_obj_t * ap_t = shelf_ui_label(ap_row, "断开输出自动暂停", SHELF_FONT_BODY_LG,
                                     SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(ap_t, 20, 14);
    lv_obj_t * ap_s = shelf_ui_label(ap_row, "拔出耳机、USB DAC 或断开蓝牙时自动暂停播放",
                                     SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(ap_s, 20, 44);
    lv_obj_set_size(ap_s, 336, 18);
    lv_label_set_long_mode(ap_s, LV_LABEL_LONG_DOT);

    shelf_ui_switch_create(&g_play_autopause_sw, ap_row, SHELF_CONTENT_W - 56 - 14, (pr_h - 48) / 2,
                           auto_pause, SHELF_COL_PRIMARY, play_autopause_cb, NULL);
    shelf_ui_divider(ap_row, 20, pr_h - 1, SHELF_CONTENT_W - 40, false);

    lv_obj_t * rs_row = shelf_ui_box(pcard, 0, pr_h, SHELF_CONTENT_W, pr_h);
    lv_obj_add_flag(rs_row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(rs_row, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(rs_row, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_event_cb(rs_row, play_rescan_cb, LV_EVENT_SHORT_CLICKED, NULL);

    settings_make_cat_badge(rs_row, 16, (pr_h - 36) / 2, "refresh",
                            SHELF_COL_CAT_MUSIC_BG, SHELF_COL_CAT_MUSIC_FG);
    lv_obj_t * rs_t = shelf_ui_label(rs_row, "重新扫描曲库", SHELF_FONT_BODY_LG,
                                     SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(rs_t, 66, 14);
    lv_obj_t * rs_s = shelf_ui_label(rs_row, "刷新存储卡与外接存储新增曲目，不中断当前播放",
                                     SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(rs_s, 66, 44);
    lv_obj_set_size(rs_s, 324, 18);
    lv_label_set_long_mode(rs_s, LV_LABEL_LONG_DOT);
    shelf_ui_icon(rs_row, "chevron_right", SHELF_CONTENT_W - 34, (pr_h - 20) / 2, 20,
                  SHELF_COL_ON_SURFACE_MUTED);

    shelf_ui_box(sc, 0, 484, 1, 24);
}

/* =================================================== Artist Split Page */

static void artist_refresh(bool animate)
{
    bool on[2] = {
        shelf_artist_split_artists(),
        shelf_artist_split_album_artists(),
    };
    for (int i = 0; i < 2; i++) {
        shelf_ui_switch_set(&g_artist_switches[i], on[i], animate);
    }
    unsigned seps = shelf_artist_separators();
    for (int i = 0; i < 10; i++) {
        if (!g_artist_pills[i]) continue;
        bool sel = (seps & g_artist_pill_bits[i]) != 0;
        shelf_ui_chip_set_selected(g_artist_pills[i], sel);
    }
}

static void artist_toggle_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx == 0)
        shelf_artist_set_split_artists(!shelf_artist_split_artists());
    else if (idx == 1)
        shelf_artist_set_split_album_artists(!shelf_artist_split_album_artists());
    artist_refresh(true);
}

static void artist_pill_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    unsigned bit = (unsigned) (uintptr_t) lv_event_get_user_data(e);
    shelf_artist_set_separators(shelf_artist_separators() ^ bit);
    artist_refresh(true);
}

void settings_build_artist_page(void)
{
    settings_build_header("歌手", "多位歌手拆分与艺术家分组");

    lv_obj_t * desc = shelf_ui_label(g_settings.root,
                                     "按分隔符拆分多位歌手标签（如 A & B、A feat. B）",
                                     SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(desc, 26, 128);

    static const char * const titles[2] = {"拆分歌手", "拆分专辑艺术家"};
    static const char * const subs[2] = {
        "歌手页按拆分后的姓名归类",
        "艺术家页同样拆分专辑艺术家标签",
    };

    const int row_h = 74;
    lv_obj_t * card = shelf_ui_card_group(g_settings.root, 156, row_h * 2);
    for (int i = 0; i < 2; i++) {
        lv_obj_t * row = shelf_ui_box(card, 0, i * row_h, SHELF_CONTENT_W, row_h);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_style(row, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        lv_obj_add_event_cb(row, artist_toggle_cb, LV_EVENT_SHORT_CLICKED, (void *) (intptr_t) i);

        /* Title direct child of row (preserves settings-artist-toggle preview hook) */
        lv_obj_t * title = shelf_ui_label(row, titles[i], SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
        lv_obj_set_pos(title, 20, 14);

        lv_obj_t * sub = shelf_ui_label(row, subs[i], SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(sub, 20, 44);
        lv_obj_set_size(sub, 330, 18);
        lv_label_set_long_mode(sub, LV_LABEL_LONG_DOT);

        shelf_ui_switch_create(&g_artist_switches[i], row, SHELF_CONTENT_W - 56 - 14, (row_h - 48) / 2,
                               i == 0 ? shelf_artist_split_artists()
                                      : shelf_artist_split_album_artists(),
                               SHELF_COL_PRIMARY, artist_toggle_cb, (void *) (intptr_t) i);

        if (i == 0) shelf_ui_divider(row, 20, row_h - 1, SHELF_CONTENT_W - 40, false);
    }

    lv_obj_t * sep_card = shelf_ui_card_group(g_settings.root, 322, 166);
    lv_obj_t * sep_title = shelf_ui_label(sep_card, "分隔符", SHELF_FONT_BODY_LG,
                                          SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(sep_title, 18, 16);

    unsigned seps = shelf_artist_separators();
    for (int i = 0; i < 10; i++) {
        int col = i % 5;
        int row = i / 5;
        bool sel = (seps & g_artist_pill_bits[i]) != 0;
        g_artist_pills[i] = shelf_ui_chip(sep_card, 18 + col * 82, 52 + row * 52, 76, 44,
                                          g_artist_pill_labels[i], sel, artist_pill_cb,
                                          (void *) (uintptr_t) g_artist_pill_bits[i]);
    }

    lv_obj_t * hint = shelf_ui_label(g_settings.root,
                                     "全角符号自动识别；例外名单见卡根 artist_exceptions.txt（默认 AC/DC）",
                                     SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(hint, 26, 504);
    lv_obj_set_size(hint, SHELF_CONTENT_W - 12, 48);
    lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);

    artist_refresh(false);
}

/* =================================================== Music UI Style Page */

static void style_apply_marks(int sel)
{
    for (int i = 0; i < 3; i++) {
        settings_set_radio_row_state(g_style_rows[i], g_style_checks[i], i == sel);
    }
}

static void style_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= SHELF_MUSIC_STYLE_COUNT) return;
    shelf_music_style_set(idx);
    style_apply_marks(idx);
}

void settings_build_music_ui_page(void)
{
    settings_build_header("音乐界面", "选择音乐主界面外观");

    lv_obj_t * desc = shelf_ui_label(g_settings.root, "修改后重新进入音乐应用生效",
                                     SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(desc, 26, 128);

    static const char * const subs[3] = {
        "大标题随列表滚动收缩到顶部，留白舒展",
        "彩色推荐卡片与胶囊导航，层次分明",
        "简洁紧凑列表，快速浏览曲库",
    };
    int sel = shelf_music_style_get();
    const int row_h = 84;
    lv_obj_t * card = shelf_ui_card_group(g_settings.root, 156, row_h * SHELF_MUSIC_STYLE_COUNT);
    for (int i = 0; i < SHELF_MUSIC_STYLE_COUNT; i++) {
        lv_obj_t * row = shelf_ui_box(card, 0, i * row_h, SHELF_CONTENT_W, row_h);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_style(row, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        lv_obj_add_event_cb(row, style_cb, LV_EVENT_SHORT_CLICKED, (void *) (intptr_t) i);
        g_style_rows[i] = row;

        lv_obj_t * title = shelf_ui_label(row, shelf_music_style_title(i),
                                          SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
        lv_obj_set_pos(title, 20, 16);

        lv_obj_t * sub = shelf_ui_label(row, subs[i], SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(sub, 20, 46);
        lv_obj_set_size(sub, 360, 20);
        lv_label_set_long_mode(sub, LV_LABEL_LONG_DOT);

        g_style_checks[i] = settings_make_radio_check(row, SHELF_CONTENT_W - 40, (row_h - 22) / 2,
                                                      SHELF_COL_PRIMARY, i == sel);
        settings_set_radio_row_state(row, g_style_checks[i], i == sel);
        if (i < SHELF_MUSIC_STYLE_COUNT - 1) {
            shelf_ui_divider(row, 20, row_h - 1, SHELF_CONTENT_W - 40, false);
        }
    }
}

/* =================================================== WPS Layout Page */

static void wps_apply_marks(int sel)
{
    for (int i = 0; i < SHELF_WPS_COUNT; i++) {
        settings_set_radio_row_state(g_wps_rows[i], g_wps_checks[i], i == sel);
    }
}

static void wps_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= SHELF_WPS_COUNT) return;
    shelf_wps_set(idx);
    wps_apply_marks(idx);
}

void settings_build_wps_page(void)
{
    settings_build_header("播放界面", "选择正在播放 (WPS) 页面布局");

    lv_obj_t * desc = shelf_ui_label(g_settings.root,
                                     "每种布局均支持封面与歌词双模式，轻触封面切换歌词",
                                     SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(desc, 26, 128);
    lv_obj_set_width(desc, SHELF_CONTENT_W - 12);
    lv_label_set_long_mode(desc, LV_LABEL_LONG_WRAP);

    int sel = shelf_wps_get();
    const int row_h = 92;
    lv_obj_t * card = shelf_ui_card_group(g_settings.root, 160, row_h * SHELF_WPS_COUNT);
    for (int i = 0; i < SHELF_WPS_COUNT; i++) {
        lv_obj_t * row = shelf_ui_box(card, 0, i * row_h, SHELF_CONTENT_W, row_h);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_style(row, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        lv_obj_add_event_cb(row, wps_cb, LV_EVENT_SHORT_CLICKED, (void *) (intptr_t) i);
        g_wps_rows[i] = row;

        lv_obj_t * title = shelf_ui_label(row, shelf_wps_title(i), SHELF_FONT_BODY_LG,
                                          SHELF_COL_ON_SURFACE);
        lv_obj_set_pos(title, 20, 14);

        lv_obj_t * sub = shelf_ui_label(row, shelf_wps_subtitle(i), SHELF_FONT_CAPTION,
                                        SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(sub, 20, 44);
        lv_obj_set_size(sub, 360, 36);
        lv_label_set_long_mode(sub, LV_LABEL_LONG_WRAP);

        g_wps_checks[i] = settings_make_radio_check(row, SHELF_CONTENT_W - 40, (row_h - 22) / 2,
                                                    SHELF_COL_PRIMARY, i == sel);
        settings_set_radio_row_state(row, g_wps_checks[i], i == sel);
        if (i < SHELF_WPS_COUNT - 1) {
            shelf_ui_divider(row, 20, row_h - 1, SHELF_CONTENT_W - 40, false);
        }
    }
}
