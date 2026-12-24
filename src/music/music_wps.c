#define _GNU_SOURCE
#include "music/music_internal.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ----------------------------------------------------------- lyrics management */

void music_lyrics_clear(void)
{
    shelf_lyrics_free(&g_music.lyrics);
    g_music.lyrics_track_key[0] = '\0';
}

void music_lyrics_load_for(const char * track_path, const char * title)
{
    const char * key = (track_path && track_path[0]) ? track_path : "";
    if (strcmp(key, g_music.lyrics_track_key) == 0) return;
    shelf_lyrics_free(&g_music.lyrics);
    snprintf(g_music.lyrics_track_key, sizeof(g_music.lyrics_track_key), "%s", key);
    g_music.wps_last_lyr_active = -3;
    g_music.wps_last_lyr_count = -1;
    g_music.wps_last_lyr_stopped = -1;
    if (!key[0]) return;
    if (shelf_lyrics_load(key, title, &g_music.lyrics)) {
        shelf_log("music UI: lyrics %d lines from %s",
                  g_music.lyrics.count, g_music.lyrics.source);
    }
}

/* ----------------------------------------------------------- Audio Signal Path Telemetry */

static void format_sample_rate(unsigned int rate, char * out, size_t sz)
{
    if (rate == 0) {
        out[0] = '\0';
        return;
    }
    if (rate % 1000u == 0) {
        snprintf(out, sz, "%ukHz", rate / 1000u);
    } else {
        unsigned int khz = rate / 1000u;
        unsigned int dec = (rate % 1000u) / 100u;
        snprintf(out, sz, "%u.%ukHz", khz, dec);
    }
}

static void wps_build_telemetry_badge(const shelf_audio_track_t * t,
                                      const shelf_audioc_state_t * ac,
                                      const shelf_bt_state_t * bt,
                                      bool have_track,
                                      char * out, size_t sz, bool * out_hires)
{
    *out_hires = false;
    if (!have_track) {
        snprintf(out, sz, "未播放 · 音频链路");
        return;
    }

    char fmt[16] = "AUDIO";
    if (t && t->format[0]) {
        size_t i = 0;
        for (; t->format[i] && i < sizeof(fmt) - 1; i++)
            fmt[i] = (char) toupper((unsigned char) t->format[i]);
        fmt[i] = '\0';
    }

    char rate_s[24] = "";
    if (ac && ac->rate > 0) {
        format_sample_rate(ac->rate, rate_s, sizeof(rate_s));
        if (ac->rate >= 88200u) *out_hires = true;
    }

    const char * tail = "直通";
    if (bt && bt->transmit_active) {
        tail = "蓝牙";
    } else if (ac && strcmp(ac->output, "bluetooth") == 0) {
        tail = "蓝牙";
    } else if (ac && strcmp(ac->output, "usb_dac") == 0) {
        tail = "USB DAC";
    } else if (ac && ac->dsp_active) {
        if (strcmp(ac->tone_mode_name, "peq") == 0) tail = "PEQ";
        else if (strcmp(ac->tone_mode_name, "mseb") == 0) tail = "MSEB";
        else if (strcmp(ac->tone_mode_name, "graphic") == 0) tail = "GEQ";
        else tail = "DSP";
    }

    if (rate_s[0]) snprintf(out, sz, "%s · %s · %s", fmt, rate_s, tail);
    else snprintf(out, sz, "%s · %s", fmt, tail);
}

void music_signal_sheet_close(void)
{
    if (g_music.signal_sheet) {
        if (lv_obj_is_valid(g_music.signal_sheet)) lv_obj_delete(g_music.signal_sheet);
        g_music.signal_sheet = NULL;
    }
}

static void signal_sheet_close_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    music_signal_sheet_close();
}

static void signal_goto_eq_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    music_signal_sheet_close();
    shelf_svc_open_settings("eq");
}

static void signal_goto_audio_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    music_signal_sheet_close();
    shelf_svc_open_settings("audio");
}

