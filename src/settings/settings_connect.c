#define _GNU_SOURCE
#include "settings_internal.h"

#include "shelf_bt.h"
#include "shelf_cover.h"
#include "shelf_ime.h"
#include "shelf_otg.h"
#include "shelf_wifi.h"
#include "misc/cache/instance/lv_image_cache.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

/* OTG subpage state */
static shelf_switch_t g_otg_switch;
static lv_obj_t * g_otg_rescan_btn;
static lv_obj_t * g_otg_status_lbl;
static lv_obj_t * g_otg_list;
static uint32_t g_otg_sig;
static shelf_otg_state_t g_otg_ui;

static void bt_free_art_pixels(void)
{
    if (g_bt_art_img && lv_obj_is_valid(g_bt_art_img)) lv_image_set_src(g_bt_art_img, NULL);
    if (g_bt_art_pixels) {
        lv_image_cache_drop(&g_bt_art_dsc);
        free(g_bt_art_pixels);
        g_bt_art_pixels = NULL;
    }
    memset(&g_bt_art_dsc, 0, sizeof(g_bt_art_dsc));
}

void settings_connect_reset(void)
{
    g_bt_art_img = NULL;
    bt_free_art_pixels();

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
    g_bt_art_ph = NULL;
    g_bt_scan_row = NULL;
    g_bt_scan_btn = NULL;
    g_bt_pending_remove_mac[0] = '\0';
    g_bt_now_shown = false;
    g_bt_dac_connected_shown = false;
    g_bt_art_shown[0] = '\0';
    g_bt_sig = 0;

    memset(&g_otg_switch, 0, sizeof(g_otg_switch));
    g_otg_rescan_btn = NULL;
    g_otg_status_lbl = NULL;
    g_otg_list = NULL;
    g_otg_sig = 0;
}

void settings_connect_destroy(void)
{
    bt_free_art_pixels();
    g_bt_art_shown[0] = '\0';
    g_wifi_pending_ssid[0] = '\0';
    settings_connect_reset();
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

bool settings_connect_handle_back(void)
{
    if (g_wifi_modal) {
        wifi_close_modal();
        return true;
    }
    return false;
}

static void wifi_modal_cancel_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    wifi_close_modal();
}

static bool wifi_passphrase_valid(const char * pass)
{
    size_t len = strlen(pass);
    if (len >= 8 && len <= 63) return true;
    if (len == 64) {
        for (size_t i = 0; i < 64; i++) {
            if (!isxdigit((unsigned char) pass[i])) return false;
        }
        return true;
    }
    return false;
}

static void wifi_modal_connect_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    const char * pass = g_wifi_modal_input ? lv_textarea_get_text(g_wifi_modal_input) : "";
    if (pass && pass[0] && !wifi_passphrase_valid(pass)) {
        shelf_svc_toast("密码长度需为 8~63 位字符（或 64 位十六进制）");
        return;
    }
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
    g_wifi_modal = shelf_ui_input_dialog(g_settings.root, title, "WiFi 密码（开放网络留空）",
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
    settings_close_confirm();
    shelf_wifi_forget_current();
    shelf_svc_toast("已忘记当前网络");
}

static void wifi_forget_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_wifi_state_t st;
    shelf_wifi_get_state(&st);
    if (!st.associated || st.busy) return;

    char body[160];
    snprintf(body, sizeof(body),
             "将移除已保存的网络「%s」，下次连接需重新输入密码。",
             st.ssid[0] ? st.ssid : "当前网络");
    settings_open_confirm("忘记网络？", body, "忘记", true, wifi_forget_confirm_cb, NULL);
}

