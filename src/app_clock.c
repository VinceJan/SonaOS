#include "shelf_ui_kit.h"
#include "shelf_app_api.h"
#include "shelf_clock.h"
#include "shelf_notify.h"
#include "shelf_services.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define TAB_CLOCK     0
#define TAB_ALARM     1
#define TAB_STOPWATCH 2
#define TAB_TIMER     3

#define SW_MAX_LAPS   30
#define TMR_PRESETS   6

void shelf_clock_bg_tick(void);

static const char * const k_tab_names[4] = { "时钟", "闹钟", "秒表", "计时" };

static const char * const k_tmr_preset_labels[TMR_PRESETS] = {
    "1分", "3分", "5分", "10分", "15分", "30分",
};
static const uint64_t k_tmr_preset_ms[TMR_PRESETS] = {
    60000ull, 180000ull, 300000ull, 600000ull, 900000ull, 1800000ull,
};

/* Core shell widgets */
static lv_obj_t * g_parent;
static shelf_seg_tabs_t g_tabs;
static lv_obj_t * g_content;
static lv_timer_t * g_timer;
static int g_tab;

/* Clock tab widgets */
static lv_obj_t * g_time_label;
static lv_obj_t * g_sec_label;
static lv_obj_t * g_date_label;
static lv_obj_t * g_sec_bar;
static lv_obj_t * g_rtc_note;
static int g_clk_last_valid = -1;
static int g_clk_last_sec = -1;
static int g_clk_last_min = -1;
static int g_clk_last_hour = -1;
static int g_clk_last_mday = -1;
static char g_tmr_last_text[32];
static int32_t g_tmr_last_permille = -1;
static char g_tmr_last_state[48];
static char g_tmr_last_main[24];
static int g_tmr_last_done = -1;

/* Alarm tab widgets & modal state */
static shelf_switch_t g_alarm_sw[SHELF_CLOCK_MAX_ALARMS];
static lv_obj_t * g_alarm_time_lbl[SHELF_CLOCK_MAX_ALARMS];
static lv_obj_t * g_alarm_sub_lbl[SHELF_CLOCK_MAX_ALARMS];
static lv_obj_t * g_modal;
static lv_obj_t * g_alarm_hour_roller;
static lv_obj_t * g_alarm_min_roller;
static int g_pending_del_alarm = -1;

/* Stopwatch state & widgets */
static lv_obj_t * g_sw_time;
static lv_obj_t * g_sw_status;
static lv_obj_t * g_sw_main_lbl;
static lv_obj_t * g_sw_aux_lbl;
static lv_obj_t * g_sw_laps;
static lv_obj_t * g_sw_empty;
static bool g_sw_running;
static uint64_t g_sw_started;
static uint64_t g_sw_accum;
static uint64_t g_sw_lap_start;
static uint64_t g_sw_laps_ms[SW_MAX_LAPS];
static uint64_t g_sw_totals_ms[SW_MAX_LAPS];
static int g_sw_lap_count;

/* Countdown Timer state & widgets */
static lv_obj_t * g_tmr_arc;
static lv_obj_t * g_tmr_time;
static lv_obj_t * g_tmr_state;
static lv_obj_t * g_tmr_done_badge;
static lv_obj_t * g_tmr_main_lbl;
static lv_obj_t * g_tmr_chips[TMR_PRESETS];
static uint64_t g_tmr_duration_ms = 300000ull; /* Default 5 min */
static uint64_t g_tmr_remaining_ms = 300000ull;
static uint64_t g_tmr_end_ms;
static int g_tmr_preset_idx = 2;
static bool g_tmr_running;
static bool g_tmr_done;

static void show_tab_ex(int tab, bool animate);
static void clock_bg_tick(void);

static uint64_t mono_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t) ts.tv_sec * 1000ull + (uint64_t) ts.tv_nsec / 1000000ull;
}

static void format_elapsed(uint64_t ms, char * out, size_t cap)
{
    unsigned long long cs = (unsigned long long) (ms / 10ull) % 100ull;
    unsigned long long sec = (unsigned long long) (ms / 1000ull) % 60ull;
    unsigned long long min = (unsigned long long) (ms / 60000ull) % 60ull;
    unsigned long long hour = (unsigned long long) (ms / 3600000ull);
    if (hour > 0) {
        snprintf(out, cap, "%02llu:%02llu:%02llu.%02llu", hour, min, sec, cs);
    } else {
        snprintf(out, cap, "%02llu:%02llu.%02llu", min, sec, cs);
    }
}

static void format_countdown(uint64_t ms, char * out, size_t cap)
{
    /* Ceiling to whole seconds while running so 00:01 holds until zero */
    uint64_t total_sec = (ms + 999ull) / 1000ull;
    if (ms == 0) total_sec = 0;
    unsigned long long sec = (unsigned long long) (total_sec % 60ull);
    unsigned long long min = (unsigned long long) ((total_sec / 60ull) % 60ull);
    unsigned long long hour = (unsigned long long) (total_sec / 3600ull);
    if (hour > 0) {
        snprintf(out, cap, "%02llu:%02llu:%02llu", hour, min, sec);
    } else {
        snprintf(out, cap, "%02llu:%02llu", min, sec);
    }
}

/* ======================================================== Tab 0: Clock */

