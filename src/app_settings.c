#define _GNU_SOURCE
#include "settings/settings_internal.h"

#include "shelf_app_api.h"
#include "shelf_artist.h"
#include "shelf_bt.h"
#include "shelf_eq.h"
#include "shelf_eq_ui.h"
#include "shelf_fx_ui.h"
#include "shelf_ime.h"
#include "shelf_keys.h"
#include "shelf_lockscreen.h"
#include "shelf_music_style.h"
#include "shelf_otg.h"
#include "shelf_power.h"
#include "shelf_wifi.h"
#include "shelf_wps.h"

#include <stdio.h>
#include <string.h>

/* Legacy cross-module shim retained while shelf_ui.c migrates to shelf_svc_open_settings */
void shelf_settings_request_subpage(const char * page_id);

settings_ctx_t g_settings;

static lv_obj_t * g_search_ta;
static lv_obj_t * g_search_results;
static lv_obj_t * g_root_groups;
static lv_obj_t * g_set_scroll;
static shelf_collapsible_header_t g_collapsible;

static char g_requested_subpage[32];
static bool g_theme_rebuild_pending;

static void build_root_page(void);
static void build_group_page(int group_index);
static bool is_group_page(int page);

/* =================================================== Shared UI Helpers */

void settings_category_colors(int cat, uint32_t * bg, uint32_t * fg)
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