static void wifi_ap_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (g_wifi_ui.busy) return;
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
    WIFI_MIX(st->enabled); WIFI_MIX(st->associated); WIFI_MIX(st->connecting);
    WIFI_MIX(st->busy); WIFI_MIX(st->scanning);
    WIFI_MIX(st->ap_count); WIFI_MIX(st->saved_count);
    for (int i = 0; i < st->ap_count; i++) {
        for (const char * p = st->aps[i].ssid; *p; p++) WIFI_MIX((unsigned char) *p);
        WIFI_MIX(st->aps[i].signal); WIFI_MIX(st->aps[i].secured);
        WIFI_MIX(st->aps[i].saved); WIFI_MIX(st->aps[i].saved_id);
    }
    for (int s = 0; s < st->saved_count; s++) {
        for (const char * p = st->saved[s].ssid; *p; p++) WIFI_MIX((unsigned char) *p);
        WIFI_MIX(st->saved[s].id); WIFI_MIX(st->saved[s].current);
    }
    for (const char * p = st->ssid; *p; p++) WIFI_MIX((unsigned char) *p);
    for (const char * p = st->ip; *p; p++) WIFI_MIX((unsigned char) *p);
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
        settings_set_label_changed(g_wifi_sub_lbl,
                                   st.busy ? "处理中…" :
                                   st.associated ? "wlan0 · 已连接" :
                                   st.connecting ? "wlan0 · 正在连接…" :
                                   st.enabled ? "wlan0 · 2.4G / 5G" : "wlan0 · 已关闭");
    }
    if (g_wifi_status_lbl) {
        char buf[160];
        if (st.associated) {
            const char * sig = st.signal >= 3 ? "强" : st.signal >= 1 ? "中" : "弱";
            if (st.ip[0]) {
                snprintf(buf, sizeof(buf), "已连接 %s · 信号%s · IP %s",
                         st.ssid, sig, st.ip);
            } else {
                snprintf(buf, sizeof(buf), "已连接 %s · 信号%s · 正在获取 IP…",
                         st.ssid, sig);
            }
        } else if (st.connecting) {
            snprintf(buf, sizeof(buf), "%s",
                     st.message[0] ? st.message : "正在连接 WiFi…");
        } else if (st.enabled) {
            snprintf(buf, sizeof(buf), "WiFi 已开启，未连接热点");
        } else {
            snprintf(buf, sizeof(buf), "WiFi 已关闭");
        }
        settings_set_label_changed(g_wifi_status_lbl, buf);
    }
    if (g_wifi_hint_lbl) {
        const char * msg = st.message[0] ? st.message :
                           st.scanning ? "正在扫描附近 WiFi…" :
                           st.busy ? "请稍候…" : "点击网络名称连接；已保存网络可免密重连";
        settings_set_label_changed(g_wifi_hint_lbl, msg);
    }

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

        settings_make_cat_badge(row, 14, (row_h - 36) / 2, cur ? "wifi_fill" : "wifi",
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
        settings_make_cat_badge(row, 14, (row_h - 36) / 2, "wifi",
                                SHELF_COL_SURFACE_LOW, SHELF_COL_ON_SURFACE_MUTED);

        lv_obj_t * name = shelf_ui_label(row, st.saved[s].ssid, SHELF_FONT_BODY,
                                         SHELF_COL_ON_SURFACE_VARIANT);
        lv_obj_set_pos(name, 62, 13);
        lv_obj_t * sl = shelf_ui_label(row,
                                       st.saved[s].current ? "当前网络 · 不在扫描列表"
                                                           : "已保存网络 · 当前不在范围内",
                                       SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(sl, 62, 39);

        if (idx_row < total_rows - 1) {
            shelf_ui_divider(row, 62, row_h - 1, SHELF_CONTENT_W - 78, false);
        }
        idx_row++;
    }

    shelf_ui_box(g_wifi_list, 0, total_rows * row_h + 12, 1, 20);
}