static void clock_refresh_ui(void)
{
    if (g_tab != TAB_CLOCK || !g_time_label) return;
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);

    int valid = (tm.tm_year + 1900 >= 2020) ? 1 : 0;
    if (!valid) {
        if (g_clk_last_valid == 0) return;
        g_clk_last_valid = 0;
        g_clk_last_sec = g_clk_last_min = g_clk_last_hour = g_clk_last_mday = -1;
        lv_label_set_text(g_time_label, "--:--");
        if (g_sec_label) lv_label_set_text(g_sec_label, ":--");
        if (g_date_label) lv_label_set_text(g_date_label, "等待系统校时");
        if (g_sec_bar) lv_bar_set_value(g_sec_bar, 0, LV_ANIM_OFF);
        if (g_rtc_note) {
            lv_label_set_text(g_rtc_note, "RTC 时间不可用，请联网或校准系统时间");
            lv_obj_remove_flag(g_rtc_note, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }

    if (g_clk_last_valid == 1 && tm.tm_sec == g_clk_last_sec &&
        tm.tm_min == g_clk_last_min && tm.tm_hour == g_clk_last_hour &&
        tm.tm_mday == g_clk_last_mday) {
        return;
    }

    if (g_clk_last_valid != 1 && g_rtc_note) {
        lv_obj_add_flag(g_rtc_note, LV_OBJ_FLAG_HIDDEN);
    }
    g_clk_last_valid = 1;

    if (tm.tm_hour != g_clk_last_hour || tm.tm_min != g_clk_last_min) {
        g_clk_last_hour = tm.tm_hour;
        g_clk_last_min = tm.tm_min;
        char tbuf[16];
        snprintf(tbuf, sizeof(tbuf), "%02d:%02d", tm.tm_hour, tm.tm_min);
        lv_label_set_text(g_time_label, tbuf);
    }
    if (tm.tm_sec != g_clk_last_sec) {
        g_clk_last_sec = tm.tm_sec;
        char sbuf[12];
        snprintf(sbuf, sizeof(sbuf), ":%02d", tm.tm_sec);
        if (g_sec_label) lv_label_set_text(g_sec_label, sbuf);
        if (g_sec_bar) lv_bar_set_value(g_sec_bar, tm.tm_sec, LV_ANIM_OFF);
    }
    if (tm.tm_mday != g_clk_last_mday) {
        g_clk_last_mday = tm.tm_mday;
        static const char * const wd[] = { "日", "一", "二", "三", "四", "五", "六" };
        char dbuf[64];
        snprintf(dbuf, sizeof(dbuf), "%04d年%02d月%02d日  星期%s",
                 tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, wd[tm.tm_wday % 7]);
        if (g_date_label) lv_label_set_text(g_date_label, dbuf);
    }
}

static void build_clock_tab(void)
{
    /* Centerpiece Porcelain timepiece card */
    lv_obj_t * card = shelf_ui_card_create(g_content, 0, 28, SHELF_CONTENT_W, 318);

    /* Top studio badge */
    lv_obj_t * pill = shelf_ui_box(card, 0, 26, LV_SIZE_CONTENT, 30);
    lv_obj_add_style(pill, &g_shelf_styles.pill, 0);
    lv_obj_set_style_pad_hor(pill, 14, 0);
    lv_obj_set_flex_flow(pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(pill, 7, 0);
    lv_obj_align(pill, LV_ALIGN_TOP_MID, 0, 26);

    lv_obj_t * dot = shelf_ui_box(pill, 0, 0, 8, 8);
    lv_obj_set_style_bg_color(dot, lv_color_hex(SHELF_COL_PRIMARY), 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(dot, 4, 0);
    shelf_ui_label(pill, "本地时间", SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_VARIANT);

    /* Monumental HH:MM time readout — strictly centered within card width */
    g_time_label = shelf_ui_label(card, "--:--", SHELF_FONT_HERO, SHELF_COL_ON_SURFACE);
    lv_obj_set_width(g_time_label, LV_PCT(100));
    lv_obj_set_style_text_align(g_time_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(g_time_label, LV_ALIGN_TOP_MID, 0, 74);

    /* Crisp live seconds pill */
    lv_obj_t * sec_pill = shelf_ui_box(card, 0, 166, 74, 30);
    lv_obj_add_style(sec_pill, &g_shelf_styles.pill_active, 0);
    lv_obj_align(sec_pill, LV_ALIGN_TOP_MID, 0, 166);
    g_sec_label = shelf_ui_label(sec_pill, ":00", SHELF_FONT_BODY_LG, SHELF_COL_PRIMARY);
    lv_obj_center(g_sec_label);

    /* Date & weekday */
    g_date_label = shelf_ui_label(card, "", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_set_width(g_date_label, LV_PCT(100));
    lv_obj_set_style_text_align(g_date_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(g_date_label, LV_ALIGN_TOP_MID, 0, 212);

    /* Subtle 60-second Terracotta sweep bar */
    g_sec_bar = lv_bar_create(card);
    lv_obj_remove_style_all(g_sec_bar);
    lv_obj_set_size(g_sec_bar, 360, 6);
    lv_obj_align(g_sec_bar, LV_ALIGN_TOP_MID, 0, 272);
    lv_bar_set_range(g_sec_bar, 0, 59);
    lv_obj_set_style_bg_color(g_sec_bar, lv_color_hex(SHELF_COL_SURFACE_CONTAINER), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(g_sec_bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(g_sec_bar, 3, LV_PART_MAIN);
    lv_obj_set_style_bg_color(g_sec_bar, lv_color_hex(SHELF_COL_PRIMARY), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(g_sec_bar, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(g_sec_bar, 3, LV_PART_INDICATOR);
    lv_obj_clear_flag(g_sec_bar, LV_OBJ_FLAG_CLICKABLE);

    /* Optional next active alarm summary card */
    int active_alarms = 0;
    int first_h = 0, first_m = 0;
    int total = shelf_clock_alarm_count();
    for (int i = 0; i < total; i++) {
        const shelf_alarm_t * a = shelf_clock_alarm_get(i);
        if (a && a->enabled) {
            if (active_alarms == 0) {
                first_h = a->hour;
                first_m = a->minute;
            }
            active_alarms++;
        }
    }
    if (active_alarms > 0) {
        lv_obj_t * summary = shelf_ui_box(g_content, 0, 368, SHELF_CONTENT_W, 74);
        lv_obj_add_style(summary, &g_shelf_styles.card_md, 0);

        lv_obj_t * badge = shelf_ui_box(summary, 18, 17, 40, 40);
        lv_obj_add_style(badge, &g_shelf_styles.pill_active, 0);
        shelf_ui_icon(badge, "alarm", 9, 9, 22, SHELF_COL_PRIMARY);

        char sub_txt[48];
        snprintf(sub_txt, sizeof(sub_txt), "已开启 %d 个闹钟", active_alarms);
        lv_obj_t * st = shelf_ui_label(summary, "闹钟提醒", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
        lv_obj_set_pos(st, 72, 16);
        lv_obj_t * ss = shelf_ui_label(summary, sub_txt, SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(ss, 72, 42);

        char abuf[16];
        snprintf(abuf, sizeof(abuf), "%02d:%02d", first_h, first_m);
        lv_obj_t * at = shelf_ui_label(summary, abuf, SHELF_FONT_TITLE_MD, SHELF_COL_PRIMARY);
        lv_obj_set_style_text_align(at, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_pos(at, SHELF_CONTENT_W - 120, 23);
        lv_obj_set_width(at, 100);
    }

    g_rtc_note = shelf_ui_label(g_content, "", SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_width(g_rtc_note, LV_PCT(100));
    lv_obj_set_style_text_align(g_rtc_note, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(g_rtc_note, LV_ALIGN_TOP_MID, 0, 464);
    lv_obj_add_flag(g_rtc_note, LV_OBJ_FLAG_HIDDEN);

    clock_refresh_ui();
}

/* ======================================================== Tab 1: Alarm */

static void alarm_close_modal(void)
{
    if (g_modal) {
        lv_obj_delete(g_modal);
        g_modal = NULL;
    }
    g_alarm_hour_roller = NULL;
    g_alarm_min_roller = NULL;
    g_pending_del_alarm = -1;
}

static void alarm_modal_cancel_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    alarm_close_modal();
}

static void alarm_modal_card_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
}

static void alarm_add_confirm_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int hour = g_alarm_hour_roller ? (int) lv_roller_get_selected(g_alarm_hour_roller) : 0;
    int minute = g_alarm_min_roller ? (int) lv_roller_get_selected(g_alarm_min_roller) : 0;
    bool added = shelf_clock_alarm_add(hour, minute);
    alarm_close_modal();
    if (!added) {
        shelf_svc_toast("最多添加 8 个闹钟");
        return;
    }
    show_tab_ex(TAB_ALARM, false);
}

static void alarm_add_btn_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (shelf_clock_alarm_count() >= SHELF_CLOCK_MAX_ALARMS) {
        shelf_svc_toast("最多添加 8 个闹钟");
        return;
    }
    alarm_close_modal();

    g_modal = shelf_ui_box(g_parent, 0, 0, SHELF_W, SHELF_H);
    lv_obj_add_style(g_modal, &g_shelf_styles.scrim, 0);
    lv_obj_add_flag(g_modal, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_modal, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_modal, alarm_modal_cancel_cb, LV_EVENT_SHORT_CLICKED, NULL);

    const int cw = 392;
    const int ch = 368;
    lv_obj_t * card = shelf_ui_card_create(g_modal, (SHELF_W - cw) / 2, (SHELF_H - ch) / 2, cw, ch);
    lv_obj_set_style_radius(card, SHELF_RAD_XXL, 0);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(card, alarm_modal_card_cb, LV_EVENT_SHORT_CLICKED, NULL);

    lv_obj_t * title = shelf_ui_label(card, "添加闹钟", SHELF_FONT_TITLE_MD, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(title, 26, 24);
    lv_obj_t * sub = shelf_ui_label(card, "选择每日响铃时间", SHELF_FONT_BODY,
                                    SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(sub, 26, 56);

    /* Default picker selection to current time (or 07:30 if RTC unset) */
    int def_h = 7, def_m = 30;
    time_t now = time(NULL);
    struct tm tm;
    if (localtime_r(&now, &tm) && tm.tm_year + 1900 >= 2020) {
        def_h = tm.tm_hour;
        def_m = tm.tm_min;
    }

    static const char k_hours[] =
        "00\n01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n"
        "12\n13\n14\n15\n16\n17\n18\n19\n20\n21\n22\n23";
    static const char k_mins[] =
        "00\n01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n12\n13\n14\n"
        "15\n16\n17\n18\n19\n20\n21\n22\n23\n24\n25\n26\n27\n28\n29\n"
        "30\n31\n32\n33\n34\n35\n36\n37\n38\n39\n40\n41\n42\n43\n44\n"
        "45\n46\n47\n48\n49\n50\n51\n52\n53\n54\n55\n56\n57\n58\n59";

    /* Explicit roller pointers + Tactile Acoustic roller styling */
    g_alarm_hour_roller = lv_roller_create(card);
    lv_obj_set_pos(g_alarm_hour_roller, 60, 102);
    lv_obj_set_size(g_alarm_hour_roller, 114, 152);
    lv_roller_set_options(g_alarm_hour_roller, k_hours, LV_ROLLER_MODE_INFINITE);
    lv_roller_set_visible_row_count(g_alarm_hour_roller, 3);
    lv_roller_set_selected(g_alarm_hour_roller, (uint32_t) def_h, LV_ANIM_OFF);
    shelf_ui_style_roller(g_alarm_hour_roller);
    lv_obj_clear_flag(g_alarm_hour_roller, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_alarm_hour_roller, alarm_modal_card_cb, LV_EVENT_SHORT_CLICKED, NULL);

    lv_obj_t * colon = shelf_ui_label(card, ":", SHELF_FONT_TITLE_LG, SHELF_COL_ON_SURFACE);
    lv_obj_align(colon, LV_ALIGN_TOP_MID, 0, 156);

    g_alarm_min_roller = lv_roller_create(card);
    lv_obj_set_pos(g_alarm_min_roller, cw - 60 - 114, 102);
    lv_obj_set_size(g_alarm_min_roller, 114, 152);
    lv_roller_set_options(g_alarm_min_roller, k_mins, LV_ROLLER_MODE_INFINITE);
    lv_roller_set_visible_row_count(g_alarm_min_roller, 3);
    lv_roller_set_selected(g_alarm_min_roller, (uint32_t) def_m, LV_ANIM_OFF);
    shelf_ui_style_roller(g_alarm_min_roller);
    lv_obj_clear_flag(g_alarm_min_roller, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_alarm_min_roller, alarm_modal_card_cb, LV_EVENT_SHORT_CLICKED, NULL);

    /* Visible Secondary Cancel + Filled Terracotta Save pills */
    shelf_ui_button(card, 24, ch - 74, 166, SHELF_TOUCH_MIN,
                    SHELF_BTN_SECONDARY, NULL, "取消", alarm_modal_cancel_cb, NULL);
    shelf_ui_button(card, 202, ch - 74, 166, SHELF_TOUCH_MIN,
                    SHELF_BTN_FILLED, NULL, "保存", alarm_add_confirm_cb, NULL);
}

static void alarm_row_toggle_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= SHELF_CLOCK_MAX_ALARMS) return;
    const shelf_alarm_t * a = shelf_clock_alarm_get(idx);
    if (!a) return;
    bool next = !a->enabled;
    shelf_clock_alarm_set_enabled(idx, next);
    shelf_ui_switch_set(&g_alarm_sw[idx], next, true);
    if (g_alarm_time_lbl[idx]) {
        lv_obj_set_style_text_color(g_alarm_time_lbl[idx],
                                    lv_color_hex(next ? SHELF_COL_ON_SURFACE : SHELF_COL_ON_SURFACE_MUTED), 0);
    }
    if (g_alarm_sub_lbl[idx]) {
        lv_label_set_text(g_alarm_sub_lbl[idx], next ? "每日 · 已开启" : "每日 · 已关闭");
        lv_obj_set_style_text_color(g_alarm_sub_lbl[idx],
                                    lv_color_hex(next ? SHELF_COL_PRIMARY : SHELF_COL_ON_SURFACE_MUTED), 0);
    }
}

static void alarm_del_confirm_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = g_pending_del_alarm;
    alarm_close_modal();
    if (idx >= 0) {
        shelf_clock_alarm_remove(idx);
        show_tab_ex(TAB_ALARM, false);
    }
}

static void alarm_row_del_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (!g_parent) return;
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    const shelf_alarm_t * a = shelf_clock_alarm_get(idx);
    if (!a) return;
    alarm_close_modal();
    g_pending_del_alarm = idx;
    char body[96];
    snprintf(body, sizeof(body), "确定要删除 %02d:%02d 的每日闹钟吗？", a->hour, a->minute);
    g_modal = shelf_ui_confirm_dialog(g_parent, "删除闹钟？", body,
                                      "删除", true,
                                      alarm_del_confirm_cb,
                                      alarm_modal_cancel_cb,
                                      NULL);
}

static void build_alarm_tab(void)
{
    memset(g_alarm_sw, 0, sizeof(g_alarm_sw));
    memset(g_alarm_time_lbl, 0, sizeof(g_alarm_time_lbl));
    memset(g_alarm_sub_lbl, 0, sizeof(g_alarm_sub_lbl));

    int count = shelf_clock_alarm_count();
    if (count == 0) {
        lv_obj_t * empty = shelf_ui_empty_state(g_content, 92, "alarm",
                                                "还没有闹钟", "点击右下角按钮添加每日闹钟");
        /* shelf_ui_empty_state sets x=SHELF_MARGIN_X; align to 0 inside g_content */
        lv_obj_set_x(empty, 0);
    } else {
        lv_obj_t * list = shelf_ui_scroll_col(g_content, 0, 6, SHELF_CONTENT_W, 558);
        for (int i = 0; i < count && i < SHELF_CLOCK_MAX_ALARMS; i++) {
            const shelf_alarm_t * a = shelf_clock_alarm_get(i);
            if (!a) continue;

            lv_obj_t * row = shelf_ui_box(list, 0, i * 102, SHELF_CONTENT_W, 92);
            lv_obj_add_style(row, &g_shelf_styles.card_md, 0);

            char buf[16];
            snprintf(buf, sizeof(buf), "%02d:%02d", a->hour, a->minute);
            lv_obj_t * tl = shelf_ui_label(row, buf, SHELF_FONT_TITLE_LG,
                                           a->enabled ? SHELF_COL_ON_SURFACE : SHELF_COL_ON_SURFACE_MUTED);
            lv_obj_set_pos(tl, 20, 14);
            g_alarm_time_lbl[i] = tl;

            lv_obj_t * sl = shelf_ui_label(row, a->enabled ? "每日 · 已开启" : "每日 · 已关闭",
                                           SHELF_FONT_BODY,
                                           a->enabled ? SHELF_COL_PRIMARY : SHELF_COL_ON_SURFACE_MUTED);
            lv_obj_set_pos(sl, 20, 56);
            g_alarm_sub_lbl[i] = sl;

            shelf_ui_switch_create(&g_alarm_sw[i], row, 304, 22, a->enabled,
                                   SHELF_COL_PRIMARY, alarm_row_toggle_cb,
                                   (void *) (intptr_t) i);

            shelf_ui_button(row, 376, 22, SHELF_TOUCH_MIN, SHELF_TOUCH_MIN,
                            SHELF_BTN_ICON_TONAL, "delete", NULL,
                            alarm_row_del_cb, (void *) (intptr_t) i);
        }
        lv_obj_t * spacer = shelf_ui_box(list, 0, count * 102, 1, 88);
        lv_obj_clear_flag(spacer, LV_OBJ_FLAG_CLICKABLE);
    }

    /* Floating Terracotta FAB (56x56, r=18) positioned safely above y=754 */
    lv_obj_t * fab = shelf_ui_box(g_content, SHELF_CONTENT_W - 56, 500, 56, 56);
    lv_obj_add_style(fab, &g_shelf_styles.btn_filled, 0);
    lv_obj_add_style(fab, &g_shelf_styles.pressed_primary, LV_STATE_PRESSED);
    shelf_ui_add_tactile(fab, SHELF_TACTILE_NUDGE);
    lv_obj_set_style_radius(fab, 18, 0);
    lv_obj_add_flag(fab, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(fab, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(fab, alarm_add_btn_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_t * ic = shelf_ui_icon(fab, "alarm_add", 0, 0, 26, SHELF_COL_ON_PRIMARY);
    lv_obj_center(ic);
}

/* ======================================================== Tab 2: Stopwatch */

static uint64_t sw_elapsed(void)
{
    return g_sw_accum + (g_sw_running ? mono_ms() - g_sw_started : 0);
}

static void sw_rebuild_laps(bool animate_newest)
{
    if (!g_sw_laps) return;
    lv_obj_clean(g_sw_laps);

    if (g_sw_empty) {
        if (g_sw_lap_count == 0) lv_obj_remove_flag(g_sw_empty, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_sw_empty, LV_OBJ_FLAG_HIDDEN);
    }

    for (int i = g_sw_lap_count - 1, row = 0; i >= 0; i--, row++) {
        lv_obj_t * card = shelf_ui_box(g_sw_laps, 0, row * 62, SHELF_CONTENT_W, 54);
        lv_obj_add_style(card, &g_shelf_styles.card_sm, 0);

        char idx_txt[24];
        char lap_txt[32];
        char tot_txt[32];
        snprintf(idx_txt, sizeof(idx_txt), "计次 %02d", i + 1);
        format_elapsed(g_sw_laps_ms[i], lap_txt, sizeof(lap_txt));
        format_elapsed(g_sw_totals_ms[i], tot_txt, sizeof(tot_txt));

        lv_obj_t * l1 = shelf_ui_label(card, idx_txt, SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_VARIANT);
        lv_obj_set_pos(l1, 18, 17);

        char delta_txt[40];
        snprintf(delta_txt, sizeof(delta_txt), "+%s", lap_txt);
        lv_obj_t * l2 = shelf_ui_label(card, delta_txt, SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_width(l2, 160);
        lv_obj_set_style_text_align(l2, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(l2, LV_ALIGN_TOP_MID, 0, 17);

        lv_obj_t * l3 = shelf_ui_label(card, tot_txt, SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
        lv_obj_set_width(l3, 140);
        lv_obj_set_style_text_align(l3, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_pos(l3, SHELF_CONTENT_W - 158, 15);

        if (animate_newest) {
            if (row == 0) {
                shelf_anim_translate_y(card, -28, 0, SHELF_ANIM_SLIDE_MS,
                                       SHELF_CURVE_EASE_OUT, NULL);
                shelf_anim_opa(card, LV_OPA_TRANSP, LV_OPA_COVER, SHELF_ANIM_SLIDE_MS, NULL);
            } else {
                shelf_anim_translate_y(card, -62, 0, SHELF_ANIM_SLIDE_MS,
                                       SHELF_CURVE_EASE_OUT, NULL);
            }
        }
    }
}

static void sw_refresh_ui(void)
{
    if (g_tab != TAB_STOPWATCH || !g_sw_time) return;
    uint64_t el = sw_elapsed();
    char buf[32];
    format_elapsed(el, buf, sizeof(buf));
    lv_font_t * f = (el >= 3600000ull) ? SHELF_FONT_METRIC : SHELF_FONT_DISPLAY;
    if (f) lv_obj_set_style_text_font(g_sw_time, f, 0);
    lv_label_set_text(g_sw_time, buf);

    if (g_sw_status) {
        const char * st = g_sw_running ? "计时中" : (el > 0 ? "已暂停" : "准备就绪");
        uint32_t col = g_sw_running ? SHELF_COL_PRIMARY : SHELF_COL_ON_SURFACE_MUTED;
        lv_label_set_text(g_sw_status, st);
        lv_obj_set_style_text_color(g_sw_status, lv_color_hex(col), 0);
    }
    if (g_sw_main_lbl) {
        lv_label_set_text(g_sw_main_lbl, g_sw_running ? "暂停" : (el > 0 ? "继续" : "开始"));
    }
    if (g_sw_aux_lbl) {
        lv_label_set_text(g_sw_aux_lbl, g_sw_running ? "计次" : "重置");
    }
}

static void sw_main_cb(lv_event_t * e)
{
    (void) e;
    if (g_sw_running) {
        g_sw_accum = sw_elapsed();
        g_sw_running = false;
    } else {
        g_sw_started = mono_ms();
        g_sw_running = true;
    }
    sw_refresh_ui();
}

static void sw_aux_cb(lv_event_t * e)
{
    (void) e;
    if (g_sw_running) {
        if (g_sw_lap_count >= SW_MAX_LAPS) {
            shelf_svc_toast("最多记录 30 次计次");
            return;
        }
        uint64_t total = sw_elapsed();
        uint64_t lap = total - g_sw_lap_start;
        g_sw_lap_start = total;
        g_sw_laps_ms[g_sw_lap_count] = lap;
        g_sw_totals_ms[g_sw_lap_count] = total;
        g_sw_lap_count++;
        if (g_sw_laps) lv_obj_scroll_to_y(g_sw_laps, 0, LV_ANIM_OFF);
        sw_rebuild_laps(true);
    } else {
        g_sw_running = false;
        g_sw_accum = 0;
        g_sw_lap_start = 0;
        g_sw_lap_count = 0;
        sw_rebuild_laps(false);
    }
    sw_refresh_ui();
}

static void build_stopwatch_tab(void)
{
    lv_obj_t * hero = shelf_ui_card_create(g_content, 0, 8, SHELF_CONTENT_W, 156);

    g_sw_status = shelf_ui_label(hero, "准备就绪", SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_width(g_sw_status, LV_PCT(100));
    lv_obj_set_style_text_align(g_sw_status, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(g_sw_status, LV_ALIGN_TOP_MID, 0, 22);

    g_sw_time = shelf_ui_label(hero, "00:00.00", SHELF_FONT_DISPLAY, SHELF_COL_ON_SURFACE);
    lv_obj_set_width(g_sw_time, LV_PCT(100));
    lv_obj_set_style_text_align(g_sw_time, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(g_sw_time, LV_ALIGN_TOP_MID, 0, 58);

    /* Dual tactile pill buttons (h=52, w=213 each, gap=14) */
    lv_obj_t * aux = shelf_ui_button(g_content, 0, 182, 213, 52,
                                     SHELF_BTN_SECONDARY, NULL, "重置", sw_aux_cb, NULL);
    g_sw_aux_lbl = lv_obj_get_child(aux, 0);

    lv_obj_t * main_btn = shelf_ui_button(g_content, 227, 182, 213, 52,
                                          SHELF_BTN_FILLED, NULL, "开始", sw_main_cb, NULL);
    g_sw_main_lbl = lv_obj_get_child(main_btn, 0);

    g_sw_laps = shelf_ui_scroll_col(g_content, 0, 252, SHELF_CONTENT_W, 308);

    g_sw_empty = shelf_ui_label(g_content, "开始秒表后，点击左侧「计次」记录分段",
                                SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_width(g_sw_empty, LV_PCT(100));
    lv_obj_set_style_text_align(g_sw_empty, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(g_sw_empty, LV_ALIGN_TOP_MID, 0, 360);

    sw_rebuild_laps(false);
    sw_refresh_ui();
}

/* ======================================================== Tab 3: Timer */

static void tmr_refresh_ui(void)
{
    if (g_tab != TAB_TIMER || !g_tmr_time) return;

    char buf[32];
    format_countdown(g_tmr_remaining_ms, buf, sizeof(buf));
    if (strcmp(g_tmr_last_text, buf) != 0) {
        snprintf(g_tmr_last_text, sizeof(g_tmr_last_text), "%s", buf);
        lv_font_t * f = (g_tmr_remaining_ms >= 3600000ull) ? SHELF_FONT_METRIC : SHELF_FONT_DISPLAY;
        if (f) lv_obj_set_style_text_font(g_tmr_time, f, 0);
        lv_label_set_text(g_tmr_time, buf);
    }
    int done_i = g_tmr_done ? 1 : 0;
    if (done_i != g_tmr_last_done) {
        g_tmr_last_done = done_i;
        lv_obj_set_style_text_color(g_tmr_time,
                                    lv_color_hex(g_tmr_done ? SHELF_COL_PRIMARY : SHELF_COL_ON_SURFACE), 0);
        if (g_tmr_done_badge) {
            if (g_tmr_done) lv_obj_remove_flag(g_tmr_done_badge, LV_OBJ_FLAG_HIDDEN);
            else lv_obj_add_flag(g_tmr_done_badge, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (g_tmr_arc) {
        int32_t permille = 0;
        if (g_tmr_duration_ms > 0) {
            permille = (int32_t) ((g_tmr_remaining_ms * 1000ull) / g_tmr_duration_ms);
            if (permille < 0) permille = 0;
            if (permille > 1000) permille = 1000;
        }
        if (permille != g_tmr_last_permille) {
            g_tmr_last_permille = permille;
            lv_arc_set_value(g_tmr_arc, permille);
        }
    }

    if (g_tmr_state) {
        char st[48];
        uint32_t col = SHELF_COL_ON_SURFACE_MUTED;
        if (g_tmr_done) {
            snprintf(st, sizeof(st), "计时完成");
            col = SHELF_COL_PRIMARY;
        } else if (g_tmr_running) {
            snprintf(st, sizeof(st), "倒计时中");
            col = SHELF_COL_PRIMARY;
        } else if (g_tmr_remaining_ms < g_tmr_duration_ms) {
            snprintf(st, sizeof(st), "已暂停");
        } else {
            snprintf(st, sizeof(st), "%llu 分钟预设",
                     (unsigned long long) (g_tmr_duration_ms / 60000ull));
        }
        if (strcmp(g_tmr_last_state, st) != 0) {
            snprintf(g_tmr_last_state, sizeof(g_tmr_last_state), "%s", st);
            lv_label_set_text(g_tmr_state, st);
            lv_obj_set_style_text_color(g_tmr_state, lv_color_hex(col), 0);
        }
    }

    if (g_tmr_main_lbl) {
        const char * lbl = g_tmr_running ? "暂停" :
                           (g_tmr_done ? "重新开始" :
                            (g_tmr_remaining_ms < g_tmr_duration_ms ? "继续" : "开始"));
        if (strcmp(g_tmr_last_main, lbl) != 0) {
            snprintf(g_tmr_last_main, sizeof(g_tmr_last_main), "%s", lbl);
            lv_label_set_text(g_tmr_main_lbl, lbl);
        }
    }
}

static void tmr_tick_update(void)
{
    if (!g_tmr_running) return;
    uint64_t now = mono_ms();
    if (now >= g_tmr_end_ms) {
        g_tmr_remaining_ms = 0;
        g_tmr_running = false;
        g_tmr_done = true;
        shelf_svc_unregister_bg_tick(clock_bg_tick);
        char body[64];
        snprintf(body, sizeof(body), "%llu 分钟倒计时已结束",
                 (unsigned long long) (g_tmr_duration_ms / 60000ull));
        shelf_notify_post("clock", "timer_done", "计时器", body, 1);
        shelf_svc_toast(body);
    } else {
        g_tmr_remaining_ms = g_tmr_end_ms - now;
    }
    if (g_parent && g_tab == TAB_TIMER && g_tmr_time) {
        tmr_refresh_ui();
    }
}

static void clock_bg_tick(void)
{
    tmr_tick_update();
}

/* Compatibility shim while shelf_ui.c migrates to shelf_svc_run_bg_ticks(). */
void shelf_clock_bg_tick(void)
{
    tmr_tick_update();
}

static void tmr_preset_cb(lv_event_t * e)
{
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= TMR_PRESETS) return;
    uint64_t prev_ms = g_tmr_duration_ms;
    int32_t cur_arc = g_tmr_arc ? lv_arc_get_value(g_tmr_arc) : 1000;

    g_tmr_preset_idx = idx;
    g_tmr_duration_ms = k_tmr_preset_ms[idx];
    g_tmr_remaining_ms = g_tmr_duration_ms;
    g_tmr_running = false;
    g_tmr_done = false;
    shelf_svc_unregister_bg_tick(clock_bg_tick);

    for (int i = 0; i < TMR_PRESETS; i++) {
        shelf_ui_chip_set_selected(g_tmr_chips[i], i == idx);
    }

    if (g_tmr_arc) {
        int32_t from = cur_arc;
        if (from >= 980) {
            uint64_t denom = prev_ms > g_tmr_duration_ms ? prev_ms : g_tmr_duration_ms;
            if (denom == 0) denom = 1;
            if (prev_ms == g_tmr_duration_ms) {
                from = 360;
            } else {
                from = (int32_t) ((prev_ms * 1000ull) / denom);
                if (from < 200) from = 200;
                if (from > 820) from = 820;
            }
            lv_arc_set_value(g_tmr_arc, from);
        }
        shelf_anim_arc_to(g_tmr_arc, 1000, 240);
        g_tmr_last_permille = 1000;
    }
    tmr_refresh_ui();
}

static void tmr_main_cb(lv_event_t * e)
{
    (void) e;
    if (g_tmr_arc) shelf_anim_cancel(g_tmr_arc);
    if (g_tmr_running) {
        tmr_tick_update();
        g_tmr_running = false;
        shelf_svc_unregister_bg_tick(clock_bg_tick);
    } else {
        if (g_tmr_done || g_tmr_remaining_ms == 0) {
            g_tmr_remaining_ms = g_tmr_duration_ms;
            g_tmr_done = false;
        }
        g_tmr_end_ms = mono_ms() + g_tmr_remaining_ms;
        g_tmr_running = true;
        shelf_svc_register_bg_tick(clock_bg_tick);
    }
    tmr_refresh_ui();
}

static void tmr_reset_cb(lv_event_t * e)
{
    (void) e;
    g_tmr_running = false;
    g_tmr_done = false;
    g_tmr_remaining_ms = g_tmr_duration_ms;
    shelf_svc_unregister_bg_tick(clock_bg_tick);
    if (g_tmr_arc && lv_arc_get_value(g_tmr_arc) < 1000) {
        shelf_anim_arc_to(g_tmr_arc, 1000, 240);
        g_tmr_last_permille = 1000;
    }
    tmr_refresh_ui();
}

static void build_timer_tab(void)
{
    memset(g_tmr_chips, 0, sizeof(g_tmr_chips));

    /* Centerpiece Porcelain dial card */
    lv_obj_t * card = shelf_ui_card_create(g_content, 0, 8, SHELF_CONTENT_W, 310);

    g_tmr_arc = lv_arc_create(card);
    lv_obj_remove_style_all(g_tmr_arc);
    lv_obj_set_size(g_tmr_arc, 236, 236);
    lv_obj_align(g_tmr_arc, LV_ALIGN_TOP_MID, 0, 22);
    lv_arc_set_rotation(g_tmr_arc, 270);
    lv_arc_set_bg_angles(g_tmr_arc, 0, 360);
    lv_arc_set_range(g_tmr_arc, 0, 1000);
    lv_arc_set_mode(g_tmr_arc, LV_ARC_MODE_NORMAL);
    lv_obj_clear_flag(g_tmr_arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_color(g_tmr_arc, lv_color_hex(SHELF_COL_SURFACE_CONTAINER), LV_PART_MAIN);
    lv_obj_set_style_arc_width(g_tmr_arc, 10, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(g_tmr_arc, true, LV_PART_MAIN);
    lv_obj_set_style_arc_color(g_tmr_arc, lv_color_hex(SHELF_COL_PRIMARY), LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(g_tmr_arc, 10, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(g_tmr_arc, true, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(g_tmr_arc, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_style_pad_all(g_tmr_arc, 0, LV_PART_KNOB);

    g_tmr_time = shelf_ui_label(card, "05:00", SHELF_FONT_DISPLAY, SHELF_COL_ON_SURFACE);
    lv_obj_set_width(g_tmr_time, 200);
    lv_obj_set_style_text_align(g_tmr_time, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(g_tmr_time, LV_ALIGN_TOP_MID, 0, 100);

    g_tmr_state = shelf_ui_label(card, "5 分钟预设", SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_width(g_tmr_state, 180);
    lv_obj_set_style_text_align(g_tmr_state, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(g_tmr_state, LV_ALIGN_TOP_MID, 0, 162);

    g_tmr_done_badge = shelf_ui_badge(card, "倒计时已结束",
                                      SHELF_COL_PRIMARY_CONTAINER, SHELF_COL_PRIMARY);
    lv_obj_align(g_tmr_done_badge, LV_ALIGN_TOP_MID, 0, 270);
    lv_obj_add_flag(g_tmr_done_badge, LV_OBJ_FLAG_HIDDEN);

    /* 2x3 Preset chips (w=140, h=46, gap=10 -> 3*140+20=440) */
    for (int i = 0; i < TMR_PRESETS; i++) {
        int col = i % 3;
        int row = i / 3;
        int cx = col * (140 + 10);
        int cy = 336 + row * (46 + 10);
        g_tmr_chips[i] = shelf_ui_chip(g_content, cx, cy, 140, 46,
                                       k_tmr_preset_labels[i],
                                       i == g_tmr_preset_idx,
                                       tmr_preset_cb, (void *) (intptr_t) i);
    }

    /* Dual tactile pill buttons (y=460, h=52 -> screen y=694 <= 754) */
    shelf_ui_button(g_content, 0, 460, 213, 52,
                    SHELF_BTN_SECONDARY, NULL, "重置", tmr_reset_cb, NULL);

    lv_obj_t * main_btn = shelf_ui_button(g_content, 227, 460, 213, 52,
                                          SHELF_BTN_FILLED, NULL, "开始", tmr_main_cb, NULL);
    g_tmr_main_lbl = lv_obj_get_child(main_btn, 0);

    tmr_tick_update();
    tmr_refresh_ui();
}

/* ======================================================== Tab Shell & Lifecycle */

static void clear_tab_ptrs(void)
{
    if (g_tmr_arc) shelf_anim_cancel(g_tmr_arc);
    g_time_label = NULL;
    g_sec_label = NULL;
    g_date_label = NULL;
    g_sec_bar = NULL;
    g_rtc_note = NULL;
    g_clk_last_valid = -1;
    g_clk_last_sec = -1;
    g_clk_last_min = -1;
    g_clk_last_hour = -1;
    g_clk_last_mday = -1;
    g_tmr_last_text[0] = '\0';
    g_tmr_last_permille = -1;
    g_tmr_last_state[0] = '\0';
    g_tmr_last_main[0] = '\0';
    g_tmr_last_done = -1;
    memset(g_alarm_sw, 0, sizeof(g_alarm_sw));
    memset(g_alarm_time_lbl, 0, sizeof(g_alarm_time_lbl));
    memset(g_alarm_sub_lbl, 0, sizeof(g_alarm_sub_lbl));
    g_sw_time = NULL;
    g_sw_status = NULL;
    g_sw_main_lbl = NULL;
    g_sw_aux_lbl = NULL;
    g_sw_laps = NULL;
    g_sw_empty = NULL;
    g_tmr_arc = NULL;
    g_tmr_time = NULL;
    g_tmr_state = NULL;
    g_tmr_done_badge = NULL;
    g_tmr_main_lbl = NULL;
    memset(g_tmr_chips, 0, sizeof(g_tmr_chips));
}

static void show_tab_ex(int tab, bool animate)
{
    alarm_close_modal();
    if (tab < 0 || tab > TAB_TIMER) tab = TAB_CLOCK;
    int prev_tab = g_tab;
    int dir = (tab > prev_tab) ? +1 : (tab < prev_tab) ? -1 : 0;
    g_tab = tab;
    if (!g_content) return;

    shelf_anim_cancel(g_content);
    clear_tab_ptrs();
    lv_obj_clean(g_content);
    shelf_ui_seg_tabs_set_active(&g_tabs, tab, animate);

    if (tab == TAB_CLOCK) build_clock_tab();
    else if (tab == TAB_ALARM) build_alarm_tab();
    else if (tab == TAB_STOPWATCH) build_stopwatch_tab();
    else build_timer_tab();

    if (animate && dir != 0) {
        shelf_anim_page_slide(g_content, dir, 120);
    }
}

static void tab_cb(lv_event_t * e)
{
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx == g_tab) return;
    show_tab_ex(idx, true);
}

static void timer_cb(lv_timer_t * timer)
{
    (void) timer;
    clock_refresh_ui();
    if (g_tab == TAB_STOPWATCH && g_sw_running && g_sw_time) sw_refresh_ui();
    tmr_tick_update();
}

static bool clock_back_handler(void)
{
    if (g_modal) {
        alarm_close_modal();
        return true;
    }
    return false;
}

static void app_create(lv_obj_t * parent, const shelf_app_t * app)
{
    (void) app;
    g_parent = parent;
    g_modal = NULL;
    g_alarm_hour_roller = NULL;
    g_alarm_min_roller = NULL;
    g_pending_del_alarm = -1;
    g_tab = TAB_CLOCK;
    clear_tab_ptrs();
    shelf_clock_init();
    shelf_svc_set_back_handler(clock_back_handler);
    if (g_tmr_running) {
        shelf_svc_register_bg_tick(clock_bg_tick);
    }

    shelf_ui_apply_page(parent, false);
    shelf_ui_header_large(parent, "时钟", NULL, NULL, NULL, NULL, NULL);

    shelf_ui_seg_tabs_create(&g_tabs, parent, SHELF_MARGIN_X, 118, SHELF_CONTENT_W, 48,
                             k_tab_names, 4, TAB_CLOCK, true, tab_cb);

    /* Content container aligned to SHELF_CONTENT_W (440px), clears y=754 home bar */
    g_content = shelf_ui_box(parent, SHELF_MARGIN_X, 182,
                             SHELF_CONTENT_W, SHELF_HOME_SAFE_Y - 182);
    show_tab_ex(TAB_CLOCK, false);
    g_timer = lv_timer_create(timer_cb, 50, NULL);
}

static void app_tick(void)
{
    tmr_tick_update();
}

static void app_destroy(void)
{
    shelf_svc_set_back_handler(NULL);
    alarm_close_modal();
    if (g_content) shelf_anim_cancel(g_content);
    if (g_timer) {
        lv_timer_delete(g_timer);
        g_timer = NULL;
    }
    g_parent = NULL;
    g_content = NULL;
    memset(&g_tabs, 0, sizeof(g_tabs));
    clear_tab_ptrs();
}

static const shelf_app_ops_t g_clock_ops = {
    .id = "clock",
    .create = app_create,
    .tick = app_tick,
    .destroy = app_destroy,
};
SHELF_APP_REGISTER(g_clock_ops);