lv_obj_t * settings_make_cat_badge(lv_obj_t * parent, int x, int y,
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

lv_obj_t * settings_make_radio_check(lv_obj_t * parent, int x, int y,
                                     uint32_t col, bool selected)
{
    lv_obj_t * ic = shelf_ui_icon(parent, "check_circle_fill", x, y, 22, col);
    if (!selected) lv_obj_add_flag(ic, LV_OBJ_FLAG_HIDDEN);
    return ic;
}

void settings_set_radio_row_state(lv_obj_t * row, lv_obj_t * check, bool selected)
{
    if (row) {
        lv_obj_set_style_bg_color(row, lv_color_hex(selected ? SHELF_COL_ROW_SEL_WARM
                                                             : SHELF_COL_SURFACE_CARD), 0);
        lv_obj_set_style_bg_opa(row, selected ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    }
    if (check) {
        if (selected) lv_obj_remove_flag(check, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(check, LV_OBJ_FLAG_HIDDEN);
    }
}

void settings_set_label_changed(lv_obj_t * lbl, const char * text)
{
    if (!lbl) return;
    const char * t = text ? text : "";
    const char * cur = lv_label_get_text(lbl);
    if (cur && strcmp(cur, t) == 0) return;
    lv_label_set_text(lbl, t);
}

void settings_close_confirm(void)
{
    if (g_settings.confirm_modal) {
        lv_obj_delete(g_settings.confirm_modal);
        g_settings.confirm_modal = NULL;
    }
}

static void confirm_cancel_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    settings_close_confirm();
}

void settings_open_confirm(const char * title, const char * body,
                           const char * confirm_text, bool destructive,
                           lv_event_cb_t on_confirm, void * ud)
{
    settings_close_confirm();
    if (!g_settings.root) return;
    g_settings.confirm_modal = shelf_ui_confirm_dialog(g_settings.root, title, body,
                                                       confirm_text, destructive,
                                                       on_confirm, confirm_cancel_cb, ud);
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
        if (shelf_svc_audio_state(&st, false)) {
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
        if (shelf_svc_music_state(&st, false)) {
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
    case PAGE_THEME:
        snprintf(out, len, "%s · %s",
                 shelf_theme_preset_title(shelf_theme_preset_get()),
                 shelf_theme_accent_title(shelf_theme_accent_get()));
        break;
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
        snprintf(out, len, "%s · %s · 亮度 %d%%",
                 shelf_theme_preset_title(shelf_theme_preset_get()),
                 shelf_theme_accent_title(shelf_theme_accent_get()),
                 br);
        break;
    }
    }
}

/* =================================================== Page Routing */

static void clear_all_widget_ptrs(void)
{
    g_search_ta = NULL;
    g_search_results = NULL;
    g_root_groups = NULL;
    g_set_scroll = NULL;
    memset(&g_collapsible, 0, sizeof(g_collapsible));
    g_settings.active_scroll = NULL;
    g_settings.confirm_modal = NULL;

    settings_audio_reset();
    settings_connect_reset();
    settings_system_reset();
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
    if (strcmp(page_id, "theme") == 0 || strcmp(page_id, "appearance") == 0) return PAGE_THEME;
    if (strcmp(page_id, "about") == 0) return PAGE_ABOUT;
    return PAGE_ROOT;
}

static void build_current_page(void)
{
    if (g_settings.page == PAGE_EQ) settings_build_eq_page();
    else if (g_settings.page == PAGE_PEQ) settings_build_peq_page();
    else if (g_settings.page == PAGE_MSEB) settings_build_mseb_page();
    else if (g_settings.page == PAGE_FX) settings_build_fx_page();
    else if (g_settings.page == PAGE_AUDIO) settings_build_audio_page();
    else if (g_settings.page == PAGE_PLAY) settings_build_play_page();
    else if (g_settings.page == PAGE_ARTIST) settings_build_artist_page();
    else if (g_settings.page == PAGE_MUSIC_UI) settings_build_music_ui_page();
    else if (g_settings.page == PAGE_WPS) settings_build_wps_page();
    else if (g_settings.page == PAGE_KEYS) settings_build_keys_page();
    else if (g_settings.page == PAGE_WIFI) settings_build_wifi_page();
    else if (g_settings.page == PAGE_BT) settings_build_bt_page();
    else if (g_settings.page == PAGE_OTG) settings_build_otg_page();
    else if (g_settings.page == PAGE_LOCK) settings_build_lock_page();
    else if (g_settings.page == PAGE_DISPLAY) settings_build_display_page();
    else if (g_settings.page == PAGE_THEME) settings_build_theme_page();
    else if (g_settings.page == PAGE_ABOUT) settings_build_about_page();
    else if (is_group_page(g_settings.page)) build_group_page(g_settings.page - PAGE_GROUP_AUDIO);
    else build_root_page();
}

static void rebuild_page_now(int page, int dir, int32_t restore_scroll_y)
{
    if (!g_settings.root) return;
    g_settings.page = page;
    shelf_anim_cancel(g_settings.root);
    lv_obj_set_style_translate_x(g_settings.root, 0, 0);
    shelf_ime_hide();
    shelf_eq_ui_reset();
    shelf_fx_ui_reset();
    lv_obj_clean(g_settings.root);
    clear_all_widget_ptrs();
    g_settings.last_refresh = lv_tick_get();

    build_current_page();

    if (restore_scroll_y > 0 && g_settings.active_scroll) {
        lv_obj_update_layout(g_settings.active_scroll);
        lv_obj_scroll_to_y(g_settings.active_scroll, restore_scroll_y, LV_ANIM_OFF);
        if (g_settings.page == PAGE_ROOT) {
            shelf_ui_collapsible_sync(&g_collapsible);
        }
    }

    if (dir > 0) shelf_anim_push_in(g_settings.root);
    else if (dir < 0) shelf_anim_pop_out(g_settings.root);
}

static void switch_page_async(void * user_data)
{
    (void) user_data;
    if (!g_settings.root || g_settings.pending_page < 0) return;
    int page = g_settings.pending_page;
    int dir = g_settings.pending_dir;
    g_settings.pending_page = -1;
    g_settings.pending_dir = 0;
    if (page == g_settings.page) return;
    rebuild_page_now(page, dir, 0);
}

void settings_request_page(int page, int dir)
{
    if (!g_settings.root || page == g_settings.page) return;
    g_settings.pending_page = page;
    g_settings.pending_dir = dir;
    lv_async_call(switch_page_async, NULL);
}

void settings_push_page(int page)
{
    if (!g_settings.root || page == g_settings.page) return;
    if (g_settings.back_depth < SETTINGS_BACK_STACK_MAX) {
        g_settings.back_stack[g_settings.back_depth++] = g_settings.page;
    } else {
        memmove(&g_settings.back_stack[0], &g_settings.back_stack[1],
                (SETTINGS_BACK_STACK_MAX - 1) * sizeof(g_settings.back_stack[0]));
        g_settings.back_stack[SETTINGS_BACK_STACK_MAX - 1] = g_settings.page;
    }
    settings_request_page(page, +1);
}

void settings_pop_page(void)
{
    int target = PAGE_ROOT;
    while (g_settings.back_depth > 0) {
        int cand = g_settings.back_stack[--g_settings.back_depth];
        if (cand != g_settings.page) {
            target = cand;
            break;
        }
    }
    if (target == PAGE_ROOT) g_settings.back_depth = 0;
    settings_request_page(target, -1);
}

void shelf_settings_request_subpage(const char * page_id)
{
    if (!page_id || !page_id[0]) {
        g_requested_subpage[0] = '\0';
        return;
    }
    if (g_settings.root) {
        int target = resolve_subpage_id(page_id);
        g_settings.back_depth = 0;
        g_requested_subpage[0] = '\0';
        settings_request_page(target, +1);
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
    settings_pop_page();
}

static void row_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int page = (int) (intptr_t) lv_event_get_user_data(e);
    settings_push_page(page);
}

static void group_row_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int group = (int) (intptr_t) lv_event_get_user_data(e);
    settings_push_page(PAGE_GROUP_AUDIO + group);
}

static void root_theme_card_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    settings_push_page(PAGE_THEME);
}