void settings_build_wifi_page(void)
{
    settings_build_header("无线网络", "WiFi 连接与热点管理");

    lv_obj_t * toggle = shelf_ui_box(g_settings.root, SHELF_MARGIN_X, 128, SHELF_CONTENT_W, 68);
    lv_obj_add_style(toggle, &g_shelf_styles.card_md, 0);
    lv_obj_add_style(toggle, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_flag(toggle, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(toggle, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(toggle, wifi_toggle_cb, LV_EVENT_SHORT_CLICKED, NULL);

    settings_make_cat_badge(toggle, 16, 16, "wifi",
                            SHELF_COL_CAT_CONNECT_BG, SHELF_COL_CAT_CONNECT_FG);
    lv_obj_t * t1 = shelf_ui_label(toggle, "WiFi", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(t1, 64, 13);
    g_wifi_sub_lbl = shelf_ui_label(toggle, "wlan0 · 2.4G / 5G", SHELF_FONT_CAPTION,
                                    SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(g_wifi_sub_lbl, 64, 39);

    shelf_ui_switch_create(&g_wifi_switch, toggle, SHELF_CONTENT_W - 56 - 12, 10,
                           false, SHELF_COL_SECONDARY, wifi_toggle_cb, NULL);

    g_wifi_status_lbl = shelf_ui_label(g_settings.root, "WiFi 已关闭",
                                       SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(g_wifi_status_lbl, 26, 208);
    lv_obj_set_size(g_wifi_status_lbl, SHELF_CONTENT_W - 12, 22);
    lv_label_set_long_mode(g_wifi_status_lbl, LV_LABEL_LONG_DOT);

    g_wifi_scan_btn = shelf_ui_button(g_settings.root, 20, 240, 152, 44, SHELF_BTN_FILLED,
                                      "refresh", "扫描 WiFi", wifi_scan_cb, NULL);
    g_wifi_disconnect_btn = shelf_ui_button(g_settings.root, 182, 240, 114, 44, SHELF_BTN_SECONDARY,
                                            NULL, "断开", wifi_disconnect_cb, NULL);
    g_wifi_forget_btn = shelf_ui_button(g_settings.root, 306, 240, 154, 44, SHELF_BTN_OUTLINED,
                                        NULL, "忘记网络", wifi_forget_cb, NULL);

    g_wifi_hint_lbl = shelf_ui_label(g_settings.root, "",
                                     SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(g_wifi_hint_lbl, 26, 296);
    lv_obj_set_size(g_wifi_hint_lbl, SHELF_CONTENT_W - 12, 18);
    lv_label_set_long_mode(g_wifi_hint_lbl, LV_LABEL_LONG_DOT);

    g_wifi_list = shelf_ui_scroll_col(g_settings.root, SHELF_MARGIN_X, 322,
                                      SHELF_CONTENT_W, SHELF_HOME_SAFE_Y - 322);
    g_settings.active_scroll = g_wifi_list;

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
    if (!st.dac_mode && !st.enabled) {
        shelf_svc_toast("请先开启蓝牙");
        return;
    }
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
    if (g_bt_ui.busy) return;
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_bt_ui.dev_count) return;
    shelf_bt_device_action(g_bt_ui.devs[idx].mac);
}

static void bt_remove_confirm_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    char mac[18];
    snprintf(mac, sizeof(mac), "%s", g_bt_pending_remove_mac);
    g_bt_pending_remove_mac[0] = '\0';
    settings_close_confirm();
    if (mac[0]) {
        shelf_bt_remove_device(mac);
        shelf_svc_toast("已取消设备配对");
    }
}

static void bt_dev_remove_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (g_bt_ui.busy) return;
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_bt_ui.dev_count) return;
    const shelf_bt_dev_t * d = &g_bt_ui.devs[idx];
    if (!d->paired) return;

    snprintf(g_bt_pending_remove_mac, sizeof(g_bt_pending_remove_mac), "%s", d->mac);
    char body[160];
    snprintf(body, sizeof(body),
             "将取消与「%s」的配对记录，下次使用需重新配对。",
             d->name[0] ? d->name : d->mac);
    settings_open_confirm("取消配对？", body, "取消配对", true, bt_remove_confirm_cb, NULL);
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
    for (const char * p = st->conn_name; *p; p++) BT_MIX((unsigned char) *p);
    for (int i = 0; i < st->dev_count; i++) {
        for (const char * p = st->devs[i].mac; *p; p++) BT_MIX((unsigned char) *p);
        for (const char * p = st->devs[i].name; *p; p++) BT_MIX((unsigned char) *p);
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
        settings_set_label_changed(g_bt_transmit_sub, sub);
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
        settings_set_label_changed(g_bt_status_lbl, buf);
    }

    if (g_bt_hint_lbl) {
        const char * msg = st.message[0] ? st.message :
                           st.busy ? "请稍候…" :
                           st.scanning ? "正在扫描附近蓝牙设备…" :
                           st.enabled && !st.dac_mode ? "点设备进行配对或连接" :
                           st.enabled && st.dac_mode ? "经本机 DAC 播放手机音频" :
                           "开启蓝牙后可扫描设备";
        settings_set_label_changed(g_bt_hint_lbl, msg);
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
        settings_set_label_changed(g_bt_now_source, text);
        settings_set_label_changed(g_bt_now_title,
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
            settings_set_label_changed(g_bt_now_sub, text);
        }
        settings_set_label_changed(g_bt_now_play_lbl,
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

        settings_make_cat_badge(row, 14, (row_h - 36) / 2,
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

void settings_build_bt_page(void)
{
    settings_build_header("蓝牙", "连接、蓝牙发射与蓝牙 DAC 接收");

    lv_obj_t * sc = settings_build_scroll();

    const int row_h = 64;
    lv_obj_t * card = shelf_ui_card_group(sc, 6, row_h * 3);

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

    g_bt_status_lbl = shelf_ui_label(sc, "蓝牙已关闭", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_set_pos(g_bt_status_lbl, 26, 208);
    lv_obj_set_size(g_bt_status_lbl, SHELF_CONTENT_W - 12, 20);
    lv_label_set_long_mode(g_bt_status_lbl, LV_LABEL_LONG_DOT);

    /* BT DAC Now-Playing Card */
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

    shelf_ui_button(g_bt_now_card, 16, 118, 128, SHELF_TOUCH_MIN,
                    SHELF_BTN_SECONDARY, "skip_previous", "上一曲", bt_dac_prev_cb, NULL);

    lv_obj_t * play_btn = shelf_ui_button(g_bt_now_card, 156, 118, 128, SHELF_TOUCH_MIN,
                                          SHELF_BTN_TONAL, NULL, "播放", bt_dac_toggle_cb, NULL);
    g_bt_now_play_lbl = lv_obj_get_child(play_btn, 0);

    shelf_ui_button(g_bt_now_card, 296, 118, 128, SHELF_TOUCH_MIN,
                    SHELF_BTN_SECONDARY, "skip_next", "下一曲", bt_dac_next_cb, NULL);

    g_bt_scan_row = shelf_ui_box(sc, SHELF_MARGIN_X, 240, SHELF_CONTENT_W, 48);
    g_bt_scan_btn = shelf_ui_button(g_bt_scan_row, 0, 0, 146, 44, SHELF_BTN_FILLED,
                                    "refresh", "扫描设备", bt_scan_cb, NULL);

    g_bt_hint_lbl = shelf_ui_label(g_bt_scan_row, "", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(g_bt_hint_lbl, 158, 13);
    lv_obj_set_size(g_bt_hint_lbl, SHELF_CONTENT_W - 158, 20);
    lv_label_set_long_mode(g_bt_hint_lbl, LV_LABEL_LONG_DOT);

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
    if (st.busy) return;
    shelf_otg_set_enabled(!st.enabled);
}

static void otg_rescan_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_otg_state_t st;
    shelf_otg_get_state(&st);
    if (!st.enabled || st.busy) return;
    shelf_otg_rescan();
}

static uint32_t otg_calc_sig(const shelf_otg_state_t * st)
{
    uint32_t h = 2166136261u;
#define OTG_MIX(v) do { h ^= (uint32_t) (v); h *= 16777619u; } while (0)
    OTG_MIX(st->enabled); OTG_MIX(st->busy); OTG_MIX(st->count);
    for (int i = 0; i < st->count; i++) {
        for (const char * p = st->drives[i].device; *p; p++) OTG_MIX((unsigned char) *p);
        for (const char * p = st->drives[i].mount; *p; p++) OTG_MIX((unsigned char) *p);
        for (const char * p = st->drives[i].label; *p; p++) OTG_MIX((unsigned char) *p);
        for (const char * p = st->drives[i].fstype; *p; p++) OTG_MIX((unsigned char) *p);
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
    if (g_otg_rescan_btn) {
        shelf_ui_set_disabled(g_otg_rescan_btn, !st.enabled || st.busy);
    }
    if (g_otg_status_lbl) {
        char buf[160];
        if (st.busy)
            snprintf(buf, sizeof(buf), "处理中…");
        else if (st.message[0])
            snprintf(buf, sizeof(buf), "%s", st.message);
        else if (!st.enabled)
            snprintf(buf, sizeof(buf), "OTG 外接存储已关闭");
        else if (st.count > 0)
            snprintf(buf, sizeof(buf), "已挂载 %d 个 USB 存储", st.count);
        else
            snprintf(buf, sizeof(buf), "等待插入 USB 存储设备");
        settings_set_label_changed(g_otg_status_lbl, buf);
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
        settings_make_cat_badge(row, 14, (row_h - 36) / 2, "sd_storage",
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

void settings_build_otg_page(void)
{
    settings_build_header("USB OTG", "读取外接存储（U 盘 / 移动硬盘）");

    lv_obj_t * toggle = shelf_ui_box(g_settings.root, SHELF_MARGIN_X, 128, SHELF_CONTENT_W, 70);
    lv_obj_add_style(toggle, &g_shelf_styles.card_md, 0);
    lv_obj_add_style(toggle, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_flag(toggle, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(toggle, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(toggle, otg_toggle_cb, LV_EVENT_SHORT_CLICKED, NULL);

    settings_make_cat_badge(toggle, 16, 17, "usb",
                            SHELF_COL_CAT_CONNECT_BG, SHELF_COL_CAT_CONNECT_FG);
    lv_obj_t * t1 = shelf_ui_label(toggle, "读取外接存储", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(t1, 64, 14);
    lv_obj_t * t2 = shelf_ui_label(toggle, "挂载至存储卡 USB1…USB4 目录",
                                   SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(t2, 64, 41);

    shelf_ui_switch_create(&g_otg_switch, toggle, SHELF_CONTENT_W - 56 - 12, 11,
                           false, SHELF_COL_SECONDARY, otg_toggle_cb, NULL);

    g_otg_rescan_btn = shelf_ui_button(g_settings.root, 20, 212, 146, 44, SHELF_BTN_FILLED,
                                       "refresh", "重新扫描", otg_rescan_cb, NULL);

    g_otg_status_lbl = shelf_ui_label(g_settings.root, "",
                                      SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_set_pos(g_otg_status_lbl, 178, 224);
    lv_obj_set_size(g_otg_status_lbl, 282, 22);
    lv_label_set_long_mode(g_otg_status_lbl, LV_LABEL_LONG_DOT);

    lv_obj_t * hint = shelf_ui_label(g_settings.root,
                                     "支持 FAT32 / exFAT / NTFS / ext4。挂载后可在「文件」→ 存储卡中访问 USB 目录。",
                                     SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(hint, 26, 268);
    lv_obj_set_size(hint, SHELF_CONTENT_W - 12, 38);
    lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);

    g_otg_list = shelf_ui_scroll_col(g_settings.root, SHELF_MARGIN_X, 314,
                                     SHELF_CONTENT_W, SHELF_HOME_SAFE_Y - 314);
    g_settings.active_scroll = g_otg_list;

    g_otg_sig = 0;
    otg_refresh_ui(true);
}

void settings_connect_tick(void)
{
    if (g_settings.page == PAGE_WIFI) {
        wifi_refresh_ui(false);
    } else if (g_settings.page == PAGE_BT) {
        bt_refresh_ui(false);
    } else if (g_settings.page == PAGE_OTG) {
        otg_refresh_ui(false);
    }
}
