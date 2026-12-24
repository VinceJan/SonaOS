#define _GNU_SOURCE
#include "shelf_ui_kit.h"
#include "shelf_app_api.h"
#include "shelf_audio.h"
#include "shelf_audioc.h"
#include "shelf_artist.h"
#include "shelf_battery.h"
#include "shelf_bt.h"
#include "shelf_cover.h"
#include "shelf_eq.h"
#include "shelf_eq_ui.h"
#include "shelf_fx_ui.h"
#include "shelf_ime.h"
#include "shelf_lockscreen.h"
#include "shelf_keys.h"
#include "shelf_music_style.h"
#include "shelf_otg.h"
#include "shelf_power.h"
#include "shelf_wifi.h"
#include "shelf_wps.h"
#include "misc/cache/instance/lv_image_cache.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/statvfs.h>
#include <unistd.h>

/* Implemented by v2-shell in src/shelf_ui.c */
extern void shelf_ui_screen_off(void);
extern void shelf_ui_register_back_handler(bool (*fn)(void));

/* Cross-module entry point called by shelf_ui_open_settings_page() */
void shelf_settings_request_subpage(const char * page_id);

enum {
    PAGE_ROOT = 0,
    PAGE_EQ,
    PAGE_PEQ,
    PAGE_MSEB,
    PAGE_FX,
    PAGE_AUDIO,
    PAGE_PLAY,
    PAGE_ARTIST,
    PAGE_MUSIC_UI,
    PAGE_WPS,
    PAGE_KEYS,
    PAGE_WIFI,
    PAGE_BT,
    PAGE_OTG,
    PAGE_LOCK,
    PAGE_DISPLAY,
    PAGE_ABOUT,
    PAGE_GROUP_AUDIO,
    PAGE_GROUP_MUSIC,
    PAGE_GROUP_CONNECT,
    PAGE_GROUP_SYSTEM,
};

enum {
    CAT_AUDIO = 0,
    CAT_MUSIC,
    CAT_CONNECT,
    CAT_SYSTEM,
};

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

static lv_obj_t * g_root;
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
static shelf_switch_t g_key_off_vol_sw;
static shelf_switch_t g_key_off_play_sw;
static shelf_switch_t g_key_hold_sw;
static lv_obj_t * g_key_action_labels[SHELF_KEY_COUNT][3];
static lv_obj_t * g_search_ta;
static lv_obj_t * g_search_results;
static lv_obj_t * g_root_groups;
static lv_obj_t * g_set_scroll;

/* Top-layer toast & shared confirm dialog */
static lv_obj_t * g_toast_pill;
static lv_obj_t * g_toast_lbl;
static uint32_t g_toast_hide_at;
static lv_obj_t * g_confirm_modal;
static char g_requested_subpage[32];

static const unsigned g_artist_pill_bits[10] = {
    SHELF_ARTIST_SEP_SEMICOLON, SHELF_ARTIST_SEP_SLASH, SHELF_ARTIST_SEP_AMPERSAND,
    SHELF_ARTIST_SEP_COMMA, SHELF_ARTIST_SEP_FEAT, SHELF_ARTIST_SEP_VS,
    SHELF_ARTIST_SEP_X, SHELF_ARTIST_SEP_PLUS, SHELF_ARTIST_SEP_WITH,
    SHELF_ARTIST_SEP_AND,
};
static const char * const g_artist_pill_labels[10] = {
    ";", "/", "&", ",", "feat.", "vs.", "x", "+", "with", "and",
};

static uint32_t g_last_refresh;
static int g_page = PAGE_ROOT;
static int g_pending_page = -1;
static int g_back_page = PAGE_ROOT;

/* WiFi subpage state */
static shelf_switch_t g_wifi_switch;
static lv_obj_t * g_wifi_sub_lbl;
static lv_obj_t * g_wifi_status_lbl;
static lv_obj_t * g_wifi_hint_lbl;
static lv_obj_t * g_wifi_scan_btn;
static lv_obj_t * g_wifi_disconnect_btn;
static lv_obj_t * g_wifi_forget_btn;
static lv_obj_t * g_wifi_list;
static lv_obj_t * g_wifi_modal;
static lv_obj_t * g_wifi_modal_input;
static char g_wifi_pending_ssid[33];
static uint32_t g_wifi_sig;
static shelf_wifi_state_t g_wifi_ui;

/* Bluetooth subpage state */
static shelf_switch_t g_bt_switch;
static shelf_switch_t g_bt_dac_switch;
static shelf_switch_t g_bt_tx_switch;
static lv_obj_t * g_bt_transmit_sub;
static lv_obj_t * g_bt_status_lbl;
static lv_obj_t * g_bt_hint_lbl;
static lv_obj_t * g_bt_list;
static lv_obj_t * g_bt_now_card;
static lv_obj_t * g_bt_now_source;
static lv_obj_t * g_bt_now_title;
static lv_obj_t * g_bt_now_sub;
static lv_obj_t * g_bt_now_play_lbl;
static lv_obj_t * g_bt_art_img;
static lv_obj_t * g_bt_art_ph;
static lv_obj_t * g_bt_scan_row;
static lv_obj_t * g_bt_scan_btn;
static char g_bt_pending_remove_mac[18];
static uint16_t * g_bt_art_pixels;
static lv_image_dsc_t g_bt_art_dsc;
static char g_bt_art_shown[180];
static bool g_bt_now_shown;
static bool g_bt_dac_connected_shown;
static uint32_t g_bt_sig;
static shelf_bt_state_t g_bt_ui;
static int g_last_audio_sel = -2;

static void set_label_changed(lv_obj_t * lbl, const char * text)
{
    if (!lbl) return;
    const char * t = text ? text : "";
    const char * cur = lv_label_get_text(lbl);
    if (cur && strcmp(cur, t) == 0) return;
    lv_label_set_text(lbl, t);
}

static void bt_free_art_pixels(void)
{
    if (g_bt_art_img) lv_image_set_src(g_bt_art_img, NULL);
    if (g_bt_art_pixels) {
        lv_image_cache_drop(&g_bt_art_dsc);
        free(g_bt_art_pixels);
        g_bt_art_pixels = NULL;
    }
    memset(&g_bt_art_dsc, 0, sizeof(g_bt_art_dsc));
}

/* OTG subpage state */
static shelf_switch_t g_otg_switch;
static lv_obj_t * g_otg_status_lbl;
static lv_obj_t * g_otg_list;
static uint32_t g_otg_sig;
static shelf_otg_state_t g_otg_ui;

/* Lockscreen, Display & About subpages state */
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

static void build_root_page(void);
static bool is_group_page(int page);
static void build_eq_page(void);
static void build_peq_page(void);
static void build_mseb_page(void);
static void build_fx_page(void);
static void build_audio_page(void);
static void build_play_page(void);
static void build_artist_page(void);
static void build_music_ui_page(void);
static void build_wps_page(void);
static void build_keys_page(void);
static void build_wifi_page(void);
static void build_bt_page(void);
static void build_otg_page(void);
static void build_lock_page(void);
static void build_display_page(void);
static void build_about_page(void);
static void build_group_page(int group_index);

/* =================================================== Category & Helpers */

static void category_colors(int cat, uint32_t * bg, uint32_t * fg)
{
    switch (cat) {
    case CAT_AUDIO:
        *bg = SHELF_COL_CAT_AUDIO_BG;
        *fg = SHELF_COL_CAT_AUDIO_FG;
        break;
    case CAT_MUSIC:
        *bg = SHELF_COL_CAT_MUSIC_BG;
        *fg = SHELF_COL_CAT_MUSIC_FG;
        break;
    case CAT_CONNECT:
        *bg = SHELF_COL_CAT_CONNECT_BG;
        *fg = SHELF_COL_CAT_CONNECT_FG;
        break;
    default:
        *bg = SHELF_COL_CAT_SYSTEM_BG;
        *fg = SHELF_COL_CAT_SYSTEM_FG;
        break;
    }
}