void settings_build_header(const char * title_text, const char * subtitle_text)
{
    shelf_ui_header_sub(g_settings.root, title_text, subtitle_text, back_cb, NULL);
}

lv_obj_t * settings_build_scroll(void)
{
    lv_obj_t * sc = shelf_ui_scroll_col(g_settings.root, 0, 120, SHELF_W, SHELF_HOME_SAFE_Y - 120);
    g_settings.active_scroll = sc;
    return sc;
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
    {CAT_AUDIO,   "graphic_eq",     "音效",       PAGE_EQ,       "均衡器 equalizer audio geq"},
    {CAT_AUDIO,   "tune",           "参数均衡",   PAGE_PEQ,      "peq equalizer 十段 频率 曲线"},
    {CAT_AUDIO,   "waves",          "MSEB",       PAGE_MSEB,     "音色 低音 人声 温度"},
    {CAT_AUDIO,   "surround_sound", "音质增强",   PAGE_FX,       "交叉馈送 哈斯 低音 抗疲劳 淡入淡出 声场"},
    {CAT_AUDIO,   "speaker",        "音频输出",   PAGE_AUDIO,    "音量 输出 usb dac 扬声器 耳机 最大音量 开机音量"},
    {CAT_MUSIC,   "balance",        "播放",       PAGE_PLAY,     "音量平衡 replaygain 增益 自动暂停 扫描 曲库"},
    {CAT_MUSIC,   "groups",         "歌手",       PAGE_ARTIST,   "艺术家 拆分 分隔符"},
    {CAT_MUSIC,   "palette",        "音乐界面",   PAGE_MUSIC_UI, "欢迎页 风格 外观 杂志 海报 经典"},
    {CAT_MUSIC,   "queue_music",    "播放界面",   PAGE_WPS,      "wps 封面 歌词 播放器 布局"},
    {CAT_SYSTEM,  "keyboard",       "按键设置",   PAGE_KEYS,     "按键 手势 电源 音量 双击 长按 熄屏 锁定 hold"},
    {CAT_CONNECT, "wifi",           "无线网络",   PAGE_WIFI,     "wifi 无线 网络 wlan 热点 密码"},
    {CAT_CONNECT, "bluetooth",      "蓝牙",       PAGE_BT,       "bt 蓝牙 耳机 音箱 dac 配对 发射"},
    {CAT_CONNECT, "usb",            "USB OTG",    PAGE_OTG,      "otg usb u盘 移动硬盘 外接 存储"},
    {CAT_SYSTEM,  "lock",           "锁屏",       PAGE_LOCK,     "锁屏 解锁 息屏 电源键 时钟"},
    {CAT_SYSTEM,  "brightness_6",   "显示",       PAGE_DISPLAY,  "亮度 屏幕 背光 息屏 自动熄屏 关机 显示"},
    {CAT_SYSTEM,  "info",           "关于本机",   PAGE_ABOUT,    "关于 版本 内存 hiby r1 shelf os 系统信息"},
    {CAT_SYSTEM,  "palette",        "主题与配色", PAGE_THEME,    "主题 配色 深色 暗夜 暗黑 外观 浅色 羊皮纸 墨玉 theme.cfg 自定义 强调色"},
};
#define SETTING_ITEM_COUNT ((int) (sizeof(g_setting_items) / sizeof(g_setting_items[0])))