static void signal_add_node(lv_obj_t * card, int y, const char * icon,
                            uint32_t badge_bg, uint32_t badge_fg,
                            const char * title, const char * tag,
                            uint32_t tag_bg, uint32_t tag_fg,
                            const char * detail)
{
    lv_obj_t * box = shelf_ui_box(card, SHELF_MARGIN_X, y, SHELF_CONTENT_W, 78);
    lv_obj_set_style_bg_color(box, lv_color_hex(SHELF_DARK_SURFACE), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(box, SHELF_RAD_MD, 0);
    lv_obj_set_style_border_width(box, 1, 0);
    lv_obj_set_style_border_color(box, lv_color_hex(SHELF_DARK_OUTLINE), 0);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t * ic_bg = shelf_ui_box(box, 14, 17, 44, 44);
    lv_obj_set_style_bg_color(ic_bg, lv_color_hex(badge_bg), 0);
    lv_obj_set_style_bg_opa(ic_bg, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(ic_bg, 22, 0);
    lv_obj_clear_flag(ic_bg, LV_OBJ_FLAG_CLICKABLE);
    shelf_ui_icon(ic_bg, icon, 11, 11, 22, badge_fg);

    lv_obj_t * tl = shelf_ui_label(box, title, SHELF_FONT_BODY_LG, SHELF_DARK_ON_SURFACE);
    lv_obj_set_pos(tl, 70, 14);

    if (tag && tag[0]) {
        lv_obj_t * pill = shelf_ui_badge(box, tag, tag_bg, tag_fg);
        lv_obj_align(pill, LV_ALIGN_TOP_RIGHT, -14, 14);
    }

    lv_obj_t * dl = shelf_ui_label(box, detail, SHELF_FONT_BODY, SHELF_DARK_ON_VARIANT);
    lv_label_set_long_mode(dl, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(dl, 70, 44);
    lv_obj_set_size(dl, 356, 20);
}

static void signal_sheet_open(void)
{
    if (!g_music.parent_page) return;
    music_signal_sheet_close();

    uint32_t dacc = music_dark_accent();
    uint32_t dacc_bg = shelf_color_mix_hex(dacc, SHELF_DARK_SURFACE_LOW, 24);
    uint32_t teal_fg = shelf_theme_accent_color(SHELF_THEME_ACCENT_TEAL, true);
    uint32_t teal_bg = shelf_color_mix_hex(teal_fg, SHELF_DARK_SURFACE_LOW, 22);

    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    bool have_st = shelf_svc_music_state(&st, false);
    bool have_track = have_st && st.state != SHELF_AUDIO_STOPPED && st.track >= 0;
    const shelf_audio_track_t * t = (have_track && g_music.tracks &&
                                     st.track < g_music.track_count)
                                    ? &g_music.tracks[st.track] : NULL;

    shelf_audioc_state_t ac;
    memset(&ac, 0, sizeof(ac));
    bool have_ac = shelf_svc_audio_state(&ac, false);

    shelf_bt_state_t bt;
    memset(&bt, 0, sizeof(bt));
    shelf_bt_get_state(&bt);

    lv_obj_t * card = NULL;
    g_music.signal_sheet = shelf_ui_bottom_sheet(g_music.parent_page, 480, true,
                                                 "音频链路", "实时数字信号处理路径",
                                                 signal_sheet_close_cb, &card);
    if (!g_music.signal_sheet || !card) return;
    lv_obj_move_foreground(g_music.signal_sheet);

    /* Node 1: Source */
    char src_detail[160];
    const char * src_tag = "待机";
    uint32_t src_tag_bg = SHELF_DARK_SURFACE_HIGH;
    uint32_t src_tag_fg = SHELF_DARK_ON_VARIANT;
    if (have_track) {
        char fmt[16] = "AUDIO";
        if (t && t->format[0]) {
            size_t i = 0;
            for (; t->format[i] && i < sizeof(fmt) - 1; i++)
                fmt[i] = (char) toupper((unsigned char) t->format[i]);
            fmt[i] = '\0';
        }
        char rate_s[24] = "44.1kHz";
        if (have_ac && ac.rate > 0) format_sample_rate(ac.rate, rate_s, sizeof(rate_s));

        const char * rg = "关闭";
        if (strcmp(st.rgain, "track") == 0) rg = "单曲";
        else if (strcmp(st.rgain, "album") == 0) rg = "专辑";

        snprintf(src_detail, sizeof(src_detail), "%s · %s · 回放增益 %s", fmt, rate_s, rg);

        if (have_ac && ac.rate >= 88200u) {
            src_tag = "Hi-Res";
            src_tag_bg = dacc_bg;
            src_tag_fg = dacc;
        } else if (strcmp(fmt, "FLAC") == 0 || strcmp(fmt, "WAV") == 0 ||
                   strcmp(fmt, "ALAC") == 0 || strcmp(fmt, "AIFF") == 0 ||
                   strcmp(fmt, "DSD") == 0) {
            src_tag = "无损";
            src_tag_bg = teal_bg;
            src_tag_fg = teal_fg;
        } else {
            src_tag = "本地";
        }
    } else {
        snprintf(src_detail, sizeof(src_detail), "当前未播放曲目");
    }

    signal_add_node(card, 98, "music_note",
                    have_track ? dacc_bg : SHELF_DARK_SURFACE_HIGH,
                    have_track ? dacc : SHELF_DARK_ON_VARIANT,
                    "音源", src_tag, src_tag_bg, src_tag_fg, src_detail);

    lv_obj_t * conn1 = shelf_ui_box(card, 55, 178, 2, 16);
    lv_obj_set_style_bg_color(conn1, lv_color_hex(have_track ? dacc : SHELF_DARK_OUTLINE), 0);
    lv_obj_set_style_bg_opa(conn1, LV_OPA_COVER, 0);

    /* Node 2: DSP */
    bool dsp_on = have_ac && ac.dsp_active;
    const char * tone_s = "直通 Bypass";
    if (have_ac) {
        if (strcmp(ac.tone_mode_name, "graphic") == 0) tone_s = "图形均衡 GEQ";
        else if (strcmp(ac.tone_mode_name, "peq") == 0) tone_s = "参数均衡 PEQ";
        else if (strcmp(ac.tone_mode_name, "mseb") == 0) tone_s = "MSEB 调音";
        else if (ac.eq_enabled) tone_s = "图形均衡 GEQ";
        else if (ac.peq_enabled) tone_s = "参数均衡 PEQ";
        else if (ac.mseb_enabled) tone_s = "MSEB 调音";
    }
    char fx_buf[96] = "";
    if (have_ac) {
        if (ac.crossfeed_enabled) strncat(fx_buf, "交叉馈送 ", sizeof(fx_buf) - strlen(fx_buf) - 1);
        if (ac.width_enabled && ac.width_pct != 100) strncat(fx_buf, "声场 ", sizeof(fx_buf) - strlen(fx_buf) - 1);
        if (ac.bass_enabled && ac.bass_level > 0) strncat(fx_buf, "低频 ", sizeof(fx_buf) - strlen(fx_buf) - 1);
        if (ac.haas_enabled && ac.haas_level > 0) strncat(fx_buf, "环绕 ", sizeof(fx_buf) - strlen(fx_buf) - 1);
        if (ac.anti_enabled && ac.anti_level > 0) strncat(fx_buf, "耐听 ", sizeof(fx_buf) - strlen(fx_buf) - 1);
    }
    char dsp_detail[160];
    if (fx_buf[0]) {
        size_t fl = strlen(fx_buf);
        if (fl > 0 && fx_buf[fl - 1] == ' ') fx_buf[fl - 1] = '\0';
        snprintf(dsp_detail, sizeof(dsp_detail), "%s · %s", tone_s, fx_buf);
    } else {
        snprintf(dsp_detail, sizeof(dsp_detail), "%s · 无附加音效", tone_s);
    }

    signal_add_node(card, 196, "graphic_eq",
                    dsp_on ? dacc_bg : teal_bg,
                    dsp_on ? dacc : teal_fg,
                    "DSP", dsp_on ? "处理中" : "直通",
                    dsp_on ? dacc_bg : teal_bg,
                    dsp_on ? dacc : teal_fg,
                    dsp_detail);

    lv_obj_t * conn2 = shelf_ui_box(card, 55, 276, 2, 16);
    lv_obj_set_style_bg_color(conn2, lv_color_hex(have_track ? dacc : SHELF_DARK_OUTLINE), 0);
    lv_obj_set_style_bg_opa(conn2, LV_OPA_COVER, 0);

    /* Node 3: Output */
    const char * out_icon = "headphones";
    char out_detail[160];
    if (bt.transmit_active || (have_ac && strcmp(ac.output, "bluetooth") == 0)) {
        out_icon = "bluetooth_connected";
        snprintf(out_detail, sizeof(out_detail), "蓝牙音频 · %s",
                 bt.conn_name[0] ? bt.conn_name : "已连接设备");
    } else if (have_ac && strcmp(ac.output, "usb_dac") == 0) {
        out_icon = "usb";
        snprintf(out_detail, sizeof(out_detail), "USB DAC · %s",
                 ac.usb_dac_name[0] ? ac.usb_dac_name : "外接解码器");
    } else if (have_ac && ac.headphone_plugged == 1) {
        out_icon = "headphones";
        snprintf(out_detail, sizeof(out_detail), "内置 DAC · 3.5mm 耳机输出");
    } else {
        out_icon = "speaker";
        snprintf(out_detail, sizeof(out_detail), "内置 DAC · 本机音频输出");
    }

    char vol_tag[32];
    if (have_ac && ac.muted) snprintf(vol_tag, sizeof(vol_tag), "静音");
    else if (have_ac) snprintf(vol_tag, sizeof(vol_tag), "音量 %d%%", ac.volume);
    else snprintf(vol_tag, sizeof(vol_tag), "就绪");

    signal_add_node(card, 294, out_icon,
                    SHELF_DARK_SURFACE_HIGH, SHELF_DARK_ON_SURFACE,
                    "输出", vol_tag, SHELF_DARK_SURFACE_HIGH, SHELF_DARK_ON_SURFACE,
                    out_detail);

    lv_obj_t * btn_eq = shelf_ui_button(card, 20, 394, 212, 48, SHELF_BTN_ICON_DARK,
                                        "graphic_eq", "音效设置", signal_goto_eq_cb, NULL);
    lv_obj_set_style_radius(btn_eq, SHELF_RAD_PILL, 0);

    lv_obj_t * btn_out = shelf_ui_button(card, 248, 394, 212, 48, SHELF_BTN_ICON_DARK,
                                         "headphones", "音频输出", signal_goto_audio_cb, NULL);
    lv_obj_set_style_radius(btn_out, SHELF_RAD_PILL, 0);
}

static void wps_signal_btn_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    signal_sheet_open();
}

/* ----------------------------------------------------------- Sleep Timer Bottom Sheet */

static const int k_sleep_presets[6] = { 0, -1, 15, 30, 45, 60 };
static const char * const k_sleep_labels[6] = {
    "关闭", "播完本曲", "15分", "30分", "45分", "60分"
};

static void sleep_style_dark_chip(lv_obj_t * chip, bool selected)
{
    if (!chip) return;
    uint32_t dacc = music_dark_accent();
    uint32_t dacc_bg = shelf_color_mix_hex(dacc, SHELF_DARK_SURFACE_LOW, 26);

    lv_obj_set_style_bg_color(chip,
        lv_color_hex(selected ? dacc_bg : SHELF_DARK_SURFACE), 0);
    lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(chip, 1, 0);
    lv_obj_set_style_border_color(chip,
        lv_color_hex(selected ? dacc : SHELF_DARK_OUTLINE), 0);
    lv_obj_set_style_radius(chip, 14, 0);
    lv_obj_t * lbl = lv_obj_get_child(chip, 0);
    if (lbl && lv_obj_check_type(lbl, &lv_label_class)) {
        lv_obj_set_style_text_color(lbl,
            lv_color_hex(selected ? dacc : SHELF_DARK_ON_SURFACE), 0);
    }
}

void music_sleep_sheet_close(void)
{
    if (g_music.sleep_sheet) {
        if (lv_obj_is_valid(g_music.sleep_sheet)) lv_obj_delete(g_music.sleep_sheet);
        g_music.sleep_sheet = NULL;
    }
    for (int i = 0; i < 6; i++) g_music.sleep_chips[i] = NULL;
    memset(&g_music.sleep_shutdown_sw, 0, sizeof(g_music.sleep_shutdown_sw));
}

static void sleep_sheet_close_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    music_sleep_sheet_close();
}

static void sleep_chip_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= 6) return;

    int val = k_sleep_presets[idx];
    bool sd = g_music.sleep_shutdown_pref;

    if (val == 0) {
        shelf_audio_sleep_off();
        shelf_svc_toast("已关闭睡眠定时");
    } else if (val < 0) {
        shelf_audio_sleep_track(sd);
        shelf_svc_toast(sd ? "播完本曲后自动关机" : "播完本曲后停止播放");
    } else {
        shelf_audio_sleep_timer(val, sd);
        char msg[64];
        snprintf(msg, sizeof(msg), "%d 分钟后%s", val, sd ? "自动关机" : "暂停播放");
        shelf_svc_toast(msg);
    }
    shelf_svc_invalidate_states();
    music_sleep_sheet_close();
    shelf_music_ui_update();
}

static void sleep_shutdown_toggle_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    g_music.sleep_shutdown_pref = !g_music.sleep_shutdown_pref;
    shelf_ui_switch_set(&g_music.sleep_shutdown_sw, g_music.sleep_shutdown_pref, true);

    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    if (shelf_svc_music_state(&st, false)) {
        if (strcmp(st.sleep_mode, "track") == 0) {
            shelf_audio_sleep_track(g_music.sleep_shutdown_pref);
            shelf_svc_invalidate_states();
        } else if (strcmp(st.sleep_mode, "timer") == 0 && st.sleep_rem > 0) {
            int mins = (st.sleep_rem + 59) / 60;
            if (mins < 1) mins = 1;
            shelf_audio_sleep_timer(mins, g_music.sleep_shutdown_pref);
            shelf_svc_invalidate_states();
        }
    }
}