/* Soft tonal rounded-square (36x36, r=10) category icon badge */
static lv_obj_t * make_cat_badge(lv_obj_t * parent, int x, int y,
                                 const char * icon_name, uint32_t bg, uint32_t fg)
{
    lv_obj_t * badge = shelf_ui_box(parent, x, y, 36, 36);
    lv_obj_set_style_bg_color(badge, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(badge, 10, 0);
    lv_obj_clear_flag(badge, LV_OBJ_FLAG_CLICKABLE);
    shelf_ui_icon(badge, icon_name, 7, 7, 22, fg);
    return badge;
}

static lv_obj_t * make_radio_check(lv_obj_t * parent, int x, int y, uint32_t col, bool selected)
{
    lv_obj_t * ic = shelf_ui_icon(parent, "check_circle_fill", x, y, 22, col);
    if (!selected) lv_obj_add_flag(ic, LV_OBJ_FLAG_HIDDEN);
    return ic;
}

static void settings_toast_hide(void)
{
    if (g_toast_pill) {
        lv_obj_delete(g_toast_pill);
        g_toast_pill = NULL;
    }
    g_toast_lbl = NULL;
    g_toast_hide_at = 0;
}

static void settings_show_toast(const char * text)
{
    if (!text || !text[0]) return;
    lv_obj_t * top = lv_layer_top();
    if (!top) return;

    if (!g_toast_pill) {
        g_toast_pill = lv_obj_create(top);
        lv_obj_remove_style_all(g_toast_pill);
        lv_obj_set_style_bg_color(g_toast_pill, lv_color_hex(SHELF_COL_INK_PILL), 0);
        lv_obj_set_style_bg_opa(g_toast_pill, 245, 0);
        lv_obj_set_style_radius(g_toast_pill, SHELF_RAD_PILL, 0);
        lv_obj_set_style_border_width(g_toast_pill, 1, 0);
        lv_obj_set_style_border_color(g_toast_pill, lv_color_hex(SHELF_DARK_OUTLINE), 0);
        lv_obj_set_style_border_opa(g_toast_pill, LV_OPA_COVER, 0);
        lv_obj_set_style_pad_hor(g_toast_pill, 22, 0);
        lv_obj_set_style_pad_ver(g_toast_pill, 10, 0);
        lv_obj_set_size(g_toast_pill, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_max_width(g_toast_pill, 400, 0);
        lv_obj_clear_flag(g_toast_pill, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(g_toast_pill, LV_OBJ_FLAG_SCROLLABLE);

        g_toast_lbl = shelf_ui_label(g_toast_pill, text, SHELF_FONT_BODY, SHELF_DARK_ON_SURFACE);
        lv_obj_center(g_toast_lbl);
    } else if (g_toast_lbl) {
        lv_label_set_text(g_toast_lbl, text);
    }
    lv_obj_align(g_toast_pill, LV_ALIGN_TOP_MID, 0, 52);
    lv_obj_move_foreground(g_toast_pill);
    g_toast_hide_at = lv_tick_get() + 2000;
}

static void confirm_close_modal(void)
{
    if (g_confirm_modal) {
        lv_obj_delete(g_confirm_modal);
        g_confirm_modal = NULL;
    }
    g_bt_pending_remove_mac[0] = '\0';
}

static void confirm_cancel_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    confirm_close_modal();
}

static void set_radio_row_state(lv_obj_t * row, lv_obj_t * check, bool selected)
{
    if (row) {
        /* Opaque pre-mixed tint eliminates LVGL RGB565 y=24px corner-clip seam */
        lv_obj_set_style_bg_color(row, lv_color_hex(selected ? SHELF_COL_ROW_SEL_WARM
                                                             : SHELF_COL_SURFACE_CARD), 0);
        lv_obj_set_style_bg_opa(row, selected ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    }
    if (check) {
        if (selected) lv_obj_remove_flag(check, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(check, LV_OBJ_FLAG_HIDDEN);
    }
}

/* =================================================== Live Summaries */

static void format_item_summary(int page, char * out, size_t len)
{
    if (!out || len == 0) return;
    out[0] = '\0';

    switch (page) {
    case PAGE_EQ: {
        shelf_eq_config_t eq;
        shelf_eq_defaults(&eq);
        shelf_eq_load(SHELF_AUDIOD_EQ, &eq);
        if (eq.tone_mode == SHELF_TONE_GRAPHIC && eq.enabled)
            snprintf(out, len, "%s", shelf_eq_preset_name(eq.preset));
        else
            snprintf(out, len, "关闭");
        break;
    }
    case PAGE_PEQ: {
        shelf_eq_config_t eq;
        shelf_eq_defaults(&eq);
        shelf_eq_load(SHELF_AUDIOD_EQ, &eq);
        snprintf(out, len, (eq.tone_mode == SHELF_TONE_PEQ && eq.peq_enabled) ? "已开启" : "关闭");
        break;
    }
    case PAGE_MSEB: {
        shelf_eq_config_t eq;
        shelf_eq_defaults(&eq);
        shelf_eq_load(SHELF_AUDIOD_EQ, &eq);
        snprintf(out, len, (eq.tone_mode == SHELF_TONE_MSEB && eq.mseb_enabled) ? "已开启" : "关闭");
        break;
    }
    case PAGE_FX: {
        shelf_eq_config_t eq;
        shelf_eq_defaults(&eq);
        shelf_eq_load(SHELF_AUDIOD_EQ, &eq);
        int cnt = (eq.crossfeed_enabled ? 1 : 0) + (eq.width_enabled ? 1 : 0) +
                  (eq.fade_enabled ? 1 : 0) + (eq.haas_enabled ? 1 : 0) +
                  (eq.bass_enabled ? 1 : 0) + (eq.anti_enabled ? 1 : 0);
        if (cnt > 0) snprintf(out, len, "%d 项已开", cnt);
        else snprintf(out, len, "全部关闭");
        break;
    }
    case PAGE_AUDIO: {
        shelf_audioc_state_t st;
        if (shelf_audioc_read_state(&st)) {
            const char * route = strcmp(st.output, "usb_dac") == 0 ? "USB DAC" :
                                 strcmp(st.output, "bluetooth") == 0 ? "蓝牙" : "内置音频";
            snprintf(out, len, "%s · %d%%", route, st.volume);
        } else {
            snprintf(out, len, "内置音频");
        }
        break;
    }
    case PAGE_PLAY: {
        shelf_audio_state_t st;
        if (shelf_audio_read_state(&st)) {
            if (strcmp(st.rgain, "track") == 0) snprintf(out, len, "按单曲");
            else if (strcmp(st.rgain, "album") == 0) snprintf(out, len, "按专辑");
            else snprintf(out, len, "关闭");
        } else {
            snprintf(out, len, "关闭");
        }
        break;
    }
    case PAGE_ARTIST:
        snprintf(out, len, shelf_artist_split_artists() ? "拆分开启" : "未拆分");
        break;
    case PAGE_MUSIC_UI:
        snprintf(out, len, "%s", shelf_music_style_title(shelf_music_style_get()));
        break;
    case PAGE_WPS:
        snprintf(out, len, "%s", shelf_wps_title(shelf_wps_get()));
        break;
    case PAGE_WIFI: {
        shelf_wifi_state_t ws;
        shelf_wifi_get_state(&ws);
        if (ws.associated && ws.ssid[0]) snprintf(out, len, "%s", ws.ssid);
        else snprintf(out, len, ws.enabled ? "未连接" : "已关闭");
        break;
    }
    case PAGE_BT: {
        shelf_bt_state_t bs;
        shelf_bt_get_state(&bs);
        if (bs.dac_mode) snprintf(out, len, "DAC 接收");
        else if (bs.connected && bs.conn_name[0]) snprintf(out, len, "%s", bs.conn_name);
        else snprintf(out, len, bs.enabled ? "已开启" : "已关闭");
        break;
    }
    case PAGE_OTG: {
        shelf_otg_state_t os;
        shelf_otg_get_state(&os);
        if (os.count > 0) snprintf(out, len, "已挂载 %d 个", os.count);
        else snprintf(out, len, os.enabled ? "已开启" : "已关闭");
        break;
    }
    case PAGE_DISPLAY:
        snprintf(out, len, "亮度 %d%%", shelf_power_brightness_get());
        break;
    case PAGE_KEYS:
        snprintf(out, len, shelf_keys_is_hold() ? "HOLD 已锁定" : "5 键自定义");
        break;
    case PAGE_LOCK:
        snprintf(out, len, shelf_lockscreen_enabled_get() ? "自动锁定" : "仅熄屏");
        break;
    case PAGE_ABOUT:
        snprintf(out, len, "Shelf OS · R1");
        break;
    default:
        break;
    }
}

static void format_group_summary(int group_index, char * out, size_t len)
{
    if (!out || len == 0) return;
    switch (group_index) {
    case CAT_AUDIO: {
        shelf_eq_config_t eq;
        shelf_eq_defaults(&eq);
        shelf_eq_load(SHELF_AUDIOD_EQ, &eq);
        const char * tone = "音色直通";
        if (eq.tone_mode == SHELF_TONE_GRAPHIC && eq.enabled) tone = "GEQ 已开";
        else if (eq.tone_mode == SHELF_TONE_PEQ && eq.peq_enabled) tone = "PEQ 已开";
        else if (eq.tone_mode == SHELF_TONE_MSEB && eq.mseb_enabled) tone = "MSEB 已开";
        char aud[48];
        format_item_summary(PAGE_AUDIO, aud, sizeof(aud));
        snprintf(out, len, "%s · %s", tone, aud);
        break;
    }
    case CAT_MUSIC: {
        char style[32], rgain[32];
        format_item_summary(PAGE_MUSIC_UI, style, sizeof(style));
        format_item_summary(PAGE_PLAY, rgain, sizeof(rgain));
        snprintf(out, len, "%s · %s · 增益%s", style, shelf_wps_title(shelf_wps_get()), rgain);
        break;
    }
    case CAT_CONNECT: {
        char wifi[40], bt[40];
        format_item_summary(PAGE_WIFI, wifi, sizeof(wifi));
        format_item_summary(PAGE_BT, bt, sizeof(bt));
        snprintf(out, len, "WiFi %s · 蓝牙 %s", wifi, bt);
        break;
    }
    default: {
        int br = shelf_power_brightness_get();
        snprintf(out, len, "亮度 %d%% · %s · 关于本机",
                 br, shelf_lockscreen_enabled_get() ? "自动锁屏" : "锁屏关闭");
        break;
    }
    }
}

/* =================================================== Page Routing */

static void clear_widget_ptrs(void)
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
    memset(&g_key_off_vol_sw, 0, sizeof(g_key_off_vol_sw));
    memset(&g_key_off_play_sw, 0, sizeof(g_key_off_play_sw));
    memset(&g_key_hold_sw, 0, sizeof(g_key_hold_sw));
    memset(g_key_action_labels, 0, sizeof(g_key_action_labels));
    g_search_ta = NULL;
    g_search_results = NULL;
    g_root_groups = NULL;
    g_set_scroll = NULL;
    g_confirm_modal = NULL;
    g_bt_pending_remove_mac[0] = '\0';

    memset(&g_wifi_switch, 0, sizeof(g_wifi_switch));
    g_wifi_sub_lbl = NULL;
    g_wifi_status_lbl = NULL;
    g_wifi_hint_lbl = NULL;
    g_wifi_scan_btn = NULL;
    g_wifi_disconnect_btn = NULL;
    g_wifi_forget_btn = NULL;
    g_wifi_list = NULL;
    g_wifi_modal = NULL;
    g_wifi_modal_input = NULL;
    g_wifi_sig = 0;

    memset(&g_bt_switch, 0, sizeof(g_bt_switch));
    memset(&g_bt_dac_switch, 0, sizeof(g_bt_dac_switch));
    memset(&g_bt_tx_switch, 0, sizeof(g_bt_tx_switch));
    g_bt_transmit_sub = NULL;
    g_bt_status_lbl = NULL;
    g_bt_hint_lbl = NULL;
    g_bt_list = NULL;
    g_bt_now_card = NULL;
    g_bt_now_source = NULL;
    g_bt_now_title = NULL;
    g_bt_now_sub = NULL;
    g_bt_now_play_lbl = NULL;
    g_bt_art_img = NULL;
    g_bt_art_ph = NULL;
    g_bt_scan_row = NULL;
    g_bt_scan_btn = NULL;
    g_bt_now_shown = false;
    g_bt_dac_connected_shown = false;
    g_bt_art_shown[0] = '\0';
    g_bt_sig = 0;

    memset(&g_otg_switch, 0, sizeof(g_otg_switch));
    g_otg_status_lbl = NULL;
    g_otg_list = NULL;
    g_otg_sig = 0;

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

static int resolve_subpage_id(const char * page_id)
{
    if (!page_id || !page_id[0]) return PAGE_ROOT;
    if (strcmp(page_id, "eq") == 0) return PAGE_EQ;
    if (strcmp(page_id, "peq") == 0) return PAGE_PEQ;
    if (strcmp(page_id, "mseb") == 0) return PAGE_MSEB;
    if (strcmp(page_id, "fx") == 0) return PAGE_FX;
    if (strcmp(page_id, "audio") == 0) return PAGE_AUDIO;
    if (strcmp(page_id, "play") == 0) return PAGE_PLAY;
    if (strcmp(page_id, "artist") == 0) return PAGE_ARTIST;
    if (strcmp(page_id, "music_ui") == 0) return PAGE_MUSIC_UI;
    if (strcmp(page_id, "wps") == 0) return PAGE_WPS;
    if (strcmp(page_id, "keys") == 0) return PAGE_KEYS;
    if (strcmp(page_id, "wifi") == 0) return PAGE_WIFI;
    if (strcmp(page_id, "bt") == 0) return PAGE_BT;
    if (strcmp(page_id, "otg") == 0) return PAGE_OTG;
    if (strcmp(page_id, "lock") == 0) return PAGE_LOCK;
    if (strcmp(page_id, "display") == 0) return PAGE_DISPLAY;
    if (strcmp(page_id, "about") == 0) return PAGE_ABOUT;
    return PAGE_ROOT;
}

static void build_current_page(void)
{
    if (g_page == PAGE_EQ) build_eq_page();
    else if (g_page == PAGE_PEQ) build_peq_page();
    else if (g_page == PAGE_MSEB) build_mseb_page();
    else if (g_page == PAGE_FX) build_fx_page();
    else if (g_page == PAGE_AUDIO) build_audio_page();
    else if (g_page == PAGE_PLAY) build_play_page();
    else if (g_page == PAGE_ARTIST) build_artist_page();
    else if (g_page == PAGE_MUSIC_UI) build_music_ui_page();
    else if (g_page == PAGE_WPS) build_wps_page();
    else if (g_page == PAGE_KEYS) build_keys_page();
    else if (g_page == PAGE_WIFI) build_wifi_page();
    else if (g_page == PAGE_BT) build_bt_page();
    else if (g_page == PAGE_OTG) build_otg_page();
    else if (g_page == PAGE_LOCK) build_lock_page();
    else if (g_page == PAGE_DISPLAY) build_display_page();
    else if (g_page == PAGE_ABOUT) build_about_page();
    else if (is_group_page(g_page)) build_group_page(g_page - PAGE_GROUP_AUDIO);
    else build_root_page();
}

static void switch_page_async(void * user_data)
{
    (void) user_data;
    if (!g_root || g_pending_page < 0) return;
    int page = g_pending_page;
    g_pending_page = -1;
    if (page == g_page) return;

    g_page = page;
    shelf_ime_hide();
    shelf_eq_ui_reset();
    shelf_fx_ui_reset();
    lv_obj_clean(g_root);
    clear_widget_ptrs();
    g_last_refresh = lv_tick_get();

    build_current_page();

    shelf_anim_page_fade(g_root);
}

static void request_page(int page)
{
    if (!g_root || page == g_page) return;
    g_pending_page = page;
    lv_async_call(switch_page_async, NULL);
}

void shelf_settings_request_subpage(const char * page_id)
{
    if (!page_id || !page_id[0]) {
        g_requested_subpage[0] = '\0';
        return;
    }
    if (g_root) {
        int target = resolve_subpage_id(page_id);
        g_back_page = PAGE_ROOT;
        g_requested_subpage[0] = '\0';
        request_page(target);
    } else {
        snprintf(g_requested_subpage, sizeof(g_requested_subpage), "%s", page_id);
    }
}

static bool is_group_page(int page)
{
    return page >= PAGE_GROUP_AUDIO && page <= PAGE_GROUP_SYSTEM;
}

static void back_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int target = is_group_page(g_page) ? PAGE_ROOT : g_back_page;
    request_page(target);
}

static void row_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int page = (int) (intptr_t) lv_event_get_user_data(e);
    g_back_page = is_group_page(g_page) ? g_page : PAGE_ROOT;
    request_page(page);
}

static void group_row_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int group = (int) (intptr_t) lv_event_get_user_data(e);
    g_back_page = PAGE_ROOT;
    request_page(PAGE_GROUP_AUDIO + group);
}

static void build_header(const char * title_text, const char * subtitle_text)
{
    shelf_ui_header_sub(g_root, title_text, subtitle_text, back_cb, NULL);
}

static lv_obj_t * build_scroll_content(void)
{
    return shelf_ui_scroll_col(g_root, 0, 120, SHELF_W, SHELF_HOME_SAFE_Y - 120);
}

/* =================================================== Root & Group Lists */

typedef struct {
    int cat;
    const char * icon;
    const char * title;
    int page;
    const char * keywords;
} setting_item_t;

static const setting_item_t g_setting_items[] = {
    {CAT_AUDIO,   "graphic_eq",     "音效",     PAGE_EQ,       "均衡器 equalizer audio geq"},
    {CAT_AUDIO,   "tune",           "参数均衡", PAGE_PEQ,      "peq equalizer 十段 频率 曲线"},
    {CAT_AUDIO,   "waves",          "MSEB",     PAGE_MSEB,     "音色 低音 人声 温度"},
    {CAT_AUDIO,   "surround_sound", "音质增强", PAGE_FX,       "交叉馈送 哈斯 低音 抗疲劳 淡入淡出 声场"},
    {CAT_AUDIO,   "speaker",        "音频输出", PAGE_AUDIO,    "音量 输出 usb dac 扬声器 耳机 最大音量 开机音量"},
    {CAT_MUSIC,   "balance",        "播放",     PAGE_PLAY,     "音量平衡 replaygain 增益 自动暂停 扫描 曲库"},
    {CAT_MUSIC,   "groups",         "歌手",     PAGE_ARTIST,   "艺术家 拆分 分隔符"},
    {CAT_MUSIC,   "palette",        "音乐界面", PAGE_MUSIC_UI, "欢迎页 风格 外观 杂志 海报 经典"},
    {CAT_MUSIC,   "queue_music",    "播放界面", PAGE_WPS,      "wps 封面 歌词 播放器 布局"},
    {CAT_SYSTEM,  "keyboard",       "按键设置", PAGE_KEYS,     "按键 手势 电源 音量 双击 长按 熄屏 锁定 hold"},
    {CAT_CONNECT, "wifi",           "无线网络", PAGE_WIFI,     "wifi 无线 网络 wlan 热点 密码"},
    {CAT_CONNECT, "bluetooth",      "蓝牙",     PAGE_BT,       "bt 蓝牙 耳机 音箱 dac 配对 发射"},
    {CAT_CONNECT, "usb",            "USB OTG",  PAGE_OTG,      "otg usb u盘 移动硬盘 外接 存储"},
    {CAT_SYSTEM,  "lock",           "锁屏",     PAGE_LOCK,     "锁屏 解锁 息屏 电源键 时钟"},
    {CAT_SYSTEM,  "brightness_6",   "显示",     PAGE_DISPLAY,  "亮度 屏幕 背光 息屏 自动熄屏 关机 显示"},
    {CAT_SYSTEM,  "info",           "关于本机", PAGE_ABOUT,    "关于 版本 内存 hiby r1 shelf os 系统信息"},
};
#define SETTING_ITEM_COUNT ((int) (sizeof(g_setting_items) / sizeof(g_setting_items[0])))

static const int g_group_audio[]   = {0, 1, 2, 3, 4};
static const int g_group_music[]   = {5, 6, 7, 8};
static const int g_group_connect[] = {10, 11, 12};
static const int g_group_system[]  = {14, 9, 13, 15};

typedef struct {
    const char * title;
    const char * subtitle;
    const char * icon;
    int cat;
    const int * items;
    int count;
} setting_group_t;

static const setting_group_t g_setting_groups[] = {
    {"音频",       "音效、均衡与输出",         "headphones", CAT_AUDIO,   g_group_audio,   5},
    {"音乐与界面", "播放、歌手与界面外观",     "music_note", CAT_MUSIC,   g_group_music,   4},
    {"连接",       "无线网络、蓝牙与 USB OTG", "devices",    CAT_CONNECT, g_group_connect, 3},
    {"系统",       "显示、按键、锁屏与关于",   "settings",   CAT_SYSTEM,  g_group_system,  4},
};
#define SETTING_GROUP_COUNT ((int) (sizeof(g_setting_groups) / sizeof(g_setting_groups[0])))

static void build_setting_row(lv_obj_t * card, int y, const setting_item_t * item, bool last)
{
    const int row_h = 64;
    lv_obj_t * row = shelf_ui_box(card, 0, y, SHELF_CONTENT_W, row_h);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(row, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_event_cb(row, row_cb, LV_EVENT_SHORT_CLICKED, (void *) (intptr_t) item->page);

    uint32_t bg, fg;
    category_colors(item->cat, &bg, &fg);
    make_cat_badge(row, 16, (row_h - 36) / 2, item->icon, bg, fg);

    /* Title is a direct child of row (preserves main_preview click_label) */
    lv_obj_t * title = shelf_ui_label(row, item->title, SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(title, 66, (row_h - 22) / 2);

    char val_buf[64];
    format_item_summary(item->page, val_buf, sizeof(val_buf));
    if (val_buf[0]) {
        lv_obj_t * val = shelf_ui_label(row, val_buf, SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(val, 224, (row_h - 18) / 2);
        lv_obj_set_size(val, 174, 20);
        lv_obj_set_style_text_align(val, LV_TEXT_ALIGN_RIGHT, 0);
        lv_label_set_long_mode(val, LV_LABEL_LONG_DOT);
    }

    shelf_ui_icon(row, "chevron_right", SHELF_CONTENT_W - 34, (row_h - 20) / 2, 20,
                  SHELF_COL_ON_SURFACE_MUTED);

    if (!last) {
        shelf_ui_divider(row, 66, row_h - 1, SHELF_CONTENT_W - 82, false);
    }
}

static bool text_matches(const char * hay, const char * needle)
{
    if (!needle || !needle[0]) return true;
    if (!hay || !hay[0]) return false;
    char a[192], b[64];
    snprintf(a, sizeof(a), "%s", hay);
    snprintf(b, sizeof(b), "%s", needle);
    return strcasestr(a, b) != NULL;
}

static bool item_matches(const setting_item_t * it, const char * q)
{
    char val[64];
    format_item_summary(it->page, val, sizeof(val));
    return text_matches(it->title, q) || text_matches(val, q) || text_matches(it->keywords, q);
}

static void search_apply(void)
{
    if (!g_search_ta && !g_search_results) return;
    const char * q = g_search_ta ? lv_textarea_get_text(g_search_ta) : "";
    bool filtering = q && q[0];
    if (g_root_groups) {
        if (filtering) lv_obj_add_flag(g_root_groups, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(g_root_groups, LV_OBJ_FLAG_HIDDEN);
    }
    if (!g_search_results) return;
    lv_obj_clean(g_search_results);
    if (!filtering) {
        lv_obj_add_flag(g_search_results, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    int matches[SETTING_ITEM_COUNT];
    int shown = 0;
    for (int i = 0; i < SETTING_ITEM_COUNT; i++) {
        if (item_matches(&g_setting_items[i], q)) matches[shown++] = i;
    }

    if (shown == 0) {
        lv_obj_set_height(g_search_results, 196);
        lv_obj_t * empty = shelf_ui_empty_state(g_search_results, 8, "search",
                                                "没有匹配的设置项", "试试搜索「音效」「蓝牙」「亮度」");
        lv_obj_set_x(empty, 0);
    } else {
        lv_obj_set_height(g_search_results, shown * 64);
        for (int i = 0; i < shown; i++) {
            build_setting_row(g_search_results, i * 64, &g_setting_items[matches[i]], i == shown - 1);
        }
    }
    lv_obj_remove_flag(g_search_results, LV_OBJ_FLAG_HIDDEN);
}

static void search_changed_cb(lv_event_t * e)
{
    (void) e;
    search_apply();
}

static void build_group_card(lv_obj_t * parent, int y, int group_index)
{
    const setting_group_t * group = &g_setting_groups[group_index];
    lv_obj_t * card = shelf_ui_card_create(parent, SHELF_MARGIN_X, y, SHELF_CONTENT_W, 86);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(card, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_event_cb(card, group_row_cb, LV_EVENT_SHORT_CLICKED,
                        (void *) (intptr_t) group_index);

    uint32_t bg, fg;
    category_colors(group->cat, &bg, &fg);
    make_cat_badge(card, 18, 25, group->icon, bg, fg);

    /* Title direct child of card (preserves click_label("音频") etc.) */
    lv_obj_t * title = shelf_ui_label(card, group->title, SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(title, 70, 18);

    char live_sub[128];
    format_group_summary(group_index, live_sub, sizeof(live_sub));
    lv_obj_t * sub = shelf_ui_label(card, live_sub[0] ? live_sub : group->subtitle,
                                    SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(sub, 70, 48);
    lv_obj_set_size(sub, 326, 20);
    lv_label_set_long_mode(sub, LV_LABEL_LONG_DOT);

    shelf_ui_icon(card, "chevron_right", SHELF_CONTENT_W - 34, 33, 20, SHELF_COL_ON_SURFACE_MUTED);
}

static void build_root_page(void)
{
    shelf_ui_header_large(g_root, "设置", NULL, NULL, NULL, NULL, NULL);
    g_search_ta = shelf_ui_search_create(g_root, 120, "搜索设置项", 32, search_changed_cb);

    g_set_scroll = shelf_ui_scroll_col(g_root, 0, 188, SHELF_W, SHELF_HOME_SAFE_Y - 188);

    g_search_results = shelf_ui_card_create(g_set_scroll, SHELF_MARGIN_X, 0, SHELF_CONTENT_W, 64);
    lv_obj_add_flag(g_search_results, LV_OBJ_FLAG_HIDDEN);

    g_root_groups = shelf_ui_box(g_set_scroll, 0, 0, SHELF_W, SETTING_GROUP_COUNT * 98 + 20);
    lv_obj_clear_flag(g_root_groups, LV_OBJ_FLAG_CLICKABLE);
    for (int i = 0; i < SETTING_GROUP_COUNT; i++) {
        build_group_card(g_root_groups, i * 98, i);
    }

    lv_obj_update_layout(g_set_scroll);
}

static void build_group_page(int group_index)
{
    if (group_index < 0 || group_index >= SETTING_GROUP_COUNT) {
        build_root_page();
        return;
    }
    const setting_group_t * group = &g_setting_groups[group_index];
    build_header(group->title, group->subtitle);

    lv_obj_t * card = shelf_ui_card_group(g_root, 128, group->count * 64);
    for (int i = 0; i < group->count; i++) {
        build_setting_row(card, i * 64, &g_setting_items[group->items[i]], i == group->count - 1);
    }
}

/* =================================================== Audio DSP Pages */

static void build_eq_page(void)
{
    build_header("音效", "全局十段均衡器 · 单位 dB");
    shelf_eq_ui_build_panel(g_root);
}

static void build_peq_page(void)
{
    build_header("参数均衡", "10 段可调频率 / 增益 / Q 值");
    shelf_fx_ui_build_peq(build_scroll_content());
}

static void build_mseb_page(void)
{
    build_header("MSEB", "10 项音色调节 · 自动切换音色引擎");
    shelf_fx_ui_build_mseb(build_scroll_content());
}

static void build_fx_page(void)
{
    build_header("音质增强", "声场、低音、抗疲劳与淡入淡出");
    shelf_fx_ui_build_master(build_scroll_content());
}

/* =================================================== Audio Output Page */

static void volume_changed_cb(lv_event_t * e)
{
    (void) e;
    if (!g_volume_slider || !g_volume_value) return;
    int v = (int) lv_slider_get_value(g_volume_slider);
    char text[16];
    snprintf(text, sizeof(text), "%d%%", v);
    lv_label_set_text(g_volume_value, text);
    shelf_audioc_command("set_volume %d", v);
}

static const int g_boot_vol_presets[5] = {0, 30, 40, 50, 60};

static void audio_output_refresh(void)
{
    shelf_audioc_state_t st;
    bool ok = shelf_audioc_read_state(&st);
    /* Always default cleanly to 内置音频 (0) when audioc state is unavailable */
    int sel = 0;
    if (ok) {
        if (strcmp(st.output, "usb_dac") == 0) sel = 1;
        else if (strcmp(st.output, "bluetooth") == 0) sel = 2;
        else sel = 0;
    }
    if (sel != g_last_audio_sel) {
        g_last_audio_sel = sel;
        for (int i = 0; i < 3; i++) {
            set_radio_row_state(g_output_rows[i], g_output_checks[i], i == sel);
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
        set_label_changed(g_output_subs[1], text);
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
        set_label_changed(g_output_subs[2], text);
    }
}

static void output_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx > 2) return;
    if (idx == 1) {
        shelf_audioc_state_t st;
        if (!shelf_audioc_read_state(&st) || !st.usb_dac) {
            settings_show_toast("未检测到 USB DAC");
            audio_output_refresh();
            return;
        }
    }
    if (idx == 2) {
        shelf_bt_state_t bt;
        shelf_bt_get_state(&bt);
        if (!bt.audio_connected || bt.dac_mode) {
            settings_show_toast(bt.dac_mode ? "请先关闭蓝牙 DAC 接收模式" : "请先连接蓝牙耳机");
            audio_output_refresh();
            return;
        }
    }
    shelf_audioc_command("set_output %s", g_output_keys[idx]);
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
    for (int i = 0; i < 5; i++) {
        shelf_ui_chip_set_selected(g_boot_vol_chips[i], g_boot_vol_presets[i] == limit);
    }
}

static void build_audio_page(void)
{
    build_header("音频输出", "系统音量、输出路由与听力保护");

    lv_obj_t * sc = build_scroll_content();

    int volume = 60;
    int max_vol = 100;
    int boot_limit = 0;
    shelf_audioc_state_t state;
    if (shelf_audioc_read_state(&state)) {
        if (state.volume >= 0 && state.volume <= 100) volume = state.volume;
        if (state.max_volume >= 50 && state.max_volume <= 100) max_vol = state.max_volume;
        if (state.boot_vol_limit == 0 || (state.boot_vol_limit >= 20 && state.boot_vol_limit <= 80))
            boot_limit = state.boot_vol_limit;
    }

    /* Volume Card */
    lv_obj_t * vol_card = shelf_ui_card_group(sc, 6, 122);
    make_cat_badge(vol_card, 16, 16, "volume_up", SHELF_COL_CAT_AUDIO_BG, SHELF_COL_CAT_AUDIO_FG);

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
        make_cat_badge(row, 16, (row_h - 36) / 2, g_output_icons[i], bg, fg);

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

        g_output_checks[i] = make_radio_check(row, SHELF_CONTENT_W - 40, (row_h - 22) / 2,
                                              SHELF_COL_PRIMARY, false);
        if (i < 2) shelf_ui_divider(row, 66, row_h - 1, SHELF_CONTENT_W - 82, false);
    }

    lv_obj_t * out_hint = shelf_ui_label(sc, "内置 / USB DAC / 蓝牙音量独立记忆 · 切换输出不中断播放",
                                         SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(out_hint, 26, 408);
    lv_obj_set_width(out_hint, SHELF_CONTENT_W - 12);
    lv_label_set_long_mode(out_hint, LV_LABEL_LONG_WRAP);

    /* Volume Protection Card (P1-3) */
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
        set_radio_row_state(g_rgain_rows[i], g_rgain_checks[i], i == sel);
    }
}

static void rgain_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx > 2) return;
    shelf_audio_command("rgain %s", g_rgain_keys[idx]);
    rgain_apply_marks(idx);
}

static void play_autopause_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    bool next = !shelf_ui_switch_get(&g_play_autopause_sw);
    shelf_audioc_set_auto_pause(next);
    shelf_ui_switch_set(&g_play_autopause_sw, next, true);
}

static void play_rescan_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_audio_rescan();
    settings_show_toast("已开始后台重新扫描曲库");
}

static void build_play_page(void)
{
    build_header("播放", "音量平衡、自动暂停与曲库扫描");

    lv_obj_t * sc = build_scroll_content();

    lv_obj_t * desc = shelf_ui_label(sc, "ReplayGain · 按标签自动平衡不同曲目或专辑响度",
                                     SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(desc, 26, 6);

    int sel = 0;
    shelf_audio_state_t st;
    if (shelf_audio_read_state(&st)) {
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

        g_rgain_checks[i] = make_radio_check(row, SHELF_CONTENT_W - 40, (row_h - 22) / 2,
                                             SHELF_COL_PRIMARY, i == sel);
        set_radio_row_state(row, g_rgain_checks[i], i == sel);
        if (i < 2) shelf_ui_divider(row, 20, row_h - 1, SHELF_CONTENT_W - 40, false);
    }

    /* Auto-Pause on Disconnect & Manual Library Rescan (P1-2, P1-7) */
    lv_obj_t * psec = shelf_ui_label(sc, "播放保护与曲库", SHELF_FONT_CAPTION,
                                     SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(psec, 26, 298);

    bool auto_pause = true;
    shelf_audioc_state_t ast;
    if (shelf_audioc_read_state(&ast)) auto_pause = ast.auto_pause_disconnect;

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

    make_cat_badge(rs_row, 16, (pr_h - 36) / 2, "refresh",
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

static void build_artist_page(void)
{
    build_header("歌手", "多位歌手拆分与艺术家分组");

    lv_obj_t * desc = shelf_ui_label(g_root, "按分隔符拆分多位歌手标签（如 A & B、A feat. B）",
                                     SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(desc, 26, 128);

    static const char * const titles[2] = {"拆分歌手", "拆分专辑艺术家"};
    static const char * const subs[2] = {
        "歌手页按拆分后的姓名归类",
        "艺术家页同样拆分专辑艺术家标签",
    };

    const int row_h = 74;
    lv_obj_t * card = shelf_ui_card_group(g_root, 156, row_h * 2);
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

    /* Separator Chips Card (>=44px tall shelf_ui_chip) */
    lv_obj_t * sep_card = shelf_ui_card_group(g_root, 322, 166);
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

    lv_obj_t * hint = shelf_ui_label(g_root,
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
        set_radio_row_state(g_style_rows[i], g_style_checks[i], i == sel);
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

static void build_music_ui_page(void)
{
    build_header("音乐界面", "选择音乐主界面外观");

    lv_obj_t * desc = shelf_ui_label(g_root, "修改后重新进入音乐应用生效",
                                     SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(desc, 26, 128);

    static const char * const subs[3] = {
        "大标题随列表滚动收缩到顶部，留白舒展",
        "彩色推荐卡片与胶囊导航，层次分明",
        "简洁紧凑列表，快速浏览曲库",
    };
    int sel = shelf_music_style_get();
    const int row_h = 84;
    lv_obj_t * card = shelf_ui_card_group(g_root, 156, row_h * SHELF_MUSIC_STYLE_COUNT);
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

        g_style_checks[i] = make_radio_check(row, SHELF_CONTENT_W - 40, (row_h - 22) / 2,
                                             SHELF_COL_PRIMARY, i == sel);
        set_radio_row_state(row, g_style_checks[i], i == sel);
        if (i < SHELF_MUSIC_STYLE_COUNT - 1) {
            shelf_ui_divider(row, 20, row_h - 1, SHELF_CONTENT_W - 40, false);
        }
    }
}

/* =================================================== WPS Layout Page */

static void wps_apply_marks(int sel)
{
    for (int i = 0; i < SHELF_WPS_COUNT; i++) {
        set_radio_row_state(g_wps_rows[i], g_wps_checks[i], i == sel);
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

static void build_wps_page(void)
{
    build_header("播放界面", "选择正在播放 (WPS) 页面布局");

    lv_obj_t * desc = shelf_ui_label(g_root, "每种布局均支持封面与歌词双模式，轻触封面切换歌词",
                                     SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(desc, 26, 128);
    lv_obj_set_width(desc, SHELF_CONTENT_W - 12);
    lv_label_set_long_mode(desc, LV_LABEL_LONG_WRAP);

    int sel = shelf_wps_get();
    const int row_h = 92;
    lv_obj_t * card = shelf_ui_card_group(g_root, 160, row_h * SHELF_WPS_COUNT);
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

        g_wps_checks[i] = make_radio_check(row, SHELF_CONTENT_W - 40, (row_h - 22) / 2,
                                           SHELF_COL_PRIMARY, i == sel);
        set_radio_row_state(row, g_wps_checks[i], i == sel);
        if (i < SHELF_WPS_COUNT - 1) {
            shelf_ui_divider(row, 20, row_h - 1, SHELF_CONTENT_W - 40, false);
        }
    }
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
    settings_show_toast(next ? "按键已锁定 (HOLD)" : "已解除按键锁定");
}

static void build_keys_page(void)
{
    build_header("按键设置", "熄屏盲操、口袋锁定与物理按键映射");

    lv_obj_t * sc = build_scroll_content();
    const shelf_keys_config_t * cfg = shelf_keys_config();

    /* Screen-Off Blind Ops & Pocket HOLD card (P0-6) */
    int y = 6;
    lv_obj_t * off_hdr = shelf_ui_label(sc, "熄屏按键响应", SHELF_FONT_CAPTION, SHELF_COL_PRIMARY);
    lv_obj_set_pos(off_hdr, 26, y);
    y += 22;

    const int sw_row_h = 68;
    lv_obj_t * off_card = shelf_ui_card_group(sc, y, sw_row_h * 3);

    /* Row 0: Volume keys while screen off */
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

    /* Row 1: Play / Next / Prev keys while screen off */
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

    /* Row 2: Pocket HOLD lock */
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

/* =================================================== Wi-Fi Page */

static void wifi_close_modal(void)
{
    if (g_wifi_modal) {
        lv_obj_delete(g_wifi_modal);
        g_wifi_modal = NULL;
    }
    g_wifi_modal_input = NULL;
    g_wifi_pending_ssid[0] = '\0';
    shelf_ime_hide();
}

static void wifi_modal_cancel_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    wifi_close_modal();
}

static void wifi_modal_connect_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    const char * pass = g_wifi_modal_input ? lv_textarea_get_text(g_wifi_modal_input) : "";
    char ssid[33];
    snprintf(ssid, sizeof(ssid), "%s", g_wifi_pending_ssid);
    wifi_close_modal();
    if (ssid[0]) shelf_wifi_connect(ssid, pass && pass[0] ? pass : NULL);
}

static void wifi_open_modal(const char * ssid)
{
    wifi_close_modal();
    snprintf(g_wifi_pending_ssid, sizeof(g_wifi_pending_ssid), "%s", ssid ? ssid : "");
    char title[80];
    snprintf(title, sizeof(title), "连接 %s", ssid ? ssid : "");
    g_wifi_modal = shelf_ui_input_dialog(g_root, title, "WiFi 密码（开放网络留空）",
                                         NULL, 64, &g_wifi_modal_input,
                                         wifi_modal_connect_cb, wifi_modal_cancel_cb, NULL);
    if (g_wifi_modal_input) shelf_ime_show(g_wifi_modal_input);
}

static void wifi_toggle_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_wifi_state_t st;
    shelf_wifi_get_state(&st);
    if (!st.busy) shelf_wifi_set_enabled(!st.enabled);
}

static void wifi_scan_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_wifi_scan();
}

static void wifi_disconnect_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_wifi_disconnect();
}

static void wifi_forget_confirm_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    confirm_close_modal();
    shelf_wifi_forget_current();
    settings_show_toast("已忘记当前网络");
}

static void wifi_forget_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_wifi_state_t st;
    shelf_wifi_get_state(&st);
    if (!st.associated || st.busy) return;

    confirm_close_modal();
    char body[160];
    snprintf(body, sizeof(body),
             "将移除已保存的网络「%s」，下次连接需重新输入密码。",
             st.ssid[0] ? st.ssid : "当前网络");
    g_confirm_modal = shelf_ui_confirm_dialog(g_root, "忘记网络？", body, "忘记", true,
                                              wifi_forget_confirm_cb, confirm_cancel_cb, NULL);
}

static void wifi_ap_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_wifi_ui.ap_count) return;
    const shelf_wifi_ap_t * ap = &g_wifi_ui.aps[idx];
    if (g_wifi_ui.associated && strcmp(g_wifi_ui.ssid, ap->ssid) == 0) {
        shelf_wifi_disconnect();
        return;
    }
    if (ap->saved && ap->saved_id >= 0) {
        shelf_wifi_connect_saved(ap->saved_id);
        return;
    }
    if (ap->secured) wifi_open_modal(ap->ssid);
    else shelf_wifi_connect(ap->ssid, NULL);
}

static const char * wifi_signal_text(int level)
{
    if (level >= 4) return "信号很强";
    if (level == 3) return "信号良好";
    if (level == 2) return "信号一般";
    if (level == 1) return "信号较弱";
    return "信号弱";
}

static uint32_t wifi_calc_sig(const shelf_wifi_state_t * st)
{
    uint32_t h = 2166136261u;
#define WIFI_MIX(v) do { h ^= (uint32_t) (v); h *= 16777619u; } while (0)
    WIFI_MIX(st->enabled); WIFI_MIX(st->associated); WIFI_MIX(st->busy);
    WIFI_MIX(st->scanning); WIFI_MIX(st->ap_count); WIFI_MIX(st->saved_count);
    for (int i = 0; i < st->ap_count; i++) {
        for (const char * p = st->aps[i].ssid; *p; p++) WIFI_MIX((unsigned char) *p);
        WIFI_MIX(st->aps[i].signal); WIFI_MIX(st->aps[i].secured); WIFI_MIX(st->aps[i].saved);
    }
    for (const char * p = st->ssid; *p; p++) WIFI_MIX((unsigned char) *p);
#undef WIFI_MIX
    return h;
}

static void wifi_refresh_ui(bool force)
{
    if (!g_wifi_switch.hit) return;
    shelf_wifi_state_t st;
    shelf_wifi_get_state(&st);
    g_wifi_ui = st;

    if (force || shelf_ui_switch_get(&g_wifi_switch) != st.enabled) {
        shelf_ui_switch_set(&g_wifi_switch, st.enabled, !force);
    }
    if (g_wifi_sub_lbl) {
        set_label_changed(g_wifi_sub_lbl,
                          st.busy ? "处理中…" :
                          st.associated ? "wlan0 · 已连接" :
                          st.enabled ? "wlan0 · 2.4G / 5G" : "wlan0 · 已关闭");
    }
    if (g_wifi_status_lbl) {
        char buf[160];
        if (st.associated) {
            const char * sig = st.signal >= 3 ? "强" : st.signal >= 1 ? "中" : "弱";
            snprintf(buf, sizeof(buf), "已连接 %s · 信号%s%s%s",
                     st.ssid, sig, st.ip[0] ? " · IP " : "", st.ip);
        } else if (st.enabled) {
            snprintf(buf, sizeof(buf), "WiFi 已开启，未连接热点");
        } else {
            snprintf(buf, sizeof(buf), "WiFi 已关闭");
        }
        set_label_changed(g_wifi_status_lbl, buf);
    }
    if (g_wifi_hint_lbl) {
        const char * msg = st.message[0] ? st.message :
                           st.scanning ? "正在扫描附近 WiFi…" :
                           st.busy ? "请稍候…" : "点击网络名称连接；已保存网络可免密重连";
        set_label_changed(g_wifi_hint_lbl, msg);
    }

    /* Disable destructive / disconnect actions when no WiFi network is connected (P0-7) */
    if (g_wifi_scan_btn) shelf_ui_set_disabled(g_wifi_scan_btn, !st.enabled || st.busy);
    if (g_wifi_disconnect_btn) shelf_ui_set_disabled(g_wifi_disconnect_btn, !st.associated || st.busy);
    if (g_wifi_forget_btn) shelf_ui_set_disabled(g_wifi_forget_btn, !st.associated || st.busy);

    uint32_t sig = wifi_calc_sig(&st);
    if (!force && sig == g_wifi_sig) return;
    g_wifi_sig = sig;
    if (!g_wifi_list) return;
    lv_obj_clean(g_wifi_list);

    int total_rows = st.ap_count;
    for (int s = 0; s < st.saved_count; s++) {
        bool in_scan = false;
        for (int i = 0; i < st.ap_count; i++)
            if (strcmp(st.aps[i].ssid, st.saved[s].ssid) == 0) in_scan = true;
        if (!in_scan) total_rows++;
    }

    if (total_rows == 0) {
        lv_obj_t * empty = shelf_ui_empty_state(
            g_wifi_list, 28, st.enabled ? "wifi" : "wifi_off",
            st.enabled ? (st.scanning ? "正在扫描附近网络…" : "暂无可用网络") : "WiFi 已关闭",
            st.enabled ? "点击上方「扫描」搜索附近热点" : "开启 WiFi 后即可扫描连接热点");
        lv_obj_set_x(empty, 0);
        return;
    }

    const int row_h = 68;
    lv_obj_t * card = shelf_ui_card_create(g_wifi_list, 0, 0, SHELF_CONTENT_W, total_rows * row_h);
    int idx_row = 0;

    for (int i = 0; i < st.ap_count; i++) {
        const shelf_wifi_ap_t * ap = &st.aps[i];
        bool cur = st.associated && strcmp(st.ssid, ap->ssid) == 0;
        lv_obj_t * row = shelf_ui_box(card, 0, idx_row * row_h, SHELF_CONTENT_W, row_h);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_GESTURE_BUBBLE);
        if (cur) {
            lv_obj_set_style_bg_color(row, lv_color_hex(SHELF_COL_ROW_SEL_TEAL), 0);
            lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        }
        lv_obj_add_style(row, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        lv_obj_add_event_cb(row, wifi_ap_clicked_cb, LV_EVENT_SHORT_CLICKED,
                            (void *) (intptr_t) i);

        make_cat_badge(row, 14, (row_h - 36) / 2, cur ? "wifi_fill" : "wifi",
                       cur ? SHELF_COL_SECONDARY_CONTAINER : SHELF_COL_SURFACE_LOW,
                       cur ? SHELF_COL_SECONDARY : SHELF_COL_ON_SURFACE_VARIANT);

        lv_obj_t * name = shelf_ui_label(row, ap->ssid, SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
        lv_obj_set_pos(name, 62, 13);
        lv_obj_set_size(name, 266, 20);
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);

        char sub[96];
        snprintf(sub, sizeof(sub), "%s · %s%s", wifi_signal_text(ap->signal),
                 ap->secured ? "加密" : "开放", ap->saved ? " · 已保存" : "");
        lv_obj_t * sl = shelf_ui_label(row, sub, SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(sl, 62, 39);
        lv_obj_set_size(sl, 266, 18);
        lv_label_set_long_mode(sl, LV_LABEL_LONG_DOT);

        lv_obj_t * badge = shelf_ui_badge(row, cur ? "已连接" : "连接",
                                          cur ? SHELF_COL_SECONDARY : SHELF_COL_SURFACE_LOW,
                                          cur ? SHELF_COL_ON_SECONDARY : SHELF_COL_ON_SURFACE_VARIANT);
        lv_obj_align(badge, LV_ALIGN_RIGHT_MID, -16, 0);

        if (idx_row < total_rows - 1) {
            shelf_ui_divider(row, 62, row_h - 1, SHELF_CONTENT_W - 78, false);
        }
        idx_row++;
    }

    for (int s = 0; s < st.saved_count; s++) {
        bool in_scan = false;
        for (int i = 0; i < st.ap_count; i++)
            if (strcmp(st.aps[i].ssid, st.saved[s].ssid) == 0) in_scan = true;
        if (in_scan) continue;

        lv_obj_t * row = shelf_ui_box(card, 0, idx_row * row_h, SHELF_CONTENT_W, row_h);
        make_cat_badge(row, 14, (row_h - 36) / 2, "wifi",
                       SHELF_COL_SURFACE_LOW, SHELF_COL_ON_SURFACE_MUTED);

        lv_obj_t * name = shelf_ui_label(row, st.saved[s].ssid, SHELF_FONT_BODY,
                                         SHELF_COL_ON_SURFACE_VARIANT);
        lv_obj_set_pos(name, 62, 13);
        lv_obj_t * sl = shelf_ui_label(row, "已保存网络 · 当前不在范围内",
                                       SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(sl, 62, 39);

        if (idx_row < total_rows - 1) {
            shelf_ui_divider(row, 62, row_h - 1, SHELF_CONTENT_W - 78, false);
        }
        idx_row++;
    }

    shelf_ui_box(g_wifi_list, 0, total_rows * row_h + 12, 1, 20);
}

static void build_wifi_page(void)
{
    build_header("无线网络", "WiFi 连接与热点管理");

    lv_obj_t * toggle = shelf_ui_box(g_root, SHELF_MARGIN_X, 128, SHELF_CONTENT_W, 68);
    lv_obj_add_style(toggle, &g_shelf_styles.card_md, 0);
    lv_obj_add_style(toggle, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_flag(toggle, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(toggle, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(toggle, wifi_toggle_cb, LV_EVENT_SHORT_CLICKED, NULL);

    make_cat_badge(toggle, 16, 16, "wifi", SHELF_COL_CAT_CONNECT_BG, SHELF_COL_CAT_CONNECT_FG);
    lv_obj_t * t1 = shelf_ui_label(toggle, "WiFi", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(t1, 64, 13);
    g_wifi_sub_lbl = shelf_ui_label(toggle, "wlan0 · 2.4G / 5G", SHELF_FONT_CAPTION,
                                    SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(g_wifi_sub_lbl, 64, 39);

    shelf_ui_switch_create(&g_wifi_switch, toggle, SHELF_CONTENT_W - 56 - 12, 10,
                           false, SHELF_COL_SECONDARY, wifi_toggle_cb, NULL);

    g_wifi_status_lbl = shelf_ui_label(g_root, "WiFi 已关闭", SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(g_wifi_status_lbl, 26, 208);
    lv_obj_set_size(g_wifi_status_lbl, SHELF_CONTENT_W - 12, 22);
    lv_label_set_long_mode(g_wifi_status_lbl, LV_LABEL_LONG_DOT);

    /* Action buttons (>=44px tall, crisp contrast) */
    g_wifi_scan_btn = shelf_ui_button(g_root, 20, 240, 152, 44, SHELF_BTN_FILLED,
                                      "refresh", "扫描 WiFi", wifi_scan_cb, NULL);
    g_wifi_disconnect_btn = shelf_ui_button(g_root, 182, 240, 114, 44, SHELF_BTN_SECONDARY,
                                            NULL, "断开", wifi_disconnect_cb, NULL);
    g_wifi_forget_btn = shelf_ui_button(g_root, 306, 240, 154, 44, SHELF_BTN_OUTLINED,
                                        NULL, "忘记网络", wifi_forget_cb, NULL);

    g_wifi_hint_lbl = shelf_ui_label(g_root, "", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(g_wifi_hint_lbl, 26, 296);
    lv_obj_set_size(g_wifi_hint_lbl, SHELF_CONTENT_W - 12, 18);
    lv_label_set_long_mode(g_wifi_hint_lbl, LV_LABEL_LONG_DOT);

    g_wifi_list = shelf_ui_scroll_col(g_root, SHELF_MARGIN_X, 322,
                                      SHELF_CONTENT_W, SHELF_HOME_SAFE_Y - 322);

    g_wifi_sig = 0;
    wifi_refresh_ui(true);
}

/* =================================================== Bluetooth & BT DAC */

static void bt_toggle_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_bt_state_t st;
    shelf_bt_get_state(&st);
    if (!st.busy) shelf_bt_set_enabled(!st.enabled);
}

static void bt_dac_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_bt_state_t st;
    shelf_bt_get_state(&st);
    if (st.busy) return;
    if (!st.dac_mode && !st.enabled) return;
    shelf_bt_set_dac_mode(!st.dac_mode);
}

static void bt_transmit_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_bt_state_t st;
    shelf_bt_get_state(&st);
    if (st.busy || st.dac_mode) return;
    bool on = st.transmit_enabled || st.transmit_active;
    shelf_bt_set_transmit(!on);
}

static void bt_dac_prev_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_bt_dac_control(-1);
}

static void bt_dac_toggle_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_bt_dac_control(0);
}

static void bt_dac_next_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_bt_dac_control(1);
}

static void bt_scan_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_bt_scan();
}

static void bt_dev_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_bt_ui.dev_count) return;
    shelf_bt_device_action(g_bt_ui.devs[idx].mac);
}

static void bt_remove_confirm_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    char mac[18];
    snprintf(mac, sizeof(mac), "%s", g_bt_pending_remove_mac);
    confirm_close_modal();
    if (mac[0]) {
        shelf_bt_remove_device(mac);
        settings_show_toast("已取消设备配对");
    }
}

static void bt_dev_remove_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_bt_ui.dev_count) return;
    const shelf_bt_dev_t * d = &g_bt_ui.devs[idx];
    if (!d->paired) return;

    confirm_close_modal();
    snprintf(g_bt_pending_remove_mac, sizeof(g_bt_pending_remove_mac), "%s", d->mac);
    char body[160];
    snprintf(body, sizeof(body),
             "将取消与「%s」的配对记录，下次使用需重新配对。",
             d->name[0] ? d->name : d->mac);
    g_confirm_modal = shelf_ui_confirm_dialog(g_root, "取消配对？", body, "取消配对", true,
                                              bt_remove_confirm_cb, confirm_cancel_cb, NULL);
}

static uint32_t bt_calc_sig(const shelf_bt_state_t * st)
{
    uint32_t h = 2166136261u;
#define BT_MIX(v) do { h ^= (uint32_t) (v); h *= 16777619u; } while (0)
    BT_MIX(st->enabled); BT_MIX(st->busy); BT_MIX(st->dac_mode);
    BT_MIX(st->scanning); BT_MIX(st->connected); BT_MIX(st->audio_connected);
    BT_MIX(st->dac_receiving); BT_MIX(st->dev_count);
    BT_MIX(st->transmit_enabled); BT_MIX(st->transmit_active);
    for (const char * p = st->conn_mac; *p; p++) BT_MIX((unsigned char) *p);
    for (int i = 0; i < st->dev_count; i++) {
        for (const char * p = st->devs[i].mac; *p; p++) BT_MIX((unsigned char) *p);
        BT_MIX(st->devs[i].paired); BT_MIX(st->devs[i].connected); BT_MIX(st->devs[i].rssi);
    }
#undef BT_MIX
    return h;
}

static void bt_update_art(const char * path)
{
    if (!g_bt_art_img) return;
    if (!path) path = "";
    if (strcmp(path, g_bt_art_shown) == 0) return;
    snprintf(g_bt_art_shown, sizeof(g_bt_art_shown), "%s", path);
    lv_obj_add_flag(g_bt_art_img, LV_OBJ_FLAG_HIDDEN);
    if (g_bt_art_ph) lv_obj_clear_flag(g_bt_art_ph, LV_OBJ_FLAG_HIDDEN);
    bt_free_art_pixels();
    if (!path[0]) return;
    if (shelf_cover_is_jpeg_file(path)) {
        uint16_t * px = (uint16_t *) malloc(92 * 92 * sizeof(uint16_t));
        if (!px) return;
        if (!shelf_cover_decode_jpeg_file(path, 92, px)) {
            free(px);
            return;
        }
        g_bt_art_pixels = px;
        memset(&g_bt_art_dsc, 0, sizeof(g_bt_art_dsc));
        g_bt_art_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
        g_bt_art_dsc.header.cf = LV_COLOR_FORMAT_RGB565;
        g_bt_art_dsc.header.w = 92;
        g_bt_art_dsc.header.h = 92;
        g_bt_art_dsc.header.stride = 92 * 2;
        g_bt_art_dsc.data_size = 92 * 92 * 2;
        g_bt_art_dsc.data = (const uint8_t *) g_bt_art_pixels;
        lv_image_set_src(g_bt_art_img, &g_bt_art_dsc);
        lv_image_set_inner_align(g_bt_art_img, LV_IMAGE_ALIGN_DEFAULT);
    } else {
        char src[224];
        if (snprintf(src, sizeof(src), "S:%s", path) >= (int) sizeof(src)) return;
        lv_image_set_src(g_bt_art_img, src);
        lv_image_set_inner_align(g_bt_art_img, LV_IMAGE_ALIGN_COVER);
    }
    lv_obj_clear_flag(g_bt_art_img, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_bt_art_img);
    if (g_bt_art_ph) lv_obj_add_flag(g_bt_art_ph, LV_OBJ_FLAG_HIDDEN);
}

static void bt_layout_now_card(bool show_now, bool dac_connected)
{
    int base_y = 240;
    if (g_bt_now_card) {
        if (show_now) lv_obj_remove_flag(g_bt_now_card, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_bt_now_card, LV_OBJ_FLAG_HIDDEN);
    }
    int scan_y = show_now ? (base_y + 188) : base_y;
    /* Hide [扫描设备] and empty-state card whenever a BT DAC peer is active/connected (P0-2) */
    if (g_bt_scan_row) {
        lv_obj_set_y(g_bt_scan_row, scan_y);
        if (dac_connected) lv_obj_add_flag(g_bt_scan_row, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(g_bt_scan_row, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_bt_list) {
        lv_obj_set_y(g_bt_list, scan_y + 56);
        if (dac_connected) lv_obj_add_flag(g_bt_list, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(g_bt_list, LV_OBJ_FLAG_HIDDEN);
    }
}

static void bt_refresh_ui(bool force)
{
    if (!g_bt_switch.hit) return;
    shelf_bt_state_t st;
    shelf_bt_get_state(&st);
    g_bt_ui = st;

    bool tx_on = !st.dac_mode && (st.transmit_enabled || st.transmit_active);
    if (force || shelf_ui_switch_get(&g_bt_switch) != st.enabled) {
        shelf_ui_switch_set(&g_bt_switch, st.enabled, !force);
    }
    if (force || shelf_ui_switch_get(&g_bt_dac_switch) != st.dac_mode) {
        shelf_ui_switch_set(&g_bt_dac_switch, st.dac_mode, !force);
    }
    if (force || shelf_ui_switch_get(&g_bt_tx_switch) != tx_on) {
        shelf_ui_switch_set(&g_bt_tx_switch, tx_on, !force);
    }

    if (g_bt_transmit_sub) {
        char sub[128];
        if (st.dac_mode)
            snprintf(sub, sizeof(sub), "DAC 接收模式中暂不可用");
        else if (st.transmit_active)
            snprintf(sub, sizeof(sub), "正在发射到：%s",
                     st.conn_name[0] ? st.conn_name : st.conn_mac);
        else if (st.transmit_enabled && !st.audio_connected)
            snprintf(sub, sizeof(sub), "等待连接蓝牙耳机 / 音箱后自动输出");
        else
            snprintf(sub, sizeof(sub), "输出本地音乐到蓝牙耳机 / 音箱");
        set_label_changed(g_bt_transmit_sub, sub);
    }

    if (g_bt_status_lbl) {
        char buf[192];
        if (st.dac_mode) {
            if (st.dac_receiving) {
                snprintf(buf, sizeof(buf), "蓝牙 DAC 正在接收%s%s",
                         st.conn_name[0] ? "：" : "", st.conn_name[0] ? st.conn_name : st.dac_mac);
            } else {
                snprintf(buf, sizeof(buf), "蓝牙 DAC 已开启 · 在手机上连接 Shelf BT DAC");
            }
        } else if (st.transmit_active) {
            snprintf(buf, sizeof(buf), "蓝牙发射中：正在输出到 %s",
                     st.conn_name[0] ? st.conn_name : st.conn_mac);
        } else if (st.transmit_enabled && !st.audio_connected) {
            snprintf(buf, sizeof(buf), "蓝牙发射待连接：请扫描并连接耳机 / 音箱");
        } else if (st.audio_connected) {
            snprintf(buf, sizeof(buf), "蓝牙音频已连接：%s",
                     st.conn_name[0] ? st.conn_name : st.conn_mac);
        } else if (st.connected) {
            snprintf(buf, sizeof(buf), "已连接设备：%s（未建立音频输出）",
                     st.conn_name[0] ? st.conn_name : st.conn_mac);
        } else if (st.enabled) {
            snprintf(buf, sizeof(buf), "蓝牙已开启，未连接音频设备");
        } else {
            snprintf(buf, sizeof(buf), "蓝牙已关闭");
        }
        set_label_changed(g_bt_status_lbl, buf);
    }

    if (g_bt_hint_lbl) {
        const char * msg = st.message[0] ? st.message :
                           st.busy ? "请稍候…" :
                           st.scanning ? "正在扫描附近蓝牙设备…" :
                           st.enabled && !st.dac_mode ? "点设备进行配对或连接" :
                           st.enabled && st.dac_mode ? "经本机 DAC 播放手机音频" :
                           "开启蓝牙后可扫描设备";
        set_label_changed(g_bt_hint_lbl, msg);
    }

    bool show_now = st.dac_mode;
    bool dac_connected = st.dac_mode && (st.dac_receiving || st.connected);
    if (g_bt_scan_btn) {
        shelf_ui_set_disabled(g_bt_scan_btn, !st.enabled || st.dac_mode || st.busy);
    }
    if (show_now != g_bt_now_shown || dac_connected != g_bt_dac_connected_shown || force) {
        g_bt_now_shown = show_now;
        g_bt_dac_connected_shown = dac_connected;
        bt_layout_now_card(show_now, dac_connected);
    }
    if (show_now) {
        char text[192];
        const char * peer = st.conn_name[0] ? st.conn_name : st.dac_mac;
        if (st.dac_receiving || st.connected || peer[0])
            snprintf(text, sizeof(text), "接收自：%s", peer[0] ? peer : "等待手机连接");
        else
            snprintf(text, sizeof(text), "蓝牙 DAC · 等待手机连接");
        set_label_changed(g_bt_now_source, text);
        set_label_changed(g_bt_now_title,
                          st.dac_title[0] ? st.dac_title : "等待手机播放音乐");
        if (g_bt_now_sub) {
            if (st.dac_artist[0] || st.dac_album[0]) {
                snprintf(text, sizeof(text), "%s%s%s", st.dac_artist,
                         st.dac_artist[0] && st.dac_album[0] ? " · " : "", st.dac_album);
            } else if (st.dac_phone_control) {
                snprintf(text, sizeof(text), "在手机上播放音乐可显示歌曲信息与封面");
            } else {
                snprintf(text, sizeof(text), "等待手机 AVRCP 媒体信息…");
            }
            set_label_changed(g_bt_now_sub, text);
        }
        set_label_changed(g_bt_now_play_lbl,
                          strcmp(st.dac_status, "playing") == 0 ? "暂停" : "播放");
        bt_update_art(st.dac_art_path);
    } else {
        bt_update_art("");
    }

    uint32_t sig = bt_calc_sig(&st);
    if (!force && sig == g_bt_sig) return;
    g_bt_sig = sig;
    if (!g_bt_list) return;
    lv_obj_clean(g_bt_list);

    if (st.dev_count == 0) {
        const char * msg = st.dac_mode ? "DAC 接收模式中" :
                           st.enabled ? (st.scanning ? "正在扫描附近蓝牙设备…" : "暂无附近设备") : "蓝牙已关闭";
        const char * sub = st.dac_mode ? "请在手机蓝牙列表选择 Shelf BT DAC" :
                           st.enabled ? "点击「扫描设备」搜索耳机或音箱" : "开启蓝牙后可配对管理设备";
        lv_obj_set_height(g_bt_list, 200);
        lv_obj_t * empty = shelf_ui_empty_state(g_bt_list, 8, "bluetooth", msg, sub);
        lv_obj_set_x(empty, 0);
        return;
    }

    const int row_h = 68;
    int list_h = st.dev_count * row_h;
    lv_obj_set_height(g_bt_list, list_h + 24);
    lv_obj_t * card = shelf_ui_card_create(g_bt_list, 0, 0, SHELF_CONTENT_W, list_h);

    for (int i = 0; i < st.dev_count; i++) {
        const shelf_bt_dev_t * d = &st.devs[i];
        lv_obj_t * row = shelf_ui_box(card, 0, i * row_h, SHELF_CONTENT_W, row_h);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_GESTURE_BUBBLE);
        if (d->connected) {
            lv_obj_set_style_bg_color(row, lv_color_hex(SHELF_COL_ROW_SEL_TEAL), 0);
            lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        }
        lv_obj_add_style(row, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        lv_obj_add_event_cb(row, bt_dev_clicked_cb, LV_EVENT_SHORT_CLICKED,
                            (void *) (intptr_t) i);

        make_cat_badge(row, 14, (row_h - 36) / 2,
                       d->connected ? "bluetooth_connected" : "bluetooth",
                       d->connected ? SHELF_COL_SECONDARY_CONTAINER : SHELF_COL_SURFACE_LOW,
                       d->connected ? SHELF_COL_SECONDARY : SHELF_COL_ON_SURFACE_VARIANT);

        lv_obj_t * name = shelf_ui_label(row, d->name[0] ? d->name : d->mac,
                                         SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
        lv_obj_set_pos(name, 62, 13);
        lv_obj_set_size(name, d->paired ? 236 : 284, 20);
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);

        char sub[96];
        snprintf(sub, sizeof(sub), "%s · %s", d->mac,
                 d->connected ? "已连接" : d->paired ? "已配对" : "未配对");
        lv_obj_t * sl = shelf_ui_label(row, sub, SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(sl, 62, 39);
        lv_obj_set_size(sl, d->paired ? 236 : 284, 18);
        lv_label_set_long_mode(sl, LV_LABEL_LONG_DOT);

        lv_obj_t * act = shelf_ui_badge(row,
                                        d->connected ? "断开" : d->paired ? "连接" : "配对",
                                        d->connected ? SHELF_COL_SECONDARY : SHELF_COL_SURFACE_LOW,
                                        d->connected ? SHELF_COL_ON_SECONDARY : SHELF_COL_ON_SURFACE_VARIANT);
        lv_obj_align(act, LV_ALIGN_RIGHT_MID, d->paired ? -68 : -16, 0);

        if (d->paired) {
            lv_obj_t * rm = shelf_ui_button(row, SHELF_CONTENT_W - 56, (row_h - 48) / 2, 48, 48,
                                            SHELF_BTN_ICON_TONAL, NULL, NULL,
                                            bt_dev_remove_cb, (void *) (intptr_t) i);
            shelf_ui_icon(rm, "delete", 13, 13, 22, SHELF_COL_ERROR);
        }

        if (i < st.dev_count - 1) {
            shelf_ui_divider(row, 62, row_h - 1, SHELF_CONTENT_W - 78, false);
        }
    }
}

static void build_bt_page(void)
{
    build_header("蓝牙", "连接、蓝牙发射与蓝牙 DAC 接收");

    lv_obj_t * sc = build_scroll_content();

    /* Grouped Porcelain Switch Card (3 rows x 64px = 192px) */
    const int row_h = 64;
    lv_obj_t * card = shelf_ui_card_group(sc, 6, row_h * 3);

    /* Row 0: Bluetooth master switch */
    lv_obj_t * r0 = shelf_ui_box(card, 0, 0, SHELF_CONTENT_W, row_h);
    lv_obj_add_flag(r0, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(r0, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(r0, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_event_cb(r0, bt_toggle_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_t * t1 = shelf_ui_label(r0, "蓝牙", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(t1, 18, 11);
    lv_obj_t * t2 = shelf_ui_label(r0, "扫描、配对与管理蓝牙设备", SHELF_FONT_CAPTION,
                                   SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(t2, 18, 37);
    shelf_ui_switch_create(&g_bt_switch, r0, SHELF_CONTENT_W - 56 - 12, 8,
                           false, SHELF_COL_SECONDARY, bt_toggle_cb, NULL);
    shelf_ui_divider(r0, 18, row_h - 1, SHELF_CONTENT_W - 36, false);

    /* Row 1: Bluetooth DAC Receiver */
    lv_obj_t * r1 = shelf_ui_box(card, 0, row_h, SHELF_CONTENT_W, row_h);
    lv_obj_add_flag(r1, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(r1, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(r1, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_event_cb(r1, bt_dac_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_t * d1 = shelf_ui_label(r1, "蓝牙 DAC（接收模式）", SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(d1, 18, 12);
    lv_obj_t * d2 = shelf_ui_label(r1, "手机连接本机，经本机 DAC 解码播放", SHELF_FONT_CAPTION,
                                   SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(d2, 18, 36);
    shelf_ui_switch_create(&g_bt_dac_switch, r1, SHELF_CONTENT_W - 56 - 12, 8,
                           false, SHELF_COL_SECONDARY, bt_dac_cb, NULL);
    shelf_ui_divider(r1, 18, row_h - 1, SHELF_CONTENT_W - 36, false);

    /* Row 2: Bluetooth Transmit */
    lv_obj_t * r2 = shelf_ui_box(card, 0, row_h * 2, SHELF_CONTENT_W, row_h);
    lv_obj_add_flag(r2, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(r2, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(r2, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_event_cb(r2, bt_transmit_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_t * x1 = shelf_ui_label(r2, "蓝牙发射（耳机 / 音箱）", SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(x1, 18, 12);
    g_bt_transmit_sub = shelf_ui_label(r2, "输出本地音乐到蓝牙耳机 / 音箱", SHELF_FONT_CAPTION,
                                       SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(g_bt_transmit_sub, 18, 36);
    lv_obj_set_size(g_bt_transmit_sub, 336, 18);
    lv_label_set_long_mode(g_bt_transmit_sub, LV_LABEL_LONG_DOT);
    shelf_ui_switch_create(&g_bt_tx_switch, r2, SHELF_CONTENT_W - 56 - 12, 8,
                           false, SHELF_COL_SECONDARY, bt_transmit_cb, NULL);

    /* Live status line */
    g_bt_status_lbl = shelf_ui_label(sc, "蓝牙已关闭", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_set_pos(g_bt_status_lbl, 26, 208);
    lv_obj_set_size(g_bt_status_lbl, SHELF_CONTENT_W - 12, 20);
    lv_label_set_long_mode(g_bt_status_lbl, LV_LABEL_LONG_DOT);

    /* BT DAC Now-Playing Card (with >=48px transport controls!) */
    g_bt_now_card = shelf_ui_card_group(sc, 236, 178);

    lv_obj_t * cover = shelf_ui_box(g_bt_now_card, 16, 16, 92, 92);
    lv_obj_set_style_bg_color(cover, lv_color_hex(SHELF_COL_SURFACE_LOW), 0);
    lv_obj_set_style_bg_opa(cover, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(cover, 14, 0);
    lv_obj_set_style_border_width(cover, 1, 0);
    lv_obj_set_style_border_color(cover, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);
    lv_obj_set_style_clip_corner(cover, true, 0);

    g_bt_art_img = lv_image_create(cover);
    lv_obj_set_pos(g_bt_art_img, 0, 0);
    lv_obj_set_size(g_bt_art_img, 92, 92);
    lv_image_set_inner_align(g_bt_art_img, LV_IMAGE_ALIGN_COVER);
    lv_obj_clear_flag(g_bt_art_img, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(g_bt_art_img, LV_OBJ_FLAG_HIDDEN);

    g_bt_art_ph = shelf_ui_icon(cover, "music_note", 30, 30, 32, SHELF_COL_ON_SURFACE_MUTED);

    g_bt_now_source = shelf_ui_label(g_bt_now_card, "接收自：等待手机连接", SHELF_FONT_CAPTION,
                                     SHELF_COL_SECONDARY);
    lv_obj_set_pos(g_bt_now_source, 122, 16);
    lv_obj_set_size(g_bt_now_source, 302, 18);
    lv_label_set_long_mode(g_bt_now_source, LV_LABEL_LONG_DOT);

    g_bt_now_title = shelf_ui_label(g_bt_now_card, "等待手机播放音乐", SHELF_FONT_BODY_LG,
                                    SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(g_bt_now_title, 122, 40);
    lv_obj_set_size(g_bt_now_title, 302, 24);
    lv_label_set_long_mode(g_bt_now_title, LV_LABEL_LONG_DOT);

    g_bt_now_sub = shelf_ui_label(g_bt_now_card, "等待手机 AVRCP 媒体信息…", SHELF_FONT_CAPTION,
                                  SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(g_bt_now_sub, 122, 70);
    lv_obj_set_size(g_bt_now_sub, 302, 18);
    lv_label_set_long_mode(g_bt_now_sub, LV_LABEL_LONG_DOT);

    /* Three generous 48px-tall transport buttons: SECONDARY / TONAL / SECONDARY */
    shelf_ui_button(g_bt_now_card, 16, 118, 128, SHELF_TOUCH_MIN,
                    SHELF_BTN_SECONDARY, "skip_previous", "上一曲", bt_dac_prev_cb, NULL);

    lv_obj_t * play_btn = shelf_ui_button(g_bt_now_card, 156, 118, 128, SHELF_TOUCH_MIN,
                                          SHELF_BTN_TONAL, NULL, "播放", bt_dac_toggle_cb, NULL);
    g_bt_now_play_lbl = lv_obj_get_child(play_btn, 0);

    shelf_ui_button(g_bt_now_card, 296, 118, 128, SHELF_TOUCH_MIN,
                    SHELF_BTN_SECONDARY, "skip_next", "下一曲", bt_dac_next_cb, NULL);

    /* Scan button + hint row */
    g_bt_scan_row = shelf_ui_box(sc, SHELF_MARGIN_X, 240, SHELF_CONTENT_W, 48);
    g_bt_scan_btn = shelf_ui_button(g_bt_scan_row, 0, 0, 146, 44, SHELF_BTN_FILLED,
                                    "refresh", "扫描设备", bt_scan_cb, NULL);

    g_bt_hint_lbl = shelf_ui_label(g_bt_scan_row, "", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(g_bt_hint_lbl, 158, 13);
    lv_obj_set_size(g_bt_hint_lbl, SHELF_CONTENT_W - 158, 20);
    lv_label_set_long_mode(g_bt_hint_lbl, LV_LABEL_LONG_DOT);

    /* Device list container inside scroll */
    g_bt_list = shelf_ui_box(sc, SHELF_MARGIN_X, 296, SHELF_CONTENT_W, 240);

    g_bt_art_shown[0] = '\0';
    g_bt_now_shown = false;
    g_bt_sig = 0;
    bt_refresh_ui(true);
}

/* =================================================== USB OTG Page */

static void otg_toggle_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_otg_state_t st;
    shelf_otg_get_state(&st);
    shelf_otg_set_enabled(!st.enabled);
}

static void otg_rescan_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_otg_rescan();
}

static uint32_t otg_calc_sig(const shelf_otg_state_t * st)
{
    uint32_t h = 2166136261u;
#define OTG_MIX(v) do { h ^= (uint32_t) (v); h *= 16777619u; } while (0)
    OTG_MIX(st->enabled); OTG_MIX(st->count);
    for (int i = 0; i < st->count; i++) {
        for (const char * p = st->drives[i].device; *p; p++) OTG_MIX((unsigned char) *p);
        for (const char * p = st->drives[i].mount; *p; p++) OTG_MIX((unsigned char) *p);
    }
#undef OTG_MIX
    return h;
}

static void otg_refresh_ui(bool force)
{
    if (!g_otg_switch.hit) return;
    shelf_otg_state_t st;
    shelf_otg_get_state(&st);
    g_otg_ui = st;

    if (force || shelf_ui_switch_get(&g_otg_switch) != st.enabled) {
        shelf_ui_switch_set(&g_otg_switch, st.enabled, !force);
    }
    if (g_otg_status_lbl) {
        char buf[160];
        if (!st.enabled)
            snprintf(buf, sizeof(buf), "OTG 外接存储已关闭");
        else if (st.count > 0)
            snprintf(buf, sizeof(buf), "已挂载 %d 个 USB 存储", st.count);
        else
            snprintf(buf, sizeof(buf), "等待插入 USB 存储设备");
        set_label_changed(g_otg_status_lbl, buf);
    }

    uint32_t sig = otg_calc_sig(&st);
    if (!force && sig == g_otg_sig) return;
    g_otg_sig = sig;
    if (!g_otg_list) return;
    lv_obj_clean(g_otg_list);

    if (st.count == 0) {
        lv_obj_t * empty = shelf_ui_empty_state(
            g_otg_list, 20, "usb",
            st.enabled ? "未检测到 USB 存储" : "OTG 外接存储已关闭",
            st.enabled ? "插入 U 盘或移动硬盘后将自动挂载" : "开启上方开关以读取外接存储");
        lv_obj_set_x(empty, 0);
        return;
    }

    const int row_h = 72;
    lv_obj_t * card = shelf_ui_card_create(g_otg_list, 0, 0, SHELF_CONTENT_W, st.count * row_h);
    for (int i = 0; i < st.count; i++) {
        const shelf_otg_drive_t * d = &st.drives[i];
        lv_obj_t * row = shelf_ui_box(card, 0, i * row_h, SHELF_CONTENT_W, row_h);
        make_cat_badge(row, 14, (row_h - 36) / 2, "sd_storage",
                       SHELF_COL_CAT_CONNECT_BG, SHELF_COL_CAT_CONNECT_FG);

        char tb[128];
        snprintf(tb, sizeof(tb), "%s（%s）", d->label[0] ? d->label : "USB 存储", d->device);
        lv_obj_t * name = shelf_ui_label(row, tb, SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
        lv_obj_set_pos(name, 62, 14);
        lv_obj_set_size(name, 360, 20);
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);

        snprintf(tb, sizeof(tb), "%s · 挂载于 %s", d->fstype, d->mount);
        lv_obj_t * sub = shelf_ui_label(row, tb, SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(sub, 62, 41);
        lv_obj_set_size(sub, 360, 18);
        lv_label_set_long_mode(sub, LV_LABEL_LONG_DOT);

        if (i < st.count - 1) shelf_ui_divider(row, 62, row_h - 1, SHELF_CONTENT_W - 78, false);
    }
    shelf_ui_box(g_otg_list, 0, st.count * row_h + 12, 1, 20);
}

static void build_otg_page(void)
{
    build_header("USB OTG", "读取外接存储（U 盘 / 移动硬盘）");

    lv_obj_t * toggle = shelf_ui_box(g_root, SHELF_MARGIN_X, 128, SHELF_CONTENT_W, 70);
    lv_obj_add_style(toggle, &g_shelf_styles.card_md, 0);
    lv_obj_add_style(toggle, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_flag(toggle, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(toggle, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(toggle, otg_toggle_cb, LV_EVENT_SHORT_CLICKED, NULL);

    make_cat_badge(toggle, 16, 17, "usb", SHELF_COL_CAT_CONNECT_BG, SHELF_COL_CAT_CONNECT_FG);
    lv_obj_t * t1 = shelf_ui_label(toggle, "读取外接存储", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(t1, 64, 14);
    lv_obj_t * t2 = shelf_ui_label(toggle, "挂载至存储卡 USB1…USB4 目录",
                                   SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(t2, 64, 41);

    shelf_ui_switch_create(&g_otg_switch, toggle, SHELF_CONTENT_W - 56 - 12, 11,
                           false, SHELF_COL_SECONDARY, otg_toggle_cb, NULL);

    shelf_ui_button(g_root, 20, 212, 146, 44, SHELF_BTN_FILLED, "refresh", "重新扫描",
                    otg_rescan_cb, NULL);

    g_otg_status_lbl = shelf_ui_label(g_root, "", SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_set_pos(g_otg_status_lbl, 178, 224);
    lv_obj_set_size(g_otg_status_lbl, 282, 22);
    lv_label_set_long_mode(g_otg_status_lbl, LV_LABEL_LONG_DOT);

    lv_obj_t * hint = shelf_ui_label(g_root,
                                     "支持 FAT32 / exFAT。挂载后可在「文件」→ 存储卡中访问 USB 目录。",
                                     SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(hint, 26, 268);
    lv_obj_set_size(hint, SHELF_CONTENT_W - 12, 38);
    lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);

    g_otg_list = shelf_ui_scroll_col(g_root, SHELF_MARGIN_X, 314,
                                     SHELF_CONTENT_W, SHELF_HOME_SAFE_Y - 314);

    g_otg_sig = 0;
    otg_refresh_ui(true);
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

static void build_lock_page(void)
{
    build_header("锁屏", "锁屏时钟、日期与上滑解锁");

    lv_obj_t * row = shelf_ui_box(g_root, SHELF_MARGIN_X, 128, SHELF_CONTENT_W, 74);
    lv_obj_add_style(row, &g_shelf_styles.card_md, 0);
    lv_obj_add_style(row, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(row, lock_toggle_cb, LV_EVENT_SHORT_CLICKED, NULL);

    make_cat_badge(row, 16, 19, "lock", SHELF_COL_CAT_SYSTEM_BG, SHELF_COL_CAT_SYSTEM_FG);
    lv_obj_t * t = shelf_ui_label(row, "熄屏时自动锁定", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(t, 64, 14);
    g_lock_sub_lbl = shelf_ui_label(row, "", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(g_lock_sub_lbl, 64, 42);
    lv_obj_set_size(g_lock_sub_lbl, 294, 18);
    lv_label_set_long_mode(g_lock_sub_lbl, LV_LABEL_LONG_DOT);

    shelf_ui_switch_create(&g_lock_switch, row, SHELF_CONTENT_W - 56 - 12, 13,
                           shelf_lockscreen_enabled_get(), SHELF_COL_PRIMARY, lock_toggle_cb, NULL);

    shelf_ui_button(g_root, SHELF_MARGIN_X, 218, SHELF_CONTENT_W, 54,
                    SHELF_BTN_FILLED, "lock", "立即锁屏", lock_now_cb, NULL);

    lv_obj_t * info = shelf_ui_card_group(g_root, 290, 234);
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
    /* Unified auto-lock + screen-off touch-catcher path (P0-1) */
    shelf_ui_screen_off();
}

static void display_goto_lock_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    g_back_page = PAGE_DISPLAY;
    request_page(PAGE_LOCK);
}

static void build_display_page(void)
{
    build_header("显示", "屏幕背光亮度、自动熄屏与电源策略");

    lv_obj_t * sc = build_scroll_content();

    int pct = shelf_power_brightness_get();
    if (pct < 5) pct = 5;
    if (pct > 100) pct = 100;

    /* Brightness Card */
    lv_obj_t * bcard = shelf_ui_card_group(sc, 6, 190);
    make_cat_badge(bcard, 16, 16, "brightness_6", SHELF_COL_CAT_SYSTEM_BG, SHELF_COL_CAT_SYSTEM_FG);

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

    /* Auto Screen-Off Card (P1-1) */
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

    /* Idle Auto-Shutdown Card (P1-1) */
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

    /* Screen Behavior Card */
    lv_obj_t * scard = shelf_ui_card_group(sc, 486, 136);
    shelf_ui_list_row(scard, 0, 68, false, "power_settings_new",
                      SHELF_COL_CAT_SYSTEM_BG, SHELF_COL_CAT_SYSTEM_FG,
                      "立即熄屏", "关闭背光以节省电量，按电源键唤醒",
                      NULL, true, display_screen_off_cb, NULL);

    shelf_ui_list_row(scard, 68, 68, true, "lock",
                      SHELF_COL_CAT_SYSTEM_BG, SHELF_COL_CAT_SYSTEM_FG,
                      "锁屏与息屏行为", shelf_lockscreen_enabled_get() ? "熄屏时自动锁定" : "仅熄屏不锁定",
                      NULL, true, display_goto_lock_cb, NULL);

    shelf_ui_box(sc, 0, 634, 1, 24);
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

static void build_about_page(void)
{
    build_header("关于本机", "设备与系统信息");

    lv_obj_t * sc = build_scroll_content();

    /* Consumer Brand Hero Card (P0-2) */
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

    lv_obj_t * ver = shelf_ui_badge(hero, "v2.0",
                                    SHELF_COL_PRIMARY_CONTAINER, SHELF_COL_ON_PRIMARY_CONTAINER);
    lv_obj_set_pos(ver, 110, 82);

    /* Consumer Device & System Info Card */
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
        {"系统版本", "Shelf OS v2.0"},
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

/* =================================================== App Lifecycle */

static bool settings_back_handler(void)
{
    if (g_confirm_modal) {
        confirm_close_modal();
        return true;
    }
    if (g_wifi_modal) {
        wifi_close_modal();
        return true;
    }
    if (g_page == PAGE_ROOT) return false;
    int target = is_group_page(g_page) ? PAGE_ROOT : g_back_page;
    request_page(target);
    return true;
}

static void app_settings_create(lv_obj_t * parent, const shelf_app_t * app)
{
    (void) app;
    g_page = PAGE_ROOT;
    g_pending_page = -1;
    g_back_page = PAGE_ROOT;
    clear_widget_ptrs();
    g_last_refresh = lv_tick_get();

    if (g_requested_subpage[0]) {
        g_page = resolve_subpage_id(g_requested_subpage);
        g_requested_subpage[0] = '\0';
        g_back_page = PAGE_ROOT;
    }

    shelf_ui_register_back_handler(settings_back_handler);
    shelf_ui_apply_page(parent, false);
    g_root = shelf_ui_box(parent, 0, 0, SHELF_W, SHELF_H);
    build_current_page();
}

static void app_settings_destroy(void)
{
    shelf_ui_register_back_handler(NULL);
    if (g_pending_page >= 0) {
        lv_async_call_cancel(switch_page_async, NULL);
        g_pending_page = -1;
    }
    confirm_close_modal();
    settings_toast_hide();
    if (g_root) lv_anim_delete(g_root, NULL);
    bt_free_art_pixels();
    g_bt_art_shown[0] = '\0';
    shelf_ime_hide();
    shelf_eq_ui_reset();
    shelf_fx_ui_reset();
    g_root = NULL;
    clear_widget_ptrs();
}

static void app_settings_tick(void)
{
    if (g_toast_pill && g_toast_hide_at != 0) {
        uint32_t now = lv_tick_get();
        if ((int32_t) (now - g_toast_hide_at) >= 0) {
            settings_toast_hide();
        }
    }
    if (g_page == PAGE_WIFI) {
        wifi_refresh_ui(false);
        return;
    }
    if (g_page == PAGE_BT) {
        bt_refresh_ui(false);
        return;
    }
    if (g_page == PAGE_OTG) {
        otg_refresh_ui(false);
        return;
    }
    if (g_page != PAGE_AUDIO) return;
    uint32_t now = lv_tick_get();
    if (now - g_last_refresh < 500) return;
    g_last_refresh = now;
    audio_output_refresh();
}

static const shelf_app_ops_t g_settings_ops = {
    .id = "settings",
    .create = app_settings_create,
    .tick = app_settings_tick,
    .destroy = app_settings_destroy,
};
SHELF_APP_REGISTER(g_settings_ops);

#ifdef HOST_PREVIEW
void shelf_settings_preview_scroll(int y)
{
    if (!g_set_scroll) return;
    lv_obj_scroll_to_y(g_set_scroll, y, LV_ANIM_OFF);
    shelf_log("settings UI: preview scroll y=%d",
              (int) lv_obj_get_scroll_y(g_set_scroll));
}
#endif