static const int g_group_audio[]   = {0, 1, 2, 3, 4};
static const int g_group_music[]   = {5, 6, 7, 8};
static const int g_group_connect[] = {10, 11, 12};
static const int g_group_system[]  = {16, 14, 9, 13, 15};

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
    {"系统",       "主题外观、显示、按键与关于", "settings",   CAT_SYSTEM,  g_group_system,  5},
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
    if (item->page == PAGE_THEME) {
        bg = SHELF_COL_PRIMARY_CONTAINER;
        fg = SHELF_COL_PRIMARY;
    } else {
        settings_category_colors(item->cat, &bg, &fg);
    }
    settings_make_cat_badge(row, 16, (row_h - 36) / 2, item->icon, bg, fg);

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
                                                "没有匹配的设置项", "试试搜索「主题」「音效」「蓝牙」");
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

static void search_focus_cb(lv_event_t * e)
{
    (void) e;
    if (!g_set_scroll) return;
    /* Reserve room above IME (y=464) and collapse header so search results sit clear of keyboard */
    lv_obj_set_style_pad_bottom(g_set_scroll, 320, 0);
    lv_obj_update_layout(g_set_scroll);
    if (lv_obj_get_scroll_y(g_set_scroll) < 108) {
        lv_obj_scroll_to_y(g_set_scroll, 108, LV_ANIM_ON);
    }
}

static void search_defocus_cb(lv_event_t * e)
{
    (void) e;
    if (!g_set_scroll) return;
    lv_obj_set_style_pad_bottom(g_set_scroll, 24, 0);
    const char * q = g_search_ta ? lv_textarea_get_text(g_search_ta) : "";
    if (!q || !q[0]) {
        lv_obj_scroll_to_y(g_set_scroll, 0, LV_ANIM_ON);
    }
}