static void sleep_sheet_open(void)
{
    if (!g_music.parent_page) return;
    music_sleep_sheet_close();

    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    bool have = shelf_svc_music_state(&st, false);
    int cur_sel = 0;
    if (have) {
        if (strcmp(st.sleep_mode, "track") == 0) {
            cur_sel = 1;
            g_music.sleep_shutdown_pref = st.sleep_shutdown;
        } else if (strcmp(st.sleep_mode, "timer") == 0 && st.sleep_rem > 0) {
            int mins = (st.sleep_rem + 59) / 60;
            if (mins <= 15) cur_sel = 2;
            else if (mins <= 30) cur_sel = 3;
            else if (mins <= 45) cur_sel = 4;
            else cur_sel = 5;
            g_music.sleep_shutdown_pref = st.sleep_shutdown;
        }
    }

    lv_obj_t * card = NULL;
    g_music.sleep_sheet = shelf_ui_bottom_sheet(g_music.parent_page, 340, true,
                                                "睡眠定时", "到点平滑淡出并停止播放",
                                                sleep_sheet_close_cb, &card);
    if (!g_music.sleep_sheet || !card) return;
    lv_obj_move_foreground(g_music.sleep_sheet);

    for (int i = 0; i < 6; i++) {
        int col = i % 3;
        int row = i / 3;
        int cx = 20 + col * 152;
        int cy = 102 + row * 58;
        lv_obj_t * chip = shelf_ui_box(card, cx, cy, 136, 46);
        lv_obj_add_flag(chip, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(chip, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_style(chip, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
        lv_obj_add_event_cb(chip, sleep_chip_cb, LV_EVENT_SHORT_CLICKED,
                            (void *) (intptr_t) i);

        lv_obj_t * lbl = shelf_ui_label(chip, k_sleep_labels[i], SHELF_FONT_BODY,
                                        SHELF_DARK_ON_SURFACE);
        lv_obj_center(lbl);
        sleep_style_dark_chip(chip, i == cur_sel);
        g_music.sleep_chips[i] = chip;
    }

    shelf_ui_divider(card, SHELF_MARGIN_X, 224, SHELF_CONTENT_W, true);

    lv_obj_t * sd_title = shelf_ui_label(card, "停播后自动关机",
                                         SHELF_FONT_BODY_LG, SHELF_DARK_ON_SURFACE);
    lv_obj_set_pos(sd_title, SHELF_MARGIN_X, 242);

    lv_obj_t * sd_sub = shelf_ui_label(card, "睡眠定时结束后关闭播放器电源",
                                       SHELF_FONT_BODY, SHELF_DARK_ON_VARIANT);
    lv_obj_set_pos(sd_sub, SHELF_MARGIN_X, 270);

    shelf_ui_switch_create(&g_music.sleep_shutdown_sw, card,
                           SHELF_W - SHELF_MARGIN_X - 56, 244,
                           g_music.sleep_shutdown_pref, music_dark_accent(),
                           sleep_shutdown_toggle_cb, NULL);
}

static void wps_sleep_btn_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    sleep_sheet_open();
}

/* ----------------------------------------------------------- WPS core & animations */

typedef struct {
    int sx, sy, sw, sh;
    int ex, ey, ew, eh;
} wps_rect_anim_t;

static wps_rect_anim_t s_wps_rect;
static int             s_wps_press_x;
static int             s_wps_press_y;
static int             s_wps_axis; /* 0=undecided, 1=hor(yield), 2=ver */
static bool            s_wps_dragging;
static int             s_wps_drag_dy;
static int             s_wps_last_drag_abs;

static void wps_cancel_timers(void)
{
    if (g_music.wps_tap_timer) {
        lv_timer_delete(g_music.wps_tap_timer);
        g_music.wps_tap_timer = NULL;
    }
    if (g_music.wps_like_timer) {
        lv_timer_delete(g_music.wps_like_timer);
        g_music.wps_like_timer = NULL;
    }
}

void music_wps_reset_runtime(void)
{
    wps_cancel_timers();
    if (g_music.wps_root && lv_obj_is_valid(g_music.wps_root))
        shelf_anim_cancel(g_music.wps_root);
    if (g_music.wps_cover && lv_obj_is_valid(g_music.wps_cover))
        shelf_anim_cancel(g_music.wps_cover);
    if (g_music.wps_like_badge && lv_obj_is_valid(g_music.wps_like_badge))
        shelf_anim_cancel(g_music.wps_like_badge);
    if (g_music.wps_lyrics_panel && lv_obj_is_valid(g_music.wps_lyrics_panel))
        shelf_anim_cancel(g_music.wps_lyrics_panel);
    s_wps_dragging = false;
    s_wps_axis = 0;
    s_wps_drag_dy = 0;
    s_wps_last_drag_abs = 0;
}

static void wps_cover_resize_inner(int w, int h)
{
    if (g_music.wps_cover_img) {
        lv_obj_set_pos(g_music.wps_cover_img, 0, 0);
        lv_obj_set_size(g_music.wps_cover_img, w, h);
        lv_image_set_scale(g_music.wps_cover_img, 256);
        lv_image_set_inner_align(g_music.wps_cover_img, LV_IMAGE_ALIGN_COVER);
    }
    music_vinyl_layout(&g_music.wps_vinyl, w, h);
}

static void wps_cover_anim_exec(void * var, int32_t v)
{
    lv_obj_t * obj = (lv_obj_t *) var;
    int x = s_wps_rect.sx + (s_wps_rect.ex - s_wps_rect.sx) * v / 1000;
    int y = s_wps_rect.sy + (s_wps_rect.ey - s_wps_rect.sy) * v / 1000;
    int w = s_wps_rect.sw + (s_wps_rect.ew - s_wps_rect.sw) * v / 1000;
    int h = s_wps_rect.sh + (s_wps_rect.eh - s_wps_rect.sh) * v / 1000;
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    wps_cover_resize_inner(w, h);
}

static void wps_cover_target(bool lyrics, int * x, int * y, int * w, int * h)
{
    if (lyrics) {
        *x = 368; *y = 92; *w = 84; *h = 84;
        return;
    }
    if (g_music.wps_layout == 1) {
        *x = 70; *y = 96; *w = 340; *h = 340;
    } else if (g_music.wps_layout == 2) {
        *x = 140; *y = 128; *w = 200; *h = 200;
    } else {
        *x = 90; *y = 104; *w = 300; *h = 300;
    }
}

static void wps_cover_move(int x, int y, int w, int h, bool animate)
{
    if (!g_music.wps_cover) return;
    lv_anim_delete(g_music.wps_cover, wps_cover_anim_exec);
    s_wps_rect.sx = lv_obj_get_x(g_music.wps_cover);
    s_wps_rect.sy = lv_obj_get_y(g_music.wps_cover);
    s_wps_rect.sw = lv_obj_get_width(g_music.wps_cover);
    s_wps_rect.sh = lv_obj_get_height(g_music.wps_cover);
    s_wps_rect.ex = x; s_wps_rect.ey = y;
    s_wps_rect.ew = w; s_wps_rect.eh = h;
    if (!animate) {
        lv_obj_set_pos(g_music.wps_cover, x, y);
        lv_obj_set_size(g_music.wps_cover, w, h);
        wps_cover_resize_inner(w, h);
        return;
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, g_music.wps_cover);
    lv_anim_set_values(&a, 0, 1000);
    lv_anim_set_duration(&a, SHELF_ANIM_SHEET_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, wps_cover_anim_exec);
    lv_anim_start(&a);
}

void music_wps_sync_cover(void)
{
    if (!g_music.wps_cover_img) return;
    if (g_music.cover_valid && g_music.cover_pixels && g_music.cover_track[0]) {
        lv_image_set_src(g_music.wps_cover_img, &g_music.cover_dsc);
        wps_cover_resize_inner(lv_obj_get_width(g_music.wps_cover),
                               lv_obj_get_height(g_music.wps_cover));
        lv_obj_clear_flag(g_music.wps_cover_img, LV_OBJ_FLAG_HIDDEN);
        if (g_music.wps_vinyl.root) lv_obj_add_flag(g_music.wps_vinyl.root, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(g_music.wps_cover_img, LV_OBJ_FLAG_HIDDEN);
        if (g_music.wps_vinyl.root) lv_obj_remove_flag(g_music.wps_vinyl.root, LV_OBJ_FLAG_HIDDEN);
    }
}

void music_wps_sync_marquee(void)
{
    if (!g_music.wps_title || !g_music.wps_artist) return;
    bool want = g_music.wps_open && shelf_power_screen_is_on();
    if (want == g_music.wps_marquee_on) return;
    g_music.wps_marquee_on = want;
    if (want) {
        uint32_t spd = lv_anim_speed_clamped(25, 300, 12000);
        lv_obj_set_style_anim_duration(g_music.wps_title, spd, LV_PART_MAIN);
        lv_label_set_long_mode(g_music.wps_title, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
        lv_obj_set_style_anim_duration(g_music.wps_artist, spd, LV_PART_MAIN);
        lv_label_set_long_mode(g_music.wps_artist, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
    } else {
        lv_label_set_long_mode(g_music.wps_title, LV_LABEL_LONG_MODE_DOTS);
        lv_label_set_long_mode(g_music.wps_artist, LV_LABEL_LONG_MODE_DOTS);
    }
}

void music_wps_optimistic_meta(const char * title, const char * artist)
{
    if (title && title[0] && g_music.wps_title) {
        lv_label_set_text(g_music.wps_title, title);
    }
    if (artist && artist[0] && g_music.wps_artist) {
        lv_label_set_text(g_music.wps_artist, artist);
    }
}

static void wps_apply_layout(bool animate)
{
    if (!g_music.wps_root) return;
    lv_obj_set_style_bg_color(g_music.wps_root, lv_color_hex(SHELF_DARK_CANVAS), 0);

    int x, y, w, h;
    wps_cover_target(g_music.wps_lyrics_mode, &x, &y, &w, &h);
    wps_cover_move(x, y, w, h, animate);

    if (g_music.wps_lyrics_mode) {
        lv_obj_set_pos(g_music.wps_title, 24, 102);
        lv_obj_set_size(g_music.wps_title, 326, 28);
        lv_obj_set_style_text_align(g_music.wps_title, LV_TEXT_ALIGN_LEFT, 0);
        music_set_font(g_music.wps_title, SHELF_FONT_BODY_LG);

        lv_obj_set_pos(g_music.wps_artist, 24, 134);
        lv_obj_set_size(g_music.wps_artist, 326, 20);
        lv_obj_set_style_text_align(g_music.wps_artist, LV_TEXT_ALIGN_LEFT, 0);

        if (g_music.wps_format_pill) lv_obj_add_flag(g_music.wps_format_pill, LV_OBJ_FLAG_HIDDEN);
    } else {
        int ty = (g_music.wps_layout == 1) ? 452 : (g_music.wps_layout == 2 ? 356 : 426);
        lv_obj_set_pos(g_music.wps_title, 28, ty);
        lv_obj_set_size(g_music.wps_title, 424, 38);
        lv_obj_set_style_text_align(g_music.wps_title, LV_TEXT_ALIGN_CENTER, 0);
        music_set_font(g_music.wps_title, SHELF_FONT_TITLE_LG);

        lv_obj_set_pos(g_music.wps_artist, 28, ty + 42);
        lv_obj_set_size(g_music.wps_artist, 424, 22);
        lv_obj_set_style_text_align(g_music.wps_artist, LV_TEXT_ALIGN_CENTER, 0);

        if (g_music.wps_format_pill) {
            lv_obj_remove_flag(g_music.wps_format_pill, LV_OBJ_FLAG_HIDDEN);
            lv_obj_align(g_music.wps_format_pill, LV_ALIGN_TOP_MID, 0, ty + 72);
        }
    }

    if (g_music.wps_lyrics_icon) {
        lv_obj_set_style_image_recolor(g_music.wps_lyrics_icon,
            lv_color_hex(g_music.wps_lyrics_mode ? music_dark_accent() : SHELF_DARK_ON_VARIANT), 0);
    }
}

static void wps_lyrics_hide_done(lv_anim_t * a)
{
    (void) a;
    if (!g_music.wps_lyrics_mode && g_music.wps_lyrics_panel)
        lv_obj_add_flag(g_music.wps_lyrics_panel, LV_OBJ_FLAG_HIDDEN);
}

void music_wps_set_lyrics_mode(bool lyrics, bool animate)
{
    if (!g_music.wps_root) return;
    g_music.wps_lyrics_mode = lyrics;
    shelf_ui_swipe_deck_reset(&g_music.wps_deck, false);

    if (g_music.wps_lyrics_panel) {
        if (lyrics) {
            lv_obj_remove_flag(g_music.wps_lyrics_panel, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(g_music.wps_cover);
            if (animate)
                shelf_anim_opa(g_music.wps_lyrics_panel, LV_OPA_TRANSP, LV_OPA_COVER,
                               SHELF_ANIM_TAB_MS, NULL);
            else
                lv_obj_set_style_opa(g_music.wps_lyrics_panel, LV_OPA_COVER, 0);
        } else {
            if (animate)
                shelf_anim_opa(g_music.wps_lyrics_panel, LV_OPA_COVER, LV_OPA_TRANSP,
                               SHELF_ANIM_MICRO_MS, wps_lyrics_hide_done);
            else {
                lv_obj_set_style_opa(g_music.wps_lyrics_panel, LV_OPA_COVER, 0);
                lv_obj_add_flag(g_music.wps_lyrics_panel, LV_OBJ_FLAG_HIDDEN);
            }
        }
    }
    wps_apply_layout(animate);
    if (g_music.wps_cover_img && !g_music.cover_valid)
        lv_obj_add_flag(g_music.wps_cover_img, LV_OBJ_FLAG_HIDDEN);
}

/* Double-tap cover -> favorite toggle + spring-pop heart/thumb badge */
static void wps_like_fade_done(lv_anim_t * a)
{
    (void) a;
    if (g_music.wps_like_badge && lv_obj_is_valid(g_music.wps_like_badge)) {
        lv_obj_add_flag(g_music.wps_like_badge, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_opa(g_music.wps_like_badge, LV_OPA_COVER, 0);
        lv_obj_set_style_translate_y(g_music.wps_like_badge, 0, 0);
    }
}

static void wps_like_hold_cb(lv_timer_t * t)
{
    (void) t;
    if (g_music.wps_like_timer) {
        lv_timer_delete(g_music.wps_like_timer);
        g_music.wps_like_timer = NULL;
    }
    if (g_music.wps_like_badge && lv_obj_is_valid(g_music.wps_like_badge)) {
        shelf_anim_opa(g_music.wps_like_badge, LV_OPA_COVER, LV_OPA_TRANSP,
                       180, wps_like_fade_done);
    }
}

static void wps_show_like_pop(bool liked)
{
    if (!g_music.wps_like_badge || !g_music.wps_like_badge_icon) return;
    uint32_t dacc = music_dark_accent();

    shelf_icon_set(g_music.wps_like_badge_icon, liked ? "thumb_up_fill" : "thumb_up");
    lv_obj_set_style_image_recolor(g_music.wps_like_badge_icon,
        lv_color_hex(liked ? dacc : SHELF_DARK_ON_VARIANT), 0);
    lv_obj_set_style_border_color(g_music.wps_like_badge,
        lv_color_hex(liked ? dacc : SHELF_DARK_OUTLINE), 0);

    shelf_anim_cancel(g_music.wps_like_badge);
    lv_obj_set_style_opa(g_music.wps_like_badge, LV_OPA_COVER, 0);
    lv_obj_remove_flag(g_music.wps_like_badge, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_music.wps_like_badge);
    shelf_anim_translate_y(g_music.wps_like_badge, 16, 0, 220, SHELF_CURVE_SPRING, NULL);

    if (g_music.wps_like_timer) lv_timer_delete(g_music.wps_like_timer);
    g_music.wps_like_timer = lv_timer_create(wps_like_hold_cb, 460, NULL);
}

static void wps_single_tap_cb(lv_timer_t * t)
{
    (void) t;
    if (g_music.wps_tap_timer) {
        lv_timer_delete(g_music.wps_tap_timer);
        g_music.wps_tap_timer = NULL;
    }
    if (g_music.wps_open) {
        music_wps_set_lyrics_mode(!g_music.wps_lyrics_mode, true);
    }
}

static void wps_cover_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (s_wps_last_drag_abs > 16 || shelf_ui_swipe_deck_consumed(&g_music.wps_deck))
        return;

    /* In lyrics mode, 1-tap returns immediately to cover mode */
    if (g_music.wps_lyrics_mode) {
        music_wps_set_lyrics_mode(false, true);
        return;
    }

    if (g_music.wps_tap_timer) {
        /* 2nd tap within 260ms -> toggle favorite artist + pop feedback badge */
        lv_timer_delete(g_music.wps_tap_timer);
        g_music.wps_tap_timer = NULL;

        if (g_music.tracks && g_music.highlight >= 0 &&
            g_music.highlight < g_music.track_count &&
            g_music.tracks[g_music.highlight].artist[0]) {
            char artist[SHELF_ARTIST_NAME_MAX];
            music_primary_artist_name(g_music.highlight, artist);
            bool liked = music_artist_favorite(artist, true);
            music_home_sync_like_icon(liked);
            music_home_build_rows();
            wps_show_like_pop(liked);
            char msg[128];
            snprintf(msg, sizeof(msg), liked ? "已收藏艺人 · %s" : "已取消收藏 · %s", artist);
            shelf_svc_toast(msg);
        }
    } else {
        g_music.wps_tap_timer = lv_timer_create(wps_single_tap_cb, 260, NULL);
    }
}

static void wps_lyrics_btn_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (g_music.wps_tap_timer) {
        lv_timer_delete(g_music.wps_tap_timer);
        g_music.wps_tap_timer = NULL;
    }
    music_wps_set_lyrics_mode(!g_music.wps_lyrics_mode, true);
}

static void wps_spring_reset_cb(lv_anim_t * a)
{
    (void) a;
    if (g_music.wps_root && lv_obj_is_valid(g_music.wps_root)) {
        lv_obj_set_style_radius(g_music.wps_root, 0, 0);
    }
    if (g_music.wps_scrim && lv_obj_is_valid(g_music.wps_scrim)) {
        lv_obj_set_style_bg_opa(g_music.wps_scrim, 200, 0);
    }
}

static void wps_press_cb(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        lv_indev_t * indev = lv_indev_active();
        if (!indev) return;
        lv_point_t p;
        lv_indev_get_point(indev, &p);
        s_wps_press_x = (int) p.x;
        s_wps_press_y = (int) p.y;
        s_wps_axis = 0;
        /* Ignore top-edge Control Center zone (y < 40) */
        s_wps_dragging = (s_wps_press_y >= 40);
        s_wps_drag_dy = 0;
        s_wps_last_drag_abs = 0;
        return;
    }
    if (!s_wps_dragging) return;
    if (shelf_ui_swipe_deck_is_active(&g_music.wps_deck)) {
        s_wps_axis = 1;
        return;
    }

    if (code == LV_EVENT_PRESSING) {
        lv_indev_t * indev = lv_indev_active();
        if (!indev) return;
        lv_point_t p;
        lv_indev_get_point(indev, &p);
        int dx = (int) p.x - s_wps_press_x;
        int dy = (int) p.y - s_wps_press_y;

        if (s_wps_axis == 0) {
            if (!shelf_motion_lock_axis(dx, dy, 12, &s_wps_axis)) return;
        }
        if (s_wps_axis != 2) return;

        s_wps_drag_dy = dy;
        int tx, ty, tw, th;
        if (!g_music.wps_lyrics_mode && dy < 0) {
            lv_obj_set_y(g_music.wps_root, 0);
            lv_obj_set_style_radius(g_music.wps_root, 0, 0);
            wps_cover_target(false, &tx, &ty, &tw, &th);
            int off = dy / 4;
            if (off < -42) off = -42;
            lv_obj_set_y(g_music.wps_cover, ty + off);
            if (g_music.wps_lyrics_panel && -dy > 30) {
                lv_obj_remove_flag(g_music.wps_lyrics_panel, LV_OBJ_FLAG_HIDDEN);
                lv_obj_set_style_opa(g_music.wps_lyrics_panel,
                    (lv_opa_t) (-dy * 2 > 220 ? 220 : -dy * 2), 0);
            }
        } else if (!g_music.wps_lyrics_mode && dy > 0) {
            int off = (dy * 85) / 100;
            if (off > 280) off = 280;
            lv_obj_set_y(g_music.wps_root, off);
            int rad = (dy * 28) / 80;
            if (rad > 28) rad = 28;
            lv_obj_set_style_radius(g_music.wps_root, rad, 0);
            if (g_music.wps_scrim) {
                int opa = 200 - (dy * 6) / 10;
                if (opa < 30) opa = 30;
                lv_obj_set_style_bg_opa(g_music.wps_scrim, (lv_opa_t) opa, 0);
            }
        } else if (g_music.wps_lyrics_mode && dy > 0) {
            wps_cover_target(true, &tx, &ty, &tw, &th);
            int off = dy / 5;
            if (off > 26) off = 26;
            lv_obj_set_pos(g_music.wps_cover, tx + off, ty);
        }
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        int dy = s_wps_drag_dy;
        int axis = s_wps_axis;
        s_wps_last_drag_abs = (axis == 2) ? (dy < 0 ? -dy : dy) : 0;
        s_wps_dragging = false;
        s_wps_axis = 0;
        s_wps_drag_dy = 0;
        if (axis != 2) return;

        if (!g_music.wps_lyrics_mode && dy >= 110) {
            music_wps_close();
        } else if (!g_music.wps_lyrics_mode && dy < -64) {
            lv_obj_set_y(g_music.wps_root, 0);
            lv_obj_set_style_radius(g_music.wps_root, 0, 0);
            music_wps_set_lyrics_mode(true, true);
        } else if (g_music.wps_lyrics_mode && dy > 64) {
            music_wps_set_lyrics_mode(false, true);
        } else {
            if (lv_obj_get_y(g_music.wps_root) != 0) {
                shelf_anim_spring_y(g_music.wps_root, 0, wps_spring_reset_cb);
            } else {
                wps_spring_reset_cb(NULL);
            }
            int x, y, w, h;
            wps_cover_target(g_music.wps_lyrics_mode, &x, &y, &w, &h);
            wps_cover_move(x, y, w, h, true);
            if (!g_music.wps_lyrics_mode && g_music.wps_lyrics_panel) {
                lv_obj_set_style_opa(g_music.wps_lyrics_panel, LV_OPA_COVER, 0);
                lv_obj_add_flag(g_music.wps_lyrics_panel, LV_OBJ_FLAG_HIDDEN);
            }
        }
    }
}

static void wps_close_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    music_wps_close();
}

/* ----------------------------------------------------------- WPS build */

void music_wps_build(void)
{
    if (g_music.wps_root) return;
    uint32_t dacc = music_dark_accent();
    uint32_t dacc_bg = shelf_color_mix_hex(dacc, SHELF_DARK_SURFACE_LOW, 26);

    g_music.wps_scrim = shelf_ui_box(g_music.parent_page, 0, 0, SHELF_W, SHELF_H);
    lv_obj_set_style_bg_color(g_music.wps_scrim, lv_color_hex(SHELF_DARK_CANVAS), 0);
    lv_obj_set_style_bg_opa(g_music.wps_scrim, 200, 0);
    lv_obj_clear_flag(g_music.wps_scrim, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(g_music.wps_scrim, LV_OBJ_FLAG_HIDDEN);

    g_music.wps_root = shelf_ui_page_create(g_music.parent_page, true);
    lv_obj_set_style_clip_corner(g_music.wps_root, true, 0);
    lv_obj_add_flag(g_music.wps_root, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_music.wps_root, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_music.wps_root, wps_press_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_music.wps_root, wps_press_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(g_music.wps_root, wps_press_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(g_music.wps_root, wps_press_cb, LV_EVENT_PRESS_LOST, NULL);

    /* Top bar: Back (44,52) | Centered "正在播放" | Sleep Timer | Queue (436,52) */
    g_music.wps_back_btn = shelf_ui_button(g_music.wps_root, 20, 28, 48, 48,
                                           SHELF_BTN_ICON_DARK, "expand_more", NULL,
                                           wps_close_cb, NULL);

    lv_obj_t * heading = shelf_ui_label(g_music.wps_root, "正在播放", SHELF_FONT_BODY,
                                        SHELF_DARK_ON_VARIANT);
    lv_obj_set_pos(heading, 140, 42);
    lv_obj_set_width(heading, 200);
    lv_obj_set_style_text_align(heading, LV_TEXT_ALIGN_CENTER, 0);

    g_music.wps_sleep_btn = shelf_ui_box(g_music.wps_root, 356, 28, 48, 48);
    lv_obj_add_flag(g_music.wps_sleep_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_music.wps_sleep_btn, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(g_music.wps_sleep_btn, &g_shelf_styles.btn_icon_dark, 0);
    lv_obj_add_style(g_music.wps_sleep_btn, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
    lv_obj_add_event_cb(g_music.wps_sleep_btn, wps_sleep_btn_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_music.wps_sleep_icon = shelf_ui_icon(g_music.wps_sleep_btn, "timer", 12, 12, 22,
                                           SHELF_DARK_ON_SURFACE);

    /* Preserves exact (436, 52) center for main_preview.c music-wps-queue */
    g_music.wps_queue_btn = shelf_ui_button(g_music.wps_root, 412, 28, 48, 48,
                                            SHELF_BTN_ICON_DARK, "queue_music", NULL,
                                            music_queue_open_cb, NULL);

    /* Album Cover: r=20 + crisp 1px rim + vector vinyl fallback + swipe-deck */
    g_music.wps_cover = shelf_ui_box(g_music.wps_root, 90, 104, 300, 300);
    lv_obj_add_flag(g_music.wps_cover, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_music.wps_cover, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_radius(g_music.wps_cover, SHELF_RAD_LG, 0);
    lv_obj_set_style_clip_corner(g_music.wps_cover, true, 0);
    lv_obj_set_style_border_width(g_music.wps_cover, 1, 0);
    lv_obj_set_style_border_color(g_music.wps_cover, lv_color_hex(SHELF_DARK_OUTLINE), 0);
    lv_obj_add_event_cb(g_music.wps_cover, wps_cover_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(g_music.wps_cover, wps_press_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_music.wps_cover, wps_press_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(g_music.wps_cover, wps_press_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(g_music.wps_cover, wps_press_cb, LV_EVENT_PRESS_LOST, NULL);

    music_vinyl_create(&g_music.wps_vinyl, g_music.wps_cover, 300);

    g_music.wps_cover_img = lv_image_create(g_music.wps_cover);
    lv_obj_set_pos(g_music.wps_cover_img, 0, 0);
    lv_obj_set_size(g_music.wps_cover_img, 300, 300);
    lv_obj_clear_flag(g_music.wps_cover_img, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(g_music.wps_cover_img, LV_OBJ_FLAG_HIDDEN);

    /* Attach Swipe-Deck to WPS Cover for frosted glass prev/next peek & Q-tan bounce */
    shelf_swipe_cfg_t wcfg;
    memset(&wcfg, 0, sizeof(wcfg));
    wcfg.host = g_music.wps_root;
    wcfg.card = g_music.wps_cover;
    wcfg.scroll_parent = NULL;
    wcfg.style = SHELF_SWIPE_STYLE_GLASS_DARK;
    wcfg.allow_left = true;
    wcfg.allow_right = true;
    wcfg.spring_in = true;
    wcfg.compact = false;
    wcfg.threshold_pct = 32;
    wcfg.on_peek = music_track_deck_peek_cb;
    wcfg.on_commit = music_track_deck_commit_cb;
    wcfg.user_data = (void *) (intptr_t) 3;
    shelf_ui_swipe_deck_attach(&g_music.wps_deck, &wcfg);

    /* Double-tap favorite spring-pop feedback badge centered over cover */
    g_music.wps_like_badge = shelf_ui_box(g_music.wps_root, (SHELF_W - 76) / 2, 216, 76, 76);
    lv_obj_clear_flag(g_music.wps_like_badge, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(g_music.wps_like_badge, 38, 0);
    lv_obj_set_style_bg_color(g_music.wps_like_badge, lv_color_hex(SHELF_DARK_SURFACE_LOW), 0);
    lv_obj_set_style_bg_opa(g_music.wps_like_badge, 240, 0);
    lv_obj_set_style_border_width(g_music.wps_like_badge, 2, 0);
    lv_obj_set_style_border_color(g_music.wps_like_badge, lv_color_hex(dacc), 0);
    lv_obj_add_flag(g_music.wps_like_badge, LV_OBJ_FLAG_HIDDEN);
    g_music.wps_like_badge_icon = shelf_ui_icon(g_music.wps_like_badge, "thumb_up_fill",
                                                20, 20, 36, dacc);

    g_music.wps_title = shelf_ui_label(g_music.wps_root, "未播放",
                                       SHELF_FONT_TITLE_LG, SHELF_DARK_ON_SURFACE);
    lv_label_set_long_mode(g_music.wps_title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(g_music.wps_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(g_music.wps_title, 28, 426);
    lv_obj_set_size(g_music.wps_title, 424, 38);

    g_music.wps_artist = shelf_ui_label(g_music.wps_root, "Shelf 音乐",
                                        SHELF_FONT_BODY, SHELF_DARK_ON_VARIANT);
    lv_label_set_long_mode(g_music.wps_artist, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(g_music.wps_artist, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(g_music.wps_artist, 28, 468);
    lv_obj_set_size(g_music.wps_artist, 424, 22);

    /* Tappable Live Dynamic Telemetry Pill */
    g_music.wps_format_pill = shelf_ui_box(g_music.wps_root, 0, 498, LV_SIZE_CONTENT, 26);
    lv_obj_add_flag(g_music.wps_format_pill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_music.wps_format_pill, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_ext_click_area(g_music.wps_format_pill, 10);
    lv_obj_set_style_bg_color(g_music.wps_format_pill, lv_color_hex(SHELF_DARK_SURFACE_LOW), 0);
    lv_obj_set_style_bg_opa(g_music.wps_format_pill, LV_OPA_COVER, 0);
    lv_obj_add_style(g_music.wps_format_pill, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
    lv_obj_set_style_border_width(g_music.wps_format_pill, 1, 0);
    lv_obj_set_style_border_color(g_music.wps_format_pill, lv_color_hex(SHELF_DARK_OUTLINE), 0);
    lv_obj_set_style_radius(g_music.wps_format_pill, SHELF_RAD_PILL, 0);
    lv_obj_set_style_pad_hor(g_music.wps_format_pill, 12, 0);
    lv_obj_set_style_pad_ver(g_music.wps_format_pill, 4, 0);
    lv_obj_set_flex_flow(g_music.wps_format_pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_music.wps_format_pill, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g_music.wps_format_pill, 6, 0);
    lv_obj_add_event_cb(g_music.wps_format_pill, wps_signal_btn_cb, LV_EVENT_SHORT_CLICKED, NULL);

    g_music.wps_format_dot = shelf_ui_box(g_music.wps_format_pill, 0, 0, 6, 6);
    lv_obj_clear_flag(g_music.wps_format_dot, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(g_music.wps_format_dot, 3, 0);
    lv_obj_set_style_bg_color(g_music.wps_format_dot, lv_color_hex(dacc), 0);
    lv_obj_set_style_bg_opa(g_music.wps_format_dot, LV_OPA_COVER, 0);
    lv_obj_add_flag(g_music.wps_format_dot, LV_OBJ_FLAG_HIDDEN);

    g_music.wps_format_lbl = shelf_ui_label(g_music.wps_format_pill, "未播放 · 音频链路",
                                            SHELF_FONT_CAPTION, SHELF_DARK_ON_VARIANT);
    lv_obj_clear_flag(g_music.wps_format_lbl, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(g_music.wps_format_pill, LV_ALIGN_TOP_MID, 0, 498);

    /* Synced Lyrics Panel */
    g_music.wps_lyrics_panel = shelf_ui_box(g_music.wps_root, 20, 192, 440, 344);
    lv_obj_add_style(g_music.wps_lyrics_panel, &g_shelf_styles.card_dark, 0);
    lv_obj_add_flag(g_music.wps_lyrics_panel, LV_OBJ_FLAG_HIDDEN);
    for (int i = 0; i < MUSIC_LYRIC_SLOTS; i++) {
        lv_obj_t * lbl = shelf_ui_label(g_music.wps_lyrics_panel, "", SHELF_FONT_BODY,
                                        SHELF_DARK_ON_MUTED);
        lv_label_set_long_mode(lbl, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(lbl, 16, 12 + i * 46);
        lv_obj_set_size(lbl, 408, 34);
        lv_obj_add_flag(lbl, LV_OBJ_FLAG_HIDDEN);
        g_music.wps_lyrics_labels[i] = lbl;
    }
    g_music.wps_lyrics_msg = shelf_ui_label(g_music.wps_lyrics_panel, "暂无歌词",
                                            SHELF_FONT_BODY, SHELF_DARK_ON_VARIANT);
    lv_obj_set_style_text_align(g_music.wps_lyrics_msg, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(g_music.wps_lyrics_msg, 24, 138);
    lv_obj_set_size(g_music.wps_lyrics_msg, 392, 68);

    /* Drag-Seekable Progress Scrubber + Floating Time Loupe */
    lv_obj_t * phit = shelf_ui_box(g_music.wps_root, 32, 548, MUSIC_WPS_PROG_W, 40);
    music_bind_scrubber(phit, true);

    g_music.wps_progress_track = shelf_ui_box(phit, 0, 18, MUSIC_WPS_PROG_W, 4);
    lv_obj_clear_flag(g_music.wps_progress_track, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_music.wps_progress_track,
                              lv_color_hex(SHELF_DARK_SURFACE_HIGH), 0);
    lv_obj_set_style_bg_opa(g_music.wps_progress_track, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_music.wps_progress_track, 2, 0);

    g_music.wps_progress_fill = shelf_ui_box(g_music.wps_progress_track, 0, 0, 0, 4);
    lv_obj_clear_flag(g_music.wps_progress_fill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_music.wps_progress_fill, lv_color_hex(dacc), 0);
    lv_obj_set_style_bg_opa(g_music.wps_progress_fill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_music.wps_progress_fill, 2, 0);

    g_music.wps_progress_knob = shelf_ui_box(phit, 0, 14, 12, 12);
    lv_obj_clear_flag(g_music.wps_progress_knob, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_music.wps_progress_knob,
                              lv_color_hex(SHELF_DARK_ON_SURFACE), 0);
    lv_obj_set_style_bg_opa(g_music.wps_progress_knob, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_music.wps_progress_knob, 6, 0);

    g_music.wps_elapsed = shelf_ui_label(g_music.wps_root, "--:--",
                                         SHELF_FONT_CAPTION, SHELF_DARK_ON_VARIANT);
    lv_obj_set_pos(g_music.wps_elapsed, 32, 592);

    g_music.wps_total = shelf_ui_label(g_music.wps_root, "--:--",
                                       SHELF_FONT_CAPTION, SHELF_DARK_ON_VARIANT);
    lv_obj_set_style_text_align(g_music.wps_total, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(g_music.wps_total, 368, 592);
    lv_obj_set_size(g_music.wps_total, 80, 18);

    /* Transport Cluster */
    lv_obj_t * mode_btn = shelf_ui_box(g_music.wps_root, 24, 640, 48, 48);
    lv_obj_add_flag(mode_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(mode_btn, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_radius(mode_btn, 24, 0);
    lv_obj_add_style(mode_btn, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
    lv_obj_add_event_cb(mode_btn, music_mode_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_music.wps_mode_icon = shelf_ui_icon(mode_btn, "repeat", 13, 13, 22, SHELF_DARK_ON_VARIANT);

    lv_obj_t * prev = shelf_ui_box(g_music.wps_root, 102, 634, 60, 60);
    lv_obj_add_flag(prev, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(prev, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(prev, &g_shelf_styles.btn_icon_dark, 0);
    lv_obj_add_style(prev, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
    lv_obj_set_style_radius(prev, 30, 0);
    shelf_ui_add_tactile(prev, SHELF_TACTILE_PULSE_DARK);
    lv_obj_add_event_cb(prev, music_prev_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    shelf_ui_icon(prev, "skip_previous_fill", 16, 16, 28, SHELF_DARK_ON_SURFACE);

    lv_obj_t * play = shelf_ui_box(g_music.wps_root, 202, 626, 76, 76);
    lv_obj_add_flag(play, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(play, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_bg_color(play, lv_color_hex(SHELF_DARK_ON_SURFACE), 0);
    lv_obj_set_style_bg_opa(play, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(play, lv_color_hex(SHELF_DARK_ON_VARIANT),
                              LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_radius(play, 38, 0);
    shelf_ui_add_tactile(play, SHELF_TACTILE_NUDGE);
    lv_obj_add_event_cb(play, music_play_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_music.wps_play_icon = shelf_ui_icon(play, "play_arrow_fill", 20, 20, 36, SHELF_DARK_CANVAS);

    lv_obj_t * next = shelf_ui_box(g_music.wps_root, 318, 634, 60, 60);
    lv_obj_add_flag(next, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(next, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(next, &g_shelf_styles.btn_icon_dark, 0);
    lv_obj_add_style(next, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
    lv_obj_set_style_radius(next, 30, 0);
    shelf_ui_add_tactile(next, SHELF_TACTILE_PULSE_DARK);
    lv_obj_add_event_cb(next, music_next_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    shelf_ui_icon(next, "skip_next_fill", 16, 16, 28, SHELF_DARK_ON_SURFACE);

    lv_obj_t * lyr_btn = shelf_ui_box(g_music.wps_root, 408, 640, 48, 48);
    lv_obj_add_flag(lyr_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(lyr_btn, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_radius(lyr_btn, 24, 0);
    lv_obj_add_style(lyr_btn, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
    lv_obj_add_event_cb(lyr_btn, wps_lyrics_btn_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_music.wps_lyrics_icon = shelf_ui_icon(lyr_btn, "lyrics", 13, 13, 22, SHELF_DARK_ON_VARIANT);

    /* Sleep-timer countdown pill below transport row */
    g_music.wps_sleep_pill = shelf_ui_box(g_music.wps_root, 0, 716, LV_SIZE_CONTENT, 26);
    lv_obj_add_flag(g_music.wps_sleep_pill, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(g_music.wps_sleep_pill, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_ext_click_area(g_music.wps_sleep_pill, 10);
    lv_obj_set_style_bg_color(g_music.wps_sleep_pill, lv_color_hex(dacc_bg), 0);
    lv_obj_set_style_bg_opa(g_music.wps_sleep_pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_music.wps_sleep_pill, 1, 0);
    lv_obj_set_style_border_color(g_music.wps_sleep_pill, lv_color_hex(dacc), 0);
    lv_obj_set_style_radius(g_music.wps_sleep_pill, SHELF_RAD_PILL, 0);
    lv_obj_set_style_pad_hor(g_music.wps_sleep_pill, 12, 0);
    lv_obj_set_style_pad_ver(g_music.wps_sleep_pill, 4, 0);
    lv_obj_set_flex_flow(g_music.wps_sleep_pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_music.wps_sleep_pill, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g_music.wps_sleep_pill, 6, 0);
    lv_obj_add_event_cb(g_music.wps_sleep_pill, wps_sleep_btn_cb, LV_EVENT_SHORT_CLICKED, NULL);

    g_music.wps_sleep_pill_icon = shelf_ui_icon(g_music.wps_sleep_pill, "timer", 0, 0, 14, dacc);
    g_music.wps_sleep_pill_lbl = shelf_ui_label(g_music.wps_sleep_pill, "",
                                                SHELF_FONT_CAPTION, dacc);
    lv_obj_align(g_music.wps_sleep_pill, LV_ALIGN_TOP_MID, 0, 716);

    /* Finger-safe floating time loupe for WPS scrubber */
    shelf_ui_drag_bubble_init(&g_music.wps_loupe, g_music.wps_root, SHELF_BUBBLE_VALUE, true);

    lv_obj_add_flag(g_music.wps_root, LV_OBJ_FLAG_HIDDEN);
    wps_apply_layout(false);
}

void music_wps_apply_theme(void)
{
    if (!g_music.wps_root) return;
    uint32_t dacc = music_dark_accent();
    uint32_t dacc_bg = shelf_color_mix_hex(dacc, SHELF_DARK_SURFACE_LOW, 26);

    if (g_music.wps_progress_fill)
        lv_obj_set_style_bg_color(g_music.wps_progress_fill, lv_color_hex(dacc), 0);
    if (g_music.wps_format_dot)
        lv_obj_set_style_bg_color(g_music.wps_format_dot, lv_color_hex(dacc), 0);
    if (g_music.wps_sleep_pill) {
        lv_obj_set_style_bg_color(g_music.wps_sleep_pill, lv_color_hex(dacc_bg), 0);
        lv_obj_set_style_border_color(g_music.wps_sleep_pill, lv_color_hex(dacc), 0);
    }
    if (g_music.wps_sleep_pill_icon)
        lv_obj_set_style_image_recolor(g_music.wps_sleep_pill_icon, lv_color_hex(dacc), 0);
    if (g_music.wps_sleep_pill_lbl)
        lv_obj_set_style_text_color(g_music.wps_sleep_pill_lbl, lv_color_hex(dacc), 0);
    if (g_music.wps_lyrics_icon) {
        lv_obj_set_style_image_recolor(g_music.wps_lyrics_icon,
            lv_color_hex(g_music.wps_lyrics_mode ? dacc : SHELF_DARK_ON_VARIANT), 0);
    }
    g_music.wps_last_mode[0] = '\0';
    g_music.wps_last_sleep_on = -1;
}

static void wps_reset_caches(void)
{
    g_music.wps_last_title[0] = '\0';
    g_music.wps_last_artist[0] = '\0';
    g_music.wps_last_badge[0] = '\0';
    g_music.wps_last_hires = -1;
    g_music.wps_last_cover_key[0] = '\0';
    g_music.wps_last_pw = -1;
    g_music.wps_last_pos_sec = (uint64_t) -1;
    g_music.wps_last_dur_sec = (uint64_t) -1;
    g_music.wps_last_playing = -1;
    g_music.wps_last_mode[0] = '\0';
    g_music.wps_last_lyr_active = -3;
    g_music.wps_last_lyr_count = -1;
    g_music.wps_last_lyr_stopped = -1;
    g_music.wps_last_sleep[0] = '\0';
    g_music.wps_last_sleep_on = -1;
}

static void wps_render_lyrics(const shelf_audio_state_t * st, bool have_track)
{
    if (!g_music.wps_lyrics_panel || !g_music.wps_lyrics_mode) return;
    int stopped = (!have_track || st->state == SHELF_AUDIO_STOPPED) ? 1 : 0;
    if (stopped || g_music.lyrics.count == 0) {
        if (g_music.wps_last_lyr_stopped == stopped && g_music.wps_last_lyr_count == 0) return;
        g_music.wps_last_lyr_stopped = stopped;
        g_music.wps_last_lyr_count = 0;
        g_music.wps_last_lyr_active = -3;
        for (int i = 0; i < MUSIC_LYRIC_SLOTS; i++) {
            if (g_music.wps_lyrics_labels[i])
                lv_obj_add_flag(g_music.wps_lyrics_labels[i], LV_OBJ_FLAG_HIDDEN);
        }
        if (g_music.wps_lyrics_msg) {
            lv_label_set_text(g_music.wps_lyrics_msg,
                              stopped ? "暂无播放歌曲" : "暂无歌词\n把同名 .lrc 放到歌曲目录");
            lv_obj_clear_flag(g_music.wps_lyrics_msg, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }

    int active = g_music.lyrics.synced ? shelf_lyrics_line_at(&g_music.lyrics, st->position_ms) : -1;
    if (g_music.wps_last_lyr_stopped == 0 && g_music.wps_last_lyr_count == g_music.lyrics.count &&
        g_music.wps_last_lyr_active == active) {
        return;
    }
    g_music.wps_last_lyr_stopped = 0;
    g_music.wps_last_lyr_count = g_music.lyrics.count;
    g_music.wps_last_lyr_active = active;

    if (g_music.wps_lyrics_msg) lv_obj_add_flag(g_music.wps_lyrics_msg, LV_OBJ_FLAG_HIDDEN);

    int start = g_music.lyrics.count > MUSIC_LYRIC_SLOTS
                ? (active >= 0 ? active - MUSIC_LYRIC_CENTER : 0) : 0;
    if (start < 0) start = 0;
    int max_start = g_music.lyrics.count - MUSIC_LYRIC_SLOTS;
    if (max_start < 0) max_start = 0;
    if (start > max_start) start = max_start;

    for (int i = 0; i < MUSIC_LYRIC_SLOTS; i++) {
        lv_obj_t * lbl = g_music.wps_lyrics_labels[i];
        if (!lbl) continue;
        int idx = start + i;
        if (idx < 0 || idx >= g_music.lyrics.count) {
            lv_obj_add_flag(lbl, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(lbl, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(lbl, g_music.lyrics.lines[idx].text);
        bool cur = (idx == active);
        music_set_font(lbl, cur ? SHELF_FONT_TITLE_MD : SHELF_FONT_BODY);
        lv_obj_set_style_text_color(lbl,
            lv_color_hex(cur ? SHELF_DARK_ON_SURFACE : SHELF_DARK_ON_MUTED), 0);
        lv_obj_set_style_text_opa(lbl, cur ? LV_OPA_COVER : 190, 0);
    }
}

void music_wps_update(const shelf_audio_state_t * st, bool have_track)
{
    if (!g_music.wps_root) return;
    music_wps_sync_marquee();
    uint32_t dacc = music_dark_accent();

    const char * title = (have_track && st->title[0]) ? st->title : "未播放";
    if (strcmp(g_music.wps_last_title, title) != 0) {
        snprintf(g_music.wps_last_title, sizeof(g_music.wps_last_title), "%s", title);
        lv_label_set_text(g_music.wps_title, title);
        music_vinyl_set_theme(&g_music.wps_vinyl, have_track, title);
    }

    const shelf_audio_track_t * track_meta = NULL;
    char artist[256] = "Shelf 音乐";
    if (have_track && st->track >= 0 && st->track < g_music.track_count && g_music.tracks) {
        track_meta = &g_music.tracks[st->track];
        snprintf(artist, sizeof(artist), "%s · %s",
                 music_track_artist_name(track_meta),
                 music_track_album_name(track_meta));
    } else if (have_track && st->artist[0]) {
        snprintf(artist, sizeof(artist), "%s", st->artist);
    }
    if (strcmp(g_music.wps_last_artist, artist) != 0) {
        snprintf(g_music.wps_last_artist, sizeof(g_music.wps_last_artist), "%s", artist);
        lv_label_set_text(g_music.wps_artist, artist);
    }

    /* Live dynamic telemetry badge via cached services bus */
    shelf_audioc_state_t ac;
    memset(&ac, 0, sizeof(ac));
    bool have_ac = shelf_svc_audio_state(&ac, false);
    shelf_bt_state_t bt;
    memset(&bt, 0, sizeof(bt));
    shelf_bt_get_state(&bt);

    char badge[96];
    bool is_hires = false;
    wps_build_telemetry_badge(track_meta, have_ac ? &ac : NULL, &bt, have_track,
                              badge, sizeof(badge), &is_hires);
    if (g_music.wps_format_lbl && (strcmp(g_music.wps_last_badge, badge) != 0 ||
                                   g_music.wps_last_hires != (int) is_hires)) {
        snprintf(g_music.wps_last_badge, sizeof(g_music.wps_last_badge), "%s", badge);
        g_music.wps_last_hires = (int) is_hires;
        lv_label_set_text(g_music.wps_format_lbl, badge);
        if (g_music.wps_format_dot) {
            if (is_hires) lv_obj_remove_flag(g_music.wps_format_dot, LV_OBJ_FLAG_HIDDEN);
            else lv_obj_add_flag(g_music.wps_format_dot, LV_OBJ_FLAG_HIDDEN);
        }
        if (g_music.wps_format_pill && !g_music.wps_lyrics_mode) {
            int ty = (g_music.wps_layout == 1) ? 452 : (g_music.wps_layout == 2 ? 356 : 426);
            lv_obj_align(g_music.wps_format_pill, LV_ALIGN_TOP_MID, 0, ty + 72);
        }
    }

    /* Sleep timer countdown pill & button highlight */
    bool sleep_on = (strcmp(st->sleep_mode, "track") == 0) ||
                    (strcmp(st->sleep_mode, "timer") == 0 && st->sleep_rem > 0);
    char sleep_txt[48] = "";
    if (strcmp(st->sleep_mode, "track") == 0) {
        snprintf(sleep_txt, sizeof(sleep_txt), "播完本曲%s", st->sleep_shutdown ? " · 关机" : "");
    } else if (strcmp(st->sleep_mode, "timer") == 0 && st->sleep_rem > 0) {
        int mm = st->sleep_rem / 60;
        int ss = st->sleep_rem % 60;
        snprintf(sleep_txt, sizeof(sleep_txt), "%02d:%02d%s", mm, ss,
                 st->sleep_shutdown ? " · 关机" : "");
    }
    if ((int) sleep_on != g_music.wps_last_sleep_on ||
        strcmp(sleep_txt, g_music.wps_last_sleep) != 0) {
        g_music.wps_last_sleep_on = (int) sleep_on;
        snprintf(g_music.wps_last_sleep, sizeof(g_music.wps_last_sleep), "%s", sleep_txt);
        if (g_music.wps_sleep_icon) {
            lv_obj_set_style_image_recolor(g_music.wps_sleep_icon,
                lv_color_hex(sleep_on ? dacc : SHELF_DARK_ON_SURFACE), 0);
        }
        if (g_music.wps_sleep_pill && g_music.wps_sleep_pill_lbl) {
            if (sleep_on) {
                lv_label_set_text(g_music.wps_sleep_pill_lbl, sleep_txt);
                lv_obj_remove_flag(g_music.wps_sleep_pill, LV_OBJ_FLAG_HIDDEN);
                lv_obj_align(g_music.wps_sleep_pill, LV_ALIGN_TOP_MID, 0, 716);
            } else {
                lv_obj_add_flag(g_music.wps_sleep_pill, LV_OBJ_FLAG_HIDDEN);
            }
        }
    }

    char ckey[832];
    if (g_music.cover_valid && g_music.cover_track[0]) {
        snprintf(ckey, sizeof(ckey), "1|%s", g_music.cover_track);
    } else {
        ckey[0] = '\0';
    }
    if (strcmp(ckey, g_music.wps_last_cover_key) != 0) {
        snprintf(g_music.wps_last_cover_key, sizeof(g_music.wps_last_cover_key), "%s", ckey);
        music_wps_sync_cover();
    }

    if (!(g_music.scrub_active && g_music.scrub_is_wps)) {
        uint64_t dur = st->duration_ms;
        uint64_t pos = st->position_ms;
        if (!have_track || st->state == SHELF_AUDIO_STOPPED || dur == 0) {
            if (g_music.wps_last_pw != 0) {
                g_music.wps_last_pw = 0;
                lv_obj_set_width(g_music.wps_progress_fill, 0);
                if (g_music.wps_progress_knob) lv_obj_set_x(g_music.wps_progress_knob, 0);
            }
            if (g_music.wps_last_pos_sec != (uint64_t) -2) {
                g_music.wps_last_pos_sec = (uint64_t) -2;
                lv_label_set_text(g_music.wps_elapsed, "--:--");
            }
            if (g_music.wps_last_dur_sec != (uint64_t) -2) {
                g_music.wps_last_dur_sec = (uint64_t) -2;
                lv_label_set_text(g_music.wps_total, "--:--");
            }
        } else {
            if (pos > dur) pos = dur;
            int pw = (int) ((uint64_t) MUSIC_WPS_PROG_W * pos / dur);
            if (pw != g_music.wps_last_pw) {
                g_music.wps_last_pw = pw;
                lv_obj_set_width(g_music.wps_progress_fill, pw);
                if (g_music.wps_progress_knob) {
                    int kx = pw - 6;
                    if (kx < 0) kx = 0;
                    if (kx > MUSIC_WPS_PROG_W - 12) kx = MUSIC_WPS_PROG_W - 12;
                    lv_obj_set_x(g_music.wps_progress_knob, kx);
                }
            }
            uint64_t psec = pos / 1000u;
            uint64_t dsec = dur / 1000u;
            if (psec != g_music.wps_last_pos_sec) {
                g_music.wps_last_pos_sec = psec;
                char b[32];
                shelf_audio_format_time(pos, b, sizeof(b));
                lv_label_set_text(g_music.wps_elapsed, b);
            }
            if (dsec != g_music.wps_last_dur_sec) {
                g_music.wps_last_dur_sec = dsec;
                char b[32];
                shelf_audio_format_time(dur, b, sizeof(b));
                lv_label_set_text(g_music.wps_total, b);
            }
        }
    }

    int playing = (st->state == SHELF_AUDIO_PLAYING) ? 1 : 0;
    if (g_music.wps_play_icon && playing != g_music.wps_last_playing) {
        g_music.wps_last_playing = playing;
        shelf_icon_set(g_music.wps_play_icon, playing ? "pause_fill" : "play_arrow_fill");
    }

    if (g_music.wps_mode_icon) {
        const char * m = st->mode[0] ? st->mode : "repeat_all";
        if (strcmp(g_music.wps_last_mode, m) != 0) {
            snprintf(g_music.wps_last_mode, sizeof(g_music.wps_last_mode), "%s", m);
            bool active_mode = (strcmp(m, "shuffle") == 0 || strcmp(m, "repeat_one") == 0);
            shelf_icon_set(g_music.wps_mode_icon,
                           strcmp(m, "shuffle") == 0 ? "shuffle" :
                           strcmp(m, "repeat_one") == 0 ? "repeat_one" : "repeat");
            lv_obj_set_style_image_recolor(g_music.wps_mode_icon,
                lv_color_hex(active_mode ? dacc : SHELF_DARK_ON_VARIANT), 0);
        }
    }

    wps_render_lyrics(st, have_track);
}

static void wps_close_anim_done(lv_anim_t * a)
{
    (void) a;
    if (!g_music.wps_open) {
        if (g_music.wps_root && lv_obj_is_valid(g_music.wps_root)) {
            lv_obj_add_flag(g_music.wps_root, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_radius(g_music.wps_root, 0, 0);
        }
        if (g_music.wps_scrim && lv_obj_is_valid(g_music.wps_scrim)) {
            lv_obj_add_flag(g_music.wps_scrim, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

void music_wps_open(void)
{
    if (!g_music.wps_root) music_wps_build();
    if (!g_music.wps_root) return;
    wps_cancel_timers();
    shelf_anim_cancel(g_music.wps_root);
    g_music.wps_open = true;
    g_music.wps_lyrics_mode = false;
    g_music.wps_layout = shelf_wps_get();
    wps_reset_caches();

    if (g_music.wps_scrim) {
        lv_obj_set_style_bg_opa(g_music.wps_scrim, 200, 0);
        lv_obj_remove_flag(g_music.wps_scrim, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(g_music.wps_scrim);
    }
    lv_obj_set_style_radius(g_music.wps_root, 0, 0);
    lv_obj_remove_flag(g_music.wps_root, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_music.wps_root);
    if (g_music.queue_sheet) lv_obj_move_foreground(g_music.queue_sheet);
    music_wps_set_lyrics_mode(false, false);

    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    bool have = shelf_svc_music_state(&st, false);
    music_wps_update(&st, have && st.state != SHELF_AUDIO_STOPPED && st.track >= 0);

    shelf_anim_sheet_enter(g_music.wps_root, 140, 0);
    shelf_log("music UI: WPS open layout=%s", shelf_wps_key(g_music.wps_layout));
}

void music_wps_close(void)
{
    if (!g_music.wps_root) return;
    g_music.wps_open = false;
    wps_cancel_timers();
    shelf_ui_swipe_deck_reset(&g_music.wps_deck, false);
    shelf_ui_drag_bubble_hide(&g_music.wps_loupe, false);
    if (g_music.wps_like_badge) lv_obj_add_flag(g_music.wps_like_badge, LV_OBJ_FLAG_HIDDEN);
    music_wps_sync_marquee();
    music_sleep_sheet_close();
    music_signal_sheet_close();
    shelf_anim_move_y(g_music.wps_root, SHELF_H, 180, wps_close_anim_done);
    shelf_log("music UI: WPS close");
}