static void build_group_card(lv_obj_t * parent, int y, int group_index)
{
    const setting_group_t * group = &g_setting_groups[group_index];
    lv_obj_t * card = shelf_ui_card_create(parent, SHELF_MARGIN_X, y, SHELF_CONTENT_W, 86);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(card, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    shelf_ui_add_tactile(card, SHELF_TACTILE_NUDGE);
    lv_obj_add_event_cb(card, group_row_cb, LV_EVENT_SHORT_CLICKED,
                        (void *) (intptr_t) group_index);

    uint32_t bg, fg;
    settings_category_colors(group->cat, &bg, &fg);
    settings_make_cat_badge(card, 18, 25, group->icon, bg, fg);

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

static void build_root_theme_card(lv_obj_t * parent, int y)
{
    const shelf_palette_t * p = shelf_theme_active();
    lv_obj_t * card = shelf_ui_card_create(parent, SHELF_MARGIN_X, y, SHELF_CONTENT_W, 86);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(card, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    shelf_ui_add_tactile(card, SHELF_TACTILE_NUDGE);
    lv_obj_add_event_cb(card, root_theme_card_cb, LV_EVENT_SHORT_CLICKED, NULL);

    settings_make_cat_badge(card, 18, 25, "palette",
                            SHELF_COL_PRIMARY_CONTAINER, SHELF_COL_PRIMARY);

    lv_obj_t * title = shelf_ui_label(card, "主题与配色", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(title, 70, 18);

    char summary[64];
    format_item_summary(PAGE_THEME, summary, sizeof(summary));
    lv_obj_t * sub = shelf_ui_label(card, summary, SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(sub, 70, 48);
    lv_obj_set_size(sub, 250, 20);
    lv_label_set_long_mode(sub, LV_LABEL_LONG_DOT);

    /* Three miniature live palette swatches (canvas, primary, secondary) */
    uint32_t dots[3] = {p->canvas, p->primary, p->secondary};
    for (int i = 0; i < 3; i++) {
        lv_obj_t * d = shelf_ui_box(card, SHELF_CONTENT_W - 102 + i * 20, 35, 16, 16);
        lv_obj_set_style_bg_color(d, lv_color_hex(dots[i]), 0);
        lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(d, 8, 0);
        lv_obj_set_style_border_width(d, 1, 0);
        lv_obj_set_style_border_color(d, lv_color_hex(SHELF_COL_OUTLINE), 0);
        lv_obj_set_style_border_opa(d, LV_OPA_COVER, 0);
        lv_obj_clear_flag(d, LV_OBJ_FLAG_CLICKABLE);
    }

    shelf_ui_icon(card, "chevron_right", SHELF_CONTENT_W - 34, 33, 20, SHELF_COL_ON_SURFACE_MUTED);
}

static void build_root_page(void)
{
    /* Zero-resize full-height scroll container with content offset below header + search */
    g_set_scroll = shelf_ui_scroll_col(g_settings.root, 0, 0, SHELF_W, SHELF_HOME_SAFE_Y);
    lv_obj_set_style_pad_bottom(g_set_scroll, 24, 0);
    g_settings.active_scroll = g_set_scroll;

    g_search_results = shelf_ui_card_create(g_set_scroll, SHELF_MARGIN_X, 188,
                                            SHELF_CONTENT_W, 64);
    lv_obj_add_flag(g_search_results, LV_OBJ_FLAG_HIDDEN);

    g_root_groups = shelf_ui_box(g_set_scroll, 0, 188, SHELF_W,
                                 (SETTING_GROUP_COUNT + 1) * 98 + 16);
    lv_obj_clear_flag(g_root_groups, LV_OBJ_FLAG_CLICKABLE);
    for (int i = 0; i < SETTING_GROUP_COUNT; i++) {
        build_group_card(g_root_groups, i * 98, i);
    }
    build_root_theme_card(g_root_groups, SETTING_GROUP_COUNT * 98);

    /* Overlay large header + floating search bar above scroll container */
    shelf_header_t hdr = shelf_ui_header_large(g_settings.root, "设置", NULL,
                                               NULL, NULL, NULL, NULL);
    g_search_ta = shelf_ui_search_bar(g_settings.root, 120, "搜索设置项", 32, search_changed_cb);
    lv_obj_add_event_cb(g_search_ta, search_focus_cb, LV_EVENT_FOCUSED, NULL);
    lv_obj_add_event_cb(g_search_ta, search_defocus_cb, LV_EVENT_DEFOCUSED, NULL);

    shelf_collapsible_cfg_t ccfg;
    memset(&ccfg, 0, sizeof(ccfg));
    ccfg.parent = g_settings.root;
    ccfg.scroll = g_set_scroll;
    ccfg.header = hdr.box;
    ccfg.floating_bar = shelf_ui_search_container(g_search_ta);
    ccfg.collapse_px = 108; /* 120 -> 12 */
    ccfg.pinned_apron_h = 74;
    ccfg.dark = false;
    ccfg.use_pinned_rim = true;
    ccfg.tap_top_to_scroll = true;
    shelf_ui_collapsible_init(&g_collapsible, &ccfg);

    lv_obj_update_layout(g_set_scroll);
}

static void build_group_page(int group_index)
{
    if (group_index < 0 || group_index >= SETTING_GROUP_COUNT) {
        build_root_page();
        return;
    }
    const setting_group_t * group = &g_setting_groups[group_index];
    settings_build_header(group->title, group->subtitle);

    lv_obj_t * card = shelf_ui_card_group(g_settings.root, 128, group->count * 64);
    for (int i = 0; i < group->count; i++) {
        build_setting_row(card, i * 64, &g_setting_items[group->items[i]], i == group->count - 1);
    }
}

/* =================================================== Live Theme Listener */

static void theme_rebuild_async(void * user_data)
{
    (void) user_data;
    g_theme_rebuild_pending = false;
    if (!g_settings.root) return;

    int32_t saved_sy = 0;
    if (g_settings.active_scroll && lv_obj_is_valid(g_settings.active_scroll)) {
        saved_sy = lv_obj_get_scroll_y(g_settings.active_scroll);
    }

    char saved_query[40];
    saved_query[0] = '\0';
    if (g_settings.page == PAGE_ROOT && g_search_ta && lv_obj_is_valid(g_search_ta)) {
        const char * txt = lv_textarea_get_text(g_search_ta);
        if (txt && txt[0]) snprintf(saved_query, sizeof(saved_query), "%s", txt);
    }

    if (g_settings.parent) {
        shelf_ui_apply_page(g_settings.parent, false);
    }
    rebuild_page_now(g_settings.page, 0, saved_sy);

    if (saved_query[0] && g_search_ta) {
        lv_textarea_set_text(g_search_ta, saved_query);
        search_apply();
    }
}

static void settings_theme_changed_cb(void * ud)
{
    (void) ud;
    if (!g_settings.root || g_theme_rebuild_pending) return;
    g_theme_rebuild_pending = true;
    lv_async_call(theme_rebuild_async, NULL);
}

/* =================================================== App Lifecycle */

static bool settings_back_handler(void)
{
    if (g_settings.confirm_modal) {
        settings_close_confirm();
        return true;
    }
    if (settings_connect_handle_back()) {
        return true;
    }
    if (g_settings.page == PAGE_ROOT) return false;
    settings_pop_page();
    return true;
}

static void app_settings_create(lv_obj_t * parent, const shelf_app_t * app)
{
    (void) app;
    memset(&g_settings, 0, sizeof(g_settings));
    g_settings.parent = parent;
    g_settings.page = PAGE_ROOT;
    g_settings.pending_page = -1;
    g_settings.pending_dir = 0;
    g_settings.back_depth = 0;
    g_theme_rebuild_pending = false;
    clear_all_widget_ptrs();
    g_settings.last_refresh = lv_tick_get();

    const char * svc_route = shelf_svc_take_pending_subpage("settings");
    if (svc_route && svc_route[0]) {
        g_settings.page = resolve_subpage_id(svc_route);
        g_requested_subpage[0] = '\0';
        g_settings.back_depth = 0;
    } else if (g_requested_subpage[0]) {
        g_settings.page = resolve_subpage_id(g_requested_subpage);
        g_requested_subpage[0] = '\0';
        g_settings.back_depth = 0;
    }

    shelf_svc_set_back_handler(settings_back_handler);
    shelf_svc_add_theme_listener(settings_theme_changed_cb, NULL);
    shelf_ui_apply_page(parent, false);
    g_settings.root = shelf_ui_box(parent, 0, 0, SHELF_W, SHELF_H);
    build_current_page();
}

static void app_settings_destroy(void)
{
    shelf_svc_remove_theme_listener(settings_theme_changed_cb, NULL);
    shelf_svc_set_back_handler(NULL);
    if (g_settings.pending_page >= 0) {
        lv_async_call_cancel(switch_page_async, NULL);
        g_settings.pending_page = -1;
        g_settings.pending_dir = 0;
    }
    if (g_theme_rebuild_pending) {
        lv_async_call_cancel(theme_rebuild_async, NULL);
        g_theme_rebuild_pending = false;
    }
    settings_close_confirm();
    if (g_settings.root) shelf_anim_cancel(g_settings.root);
    settings_connect_destroy();
    shelf_ime_hide();
    shelf_eq_ui_reset();
    shelf_fx_ui_reset();
    g_settings.root = NULL;
    g_settings.parent = NULL;
    clear_all_widget_ptrs();
}

static void app_settings_tick(void)
{
    const char * svc_route = shelf_svc_take_pending_subpage("settings");
    if (svc_route && svc_route[0] && g_settings.root) {
        int target = resolve_subpage_id(svc_route);
        if (target != g_settings.page) {
            g_settings.back_depth = 0;
            settings_request_page(target, +1);
            return;
        }
    }

    settings_connect_tick();
    settings_audio_tick();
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
    if (y > 0) {
        lv_obj_set_style_pad_bottom(g_set_scroll, y + 60, 0);
        lv_obj_update_layout(g_set_scroll);
    }
    lv_obj_scroll_to_y(g_set_scroll, y, LV_ANIM_OFF);
    shelf_ui_collapsible_sync(&g_collapsible);
    shelf_log("settings UI: preview scroll y=%d",
              (int) lv_obj_get_scroll_y(g_set_scroll));
}

void shelf_settings_preview_open(const char * page_id)
{
    if (!g_settings.root) return;
    int target = resolve_subpage_id(page_id);
    g_settings.back_depth = 0;
    rebuild_page_now(target, 0, 0);
}
#endif
