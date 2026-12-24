#define _GNU_SOURCE
#include "shelf_ui_kit.h"
#include "shelf_app_api.h"
#include "shelf_ime.h"
#include "shelf_notes.h"
#include "shelf_notify.h"
#include "shelf_services.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>

#define NOTES_INITIAL_MAX 96
#define NOTE_LIST_Y       200
#define NOTE_CARD_H       96
#define NOTE_CARD_GAP     10
#define NOTE_SHEET_Y      104
#define NOTE_SHEET_H_FULL (SHELF_HOME_SAFE_Y - 112)

static lv_obj_t * g_parent;
static lv_obj_t * g_page_list;
static lv_obj_t * g_page_edit;
static lv_obj_t * g_count_sub;
static lv_obj_t * g_search;
static lv_obj_t * g_list;
static lv_obj_t * g_fab;
static lv_obj_t * g_fab_lbl;
static lv_obj_t * g_empty;
static lv_obj_t * g_empty_search;
static lv_obj_t * g_sheet;
static lv_obj_t * g_save_btn;
static lv_obj_t * g_saved_icon;
static lv_obj_t * g_title;
static lv_obj_t * g_body;
static lv_obj_t * g_status;
static lv_obj_t * g_modal;
static shelf_collapsible_header_t g_collapsible;
static int32_t g_last_list_sy;
static bool g_fab_compact;
static char g_pending_delete[SHELF_NOTE_FILE_MAX];
static char g_cur_file[SHELF_NOTE_FILE_MAX];
static bool g_delete_from_editor;
static bool g_dirty;
static bool g_loading;
static uint32_t g_last_edit_tick;
static shelf_note_info_t * g_items;
static int g_item_count;

static void show_list_page(bool animate);
static void show_edit_page(const char * file);
static void rebuild_list(void);

static int utf8_chars(const char * s)
{
    if (!s) return 0;
    int n = 0;
    for (const unsigned char * p = (const unsigned char *) s; *p; p++) {
        if ((*p & 0xC0) != 0x80) n++;
    }
    return n;
}

static void update_save_btn(void)
{
    if (!g_save_btn) return;
    lv_obj_remove_style(g_save_btn, &g_shelf_styles.btn_filled, 0);
    lv_obj_remove_style(g_save_btn, &g_shelf_styles.btn_secondary, 0);
    lv_obj_remove_style(g_save_btn, &g_shelf_styles.pressed_primary, LV_STATE_PRESSED);
    lv_obj_remove_style(g_save_btn, &g_shelf_styles.pressed_tonal, LV_STATE_PRESSED);
    if (g_dirty) {
        lv_obj_add_style(g_save_btn, &g_shelf_styles.btn_filled, 0);
        lv_obj_add_style(g_save_btn, &g_shelf_styles.pressed_primary, LV_STATE_PRESSED);
    } else {
        lv_obj_add_style(g_save_btn, &g_shelf_styles.btn_secondary, 0);
        lv_obj_add_style(g_save_btn, &g_shelf_styles.pressed_tonal, LV_STATE_PRESSED);
    }
    uint32_t fg = g_dirty ? SHELF_COL_ON_PRIMARY : SHELF_COL_ON_SURFACE_MUTED;
    uint32_t n = lv_obj_get_child_count(g_save_btn);
    for (uint32_t i = 0; i < n; i++) {
        lv_obj_t * ch = lv_obj_get_child(g_save_btn, (int32_t) i);
        if (lv_obj_check_type(ch, &lv_label_class)) {
            lv_obj_set_style_text_color(ch, lv_color_hex(fg), 0);
        } else if (lv_obj_check_type(ch, &lv_image_class)) {
            lv_obj_set_style_image_recolor(ch, lv_color_hex(fg), 0);
        }
    }
    shelf_ui_set_disabled(g_save_btn, !g_dirty);
}

static void update_status(const char * state)
{
    if (g_status) {
        int chars = (g_title ? utf8_chars(lv_textarea_get_text(g_title)) : 0) +
                    (g_body ? utf8_chars(lv_textarea_get_text(g_body)) : 0);
        char buf[64];
        snprintf(buf, sizeof(buf), "%d 字 · %s", chars, state ? state : "");
        lv_label_set_text(g_status, buf);
    }
    update_save_btn();
}

static void notes_ime_vis_cb(bool open, int height)
{
    if (!g_sheet || !g_body) return;
    int sheet_h = NOTE_SHEET_H_FULL;
    if (open && height > 0) {
        sheet_h = (SHELF_H - height - 10) - NOTE_SHEET_Y;
        if (sheet_h < 160) sheet_h = 160;
        if (sheet_h > NOTE_SHEET_H_FULL) sheet_h = NOTE_SHEET_H_FULL;
    }
    int body_h = sheet_h - 84;
    if (body_h < 72) body_h = 72;
    lv_obj_set_height(g_sheet, sheet_h);
    lv_obj_set_height(g_body, body_h);
    if (open && shelf_ime_target() == g_body) {
        lv_obj_update_layout(g_body);
        lv_textarea_set_cursor_pos(g_body, (int32_t) lv_textarea_get_cursor_pos(g_body));
    }
}

static void format_note_preview(const shelf_note_info_t * n, char * out, size_t cap)
{
    if (!out || cap == 0) return;
    out[0] = '\0';
    if (!n) return;

    char raw[256];
    const char * src = n->preview;
    if (n->file[0] && shelf_notes_load(n->file, NULL, 0, raw, sizeof(raw), NULL)) {
        src = raw;
    }
    if (!src || !src[0]) return;

    /* Normalize newlines to " · " and collapse extra whitespace for clean card previews. */
    size_t o = 0;
    bool need_sep = false;
    bool need_space = false;
    bool started = false;
    for (const unsigned char * p = (const unsigned char *) src; *p && o + 1 < cap; p++) {
        unsigned char c = *p;
        if (c == '\r' || c == '\n') {
            if (started) need_sep = true;
            need_space = false;
            continue;
        }
        if (c == ' ' || c == '\t') {
            if (started && !need_sep) need_space = true;
            continue;
        }
        if (need_sep) {
            static const char sep[] = " \xC2\xB7 ";
            if (o + sizeof(sep) - 1 >= cap) break;
            memcpy(out + o, sep, sizeof(sep) - 1);
            o += sizeof(sep) - 1;
            need_sep = false;
            need_space = false;
        } else if (need_space) {
            if (o + 1 >= cap) break;
            out[o++] = ' ';
            need_space = false;
        }
        out[o++] = (char) c;
        started = true;
    }
    /* Trim trailing partial UTF-8 continuation bytes if truncated at cap - 1. */
    while (o > 0 && (out[o - 1] & 0xC0) == 0x80) o--;
    if (o > 0 && (unsigned char) out[o - 1] >= 0xC0) o--;
    out[o] = '\0';
}

static void saved_icon_hide_done(lv_anim_t * a)
{
    lv_obj_t * ic = (lv_obj_t *) a->var;
    if (ic && lv_obj_is_valid(ic)) {
        lv_obj_add_flag(ic, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_opa(ic, LV_OPA_COVER, 0);
        lv_obj_set_style_translate_y(ic, 0, 0);
    }
}

static void saved_icon_opa_exec(void * var, int32_t v)
{
    lv_obj_t * obj = (lv_obj_t *) var;
    if (!obj || !lv_obj_is_valid(obj)) return;
    if (v < 0) v = 0;
    if (v > 255) v = 255;
    lv_obj_set_style_opa(obj, (lv_opa_t) v, 0);
}

static void saved_icon_popin_done(lv_anim_t * a)
{
    lv_obj_t * ic = (lv_obj_t *) a->var;
    if (!ic || !lv_obj_is_valid(ic)) return;
    /* 1400ms delayed fade-out via lv_anim_set_delay: 0 extra timers, 0 idle flushes */
    lv_anim_t fa;
    lv_anim_init(&fa);
    lv_anim_set_var(&fa, ic);
    lv_anim_set_values(&fa, LV_OPA_COVER, LV_OPA_TRANSP);
    lv_anim_set_delay(&fa, 1400);
    lv_anim_set_duration(&fa, 220);
    lv_anim_set_path_cb(&fa, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&fa, saved_icon_opa_exec);
    lv_anim_set_completed_cb(&fa, saved_icon_hide_done);
    lv_anim_start(&fa);
}

static void animate_saved_checkmark(void)
{
    if (!g_saved_icon || !lv_obj_is_valid(g_saved_icon)) return;
    shelf_anim_cancel(g_saved_icon);
    lv_obj_remove_flag(g_saved_icon, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_opa(g_saved_icon, LV_OPA_TRANSP, 0);
    shelf_anim_translate_y(g_saved_icon, 6, 0, 150, SHELF_CURVE_EASE_OUT, NULL);
    shelf_anim_opa(g_saved_icon, LV_OPA_TRANSP, LV_OPA_COVER, 150, saved_icon_popin_done);
}

static bool save_current(void)
{
    if (!g_title || !g_body) return false;
    if (!g_cur_file[0] && !g_dirty) return true;
    const char * title = lv_textarea_get_text(g_title);
    const char * body = lv_textarea_get_text(g_body);
    if (!g_cur_file[0] && (!title || !title[0]) && (!body || !body[0])) {
        g_dirty = false;
        return true;
    }
    char out[SHELF_NOTE_FILE_MAX];
    if (!shelf_notes_save(g_cur_file, title, body, out, sizeof(out))) {
        update_status("保存失败");
        return false;
    }
    snprintf(g_cur_file, sizeof(g_cur_file), "%s", out);
    g_dirty = false;
    update_status("已保存");
    animate_saved_checkmark();
    return true;
}

static void edit_changed_cb(lv_event_t * e)
{
    (void) e;
    if (g_loading) return;
    g_dirty = true;
    g_last_edit_tick = lv_tick_get();
    update_status("未保存");
}

static void close_modal(void)
{
    if (g_modal) {
        lv_obj_delete(g_modal);
        g_modal = NULL;
    }
    g_pending_delete[0] = '\0';
    g_delete_from_editor = false;
}

static void modal_delete_confirm_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    bool from_editor = g_delete_from_editor;
    if (g_pending_delete[0]) {
        shelf_notes_delete(g_pending_delete);
    }
    close_modal();
    if (from_editor) {
        g_dirty = false;
        g_cur_file[0] = '\0';
        show_list_page(true);
    } else {
        rebuild_list();
    }
}

static void modal_cancel_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    close_modal();
}

static void open_delete_dialog(const char * file, bool from_editor)
{
    if (!g_parent) return;
    close_modal();
    if (file && file[0]) {
        snprintf(g_pending_delete, sizeof(g_pending_delete), "%s", file);
    } else {
        g_pending_delete[0] = '\0';
    }
    g_delete_from_editor = from_editor;
    g_modal = shelf_ui_confirm_dialog(g_parent,
                                      "删除这篇笔记？",
                                      "删除后无法恢复，确定要删除吗？",
                                      "删除", true,
                                      modal_delete_confirm_cb,
                                      modal_cancel_cb,
                                      NULL);
}

static void editor_delete_btn_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_ime_hide();
    const char * title = g_title ? lv_textarea_get_text(g_title) : "";
    const char * body = g_body ? lv_textarea_get_text(g_body) : "";
    if (!g_cur_file[0] && (!title || !title[0]) && (!body || !body[0])) {
        g_dirty = false;
        show_list_page(true);
        return;
    }
    open_delete_dialog(g_cur_file, true);
}

static void save_btn_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_ime_hide();
    if (save_current()) {
        update_status("已保存");
    }
}

static void row_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    const char * file = (const char *) lv_event_get_user_data(e);
    if (file) show_edit_page(file);
}

static void new_note_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    show_edit_page(NULL);
}

static void back_to_list_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_ime_hide();
    save_current();
    show_list_page(true);
}

static bool notes_back_handler(void)
{
    if (g_modal) {
        close_modal();
        return true;
    }
    if (g_page_edit) {
        shelf_ime_hide();
        save_current();
        show_list_page(true);
        return true;
    }
    return false;
}

static void fab_width_exec(void * var, int32_t w)
{
    lv_obj_t * fab = (lv_obj_t *) var;
    if (!fab || !lv_obj_is_valid(fab)) return;
    if (w < 56) w = 56;
    if (w > 116) w = 116;
    lv_obj_set_width(fab, w);
    lv_obj_set_x(fab, SHELF_W - SHELF_MARGIN_X - w);
}

static void set_fab_compact(bool compact)
{
    if (!g_fab || !lv_obj_is_valid(g_fab) || compact == g_fab_compact) return;
    g_fab_compact = compact;
    lv_anim_delete(g_fab, fab_width_exec);

    int32_t cur_w = lv_obj_get_width(g_fab);
    int32_t to_w = compact ? 56 : 116;
    if (g_fab_lbl && lv_obj_is_valid(g_fab_lbl)) {
        if (compact) lv_obj_add_flag(g_fab_lbl, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(g_fab_lbl, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_set_style_pad_column(g_fab, compact ? 0 : 8, 0);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, g_fab);
    lv_anim_set_values(&a, cur_w, to_w);
    lv_anim_set_duration(&a, compact ? SHELF_ANIM_COLLAPSE_MS : SHELF_ANIM_SPRING_MS);
    lv_anim_set_path_cb(&a, compact ? lv_anim_path_ease_out : lv_anim_path_overshoot);
    lv_anim_set_exec_cb(&a, fab_width_exec);
    lv_anim_start(&a);
}

static void notes_list_scroll_cb(lv_event_t * e)
{
    (void) e;
    if (!g_list) return;
    int32_t sy = lv_obj_get_scroll_y(g_list);
    int32_t delta = sy - g_last_list_sy;
    if (sy <= 24) {
        set_fab_compact(false);
        g_last_list_sy = sy;
    } else if (delta > 12 && sy > 60) {
        set_fab_compact(true);
        g_last_list_sy = sy;
    } else if (delta < -12) {
        set_fab_compact(false);
        g_last_list_sy = sy;
    }
}

static void search_icon_tap_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    const char * q = g_search ? lv_textarea_get_text(g_search) : "";
    if (g_list && lv_obj_get_scroll_y(g_list) > 40 && (!q || !q[0])) {
        shelf_ui_collapsible_scroll_to_top(&g_collapsible);
        return;
    }
    if (g_search) {
        lv_obj_add_state(g_search, LV_STATE_FOCUSED);
        shelf_ime_show(g_search);
    }
}

static void rebuild_list(void)
{
    if (!g_list) return;
    lv_obj_clean(g_list);

    g_item_count = g_items ? shelf_notes_list(g_items, NOTES_INITIAL_MAX) : 0;
    const char * q = g_search ? lv_textarea_get_text(g_search) : "";
    bool has_query = q && q[0];
    int shown = 0;

    for (int i = 0; i < g_item_count; i++) {
        shelf_note_info_t * n = &g_items[i];
        if (has_query && strcasestr(n->title, q) == NULL &&
            strcasestr(n->preview, q) == NULL) {
            continue;
        }

        int y = NOTE_LIST_Y + shown * (NOTE_CARD_H + NOTE_CARD_GAP);
        lv_obj_t * card = shelf_ui_box(g_list, 0, y, SHELF_CONTENT_W, NOTE_CARD_H);
        lv_obj_add_style(card, &g_shelf_styles.card_sm, 0);
        shelf_ui_add_tactile(card, SHELF_TACTILE_PULSE_LIGHT);
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(card, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_event_cb(card, row_clicked_cb, LV_EVENT_SHORT_CLICKED, n->file);

        lv_obj_t * title = shelf_ui_label(card, n->title[0] ? n->title : "未命名笔记",
                                          SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
        lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
        lv_obj_set_pos(title, 18, 14);
        lv_obj_set_size(title, 304, 24);

        char tbuf[32] = "";
        time_t t = (time_t) n->updated;
        struct tm tm;
        if (localtime_r(&t, &tm)) {
            strftime(tbuf, sizeof(tbuf), "%m-%d %H:%M", &tm);
        }
        lv_obj_t * time_l = shelf_ui_label(card, tbuf, SHELF_FONT_CAPTION,
                                           SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_style_text_align(time_l, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_pos(time_l, 326, 17);
        lv_obj_set_size(time_l, 96, 18);

        char pbuf[220];
        format_note_preview(n, pbuf, sizeof(pbuf));
        lv_obj_t * prev = shelf_ui_label(card, pbuf[0] ? pbuf : "空白笔记",
                                         SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_VARIANT);
        lv_label_set_long_mode(prev, LV_LABEL_LONG_DOT);
        lv_obj_set_pos(prev, 18, 44);
        lv_obj_set_size(prev, SHELF_CONTENT_W - 36, 38);

        shown++;
    }

    if (shown > 0) {
        /* Bottom clearance so last note scrolls above floating Terracotta FAB */
        lv_obj_t * spacer = shelf_ui_box(g_list, 0,
                                         NOTE_LIST_Y + shown * (NOTE_CARD_H + NOTE_CARD_GAP),
                                         1, 88);
        lv_obj_clear_flag(spacer, LV_OBJ_FLAG_CLICKABLE);
    }

    if (g_count_sub) {
        char sbuf[48];
        if (has_query) snprintf(sbuf, sizeof(sbuf), "找到 %d 篇笔记", shown);
        else if (g_item_count > 0) snprintf(sbuf, sizeof(sbuf), "%d 篇笔记", g_item_count);
        else snprintf(sbuf, sizeof(sbuf), "随时记录灵感与备忘");
        lv_label_set_text(g_count_sub, sbuf);
    }

    if (g_empty) {
        if (shown == 0 && !has_query) lv_obj_remove_flag(g_empty, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_empty, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_empty_search) {
        if (shown == 0 && has_query) lv_obj_remove_flag(g_empty_search, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_empty_search, LV_OBJ_FLAG_HIDDEN);
    }
}

static void search_changed_cb(lv_event_t * e)
{
    (void) e;
    rebuild_list();
}

static void show_list_page(bool animate)
{
    shelf_ime_set_vis_cb(NULL);
    shelf_ime_hide();
    if (g_saved_icon) shelf_anim_cancel(g_saved_icon);
    if (g_fab) shelf_anim_cancel(g_fab);
    if (g_page_list) {
        shelf_anim_cancel(g_page_list);
        lv_obj_delete(g_page_list);
    }
    if (g_page_edit) {
        shelf_anim_cancel(g_page_edit);
        lv_obj_delete(g_page_edit);
    }
    g_page_list = NULL;
    g_page_edit = NULL;
    g_count_sub = NULL;
    g_search = NULL;
    g_list = NULL;
    g_fab = NULL;
    g_fab_lbl = NULL;
    g_empty = NULL;
    g_empty_search = NULL;
    g_sheet = NULL;
    g_save_btn = NULL;
    g_saved_icon = NULL;
    g_title = NULL;
    g_body = NULL;
    g_status = NULL;
    memset(&g_collapsible, 0, sizeof(g_collapsible));
    g_last_list_sy = 0;
    g_fab_compact = false;
    g_loading = false;
    g_dirty = false;

    lv_obj_t * page = shelf_ui_box(g_parent, 0, 0, SHELF_W, SHELF_H);
    lv_obj_clear_flag(page, LV_OBJ_FLAG_CLICKABLE);
    g_page_list = page;

    /* Mount scroll list once at full height behind collapsible header & floating search */
    g_list = shelf_ui_scroll_col(page, SHELF_MARGIN_X, 0,
                                 SHELF_CONTENT_W, SHELF_HOME_SAFE_Y);
    lv_obj_add_event_cb(g_list, notes_list_scroll_cb, LV_EVENT_SCROLL, NULL);

    shelf_header_t hdr = shelf_ui_header_large(page, "记事", "随时记录灵感与备忘",
                                               NULL, NULL, NULL, NULL);
    g_count_sub = hdr.subtitle;

    g_search = shelf_ui_search_create(page, 134, "搜索笔记", 64, search_changed_cb);
    lv_obj_t * search_wrap = shelf_ui_search_container(g_search);
    if (search_wrap) {
        /* Left 44x52 search-icon zone: tap to scroll-to-top when scrolled & query empty */
        lv_obj_t * icon_hit = shelf_ui_box(search_wrap, 0, 0, 44, 52);
        lv_obj_add_flag(icon_hit, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(icon_hit, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_event_cb(icon_hit, search_icon_tap_cb, LV_EVENT_SHORT_CLICKED, NULL);
    }

    shelf_collapsible_cfg_t ccfg = {
        .parent = page,
        .scroll = g_list,
        .header = hdr.box,
        .floating_bar = search_wrap,
        .collapse_px = 122,
        .pinned_apron_h = 74,
        .dark = false,
        .use_pinned_rim = true,
        .tap_top_to_scroll = true,
    };
    shelf_ui_collapsible_init(&g_collapsible, &ccfg);

    g_empty = shelf_ui_empty_state(page, 276, "description",
                                   "还没有笔记", "点击右下角新建按钮开始记录");
    lv_obj_add_flag(g_empty, LV_OBJ_FLAG_HIDDEN);

    g_empty_search = shelf_ui_empty_state(page, 276, "search",
                                          "未找到匹配笔记", "尝试更换搜索关键词");
    lv_obj_add_flag(g_empty_search, LV_OBJ_FLAG_HIDDEN);

    /* Floating Acoustic Terracotta Extended FAB (h=56, r=18, y=682..738 < 754)
     * Direct child label "新建" stays visible at sy=0 for ime-notes / ime-cn preview hooks. */
    lv_obj_t * fab = shelf_ui_box(page, SHELF_W - SHELF_MARGIN_X - 116, 682, 116, 56);
    lv_obj_add_style(fab, &g_shelf_styles.btn_filled, 0);
    lv_obj_add_style(fab, &g_shelf_styles.pressed_primary, LV_STATE_PRESSED);
    shelf_ui_add_tactile(fab, SHELF_TACTILE_NUDGE);
    lv_obj_set_style_radius(fab, 18, 0);
    lv_obj_add_flag(fab, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(fab, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_flex_flow(fab, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(fab, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(fab, 8, 0);
    lv_obj_add_event_cb(fab, new_note_cb, LV_EVENT_SHORT_CLICKED, NULL);
    shelf_ui_icon(fab, "note_add", 0, 0, 22, SHELF_COL_ON_PRIMARY);
    g_fab_lbl = shelf_ui_label(fab, "新建", SHELF_FONT_BODY_LG, SHELF_COL_ON_PRIMARY);
    g_fab = fab;

    rebuild_list();
    if (animate) {
        shelf_anim_pop_out(page);
    }
}

static void style_stationery_textarea(lv_obj_t * ta, lv_font_t * font, int pad_ver)
{
    lv_obj_set_style_bg_opa(ta, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_opa(ta, LV_OPA_TRANSP, LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(ta, 0, 0);
    lv_obj_set_style_border_width(ta, 0, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(ta, 0, 0);
    lv_obj_set_style_outline_width(ta, 0, LV_STATE_FOCUSED);
    lv_obj_set_style_shadow_width(ta, 0, 0);
    lv_obj_set_style_radius(ta, 0, 0);
    lv_obj_set_style_pad_hor(ta, 22, 0);
    lv_obj_set_style_pad_ver(ta, pad_ver, 0);
    if (font) lv_obj_set_style_text_font(ta, font, 0);
    lv_obj_set_style_text_color(ta, lv_color_hex(SHELF_COL_ON_SURFACE), 0);
    lv_obj_set_style_text_color(ta, lv_color_hex(SHELF_COL_ON_SURFACE_MUTED),
                                LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_border_width(ta, 2, LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_set_style_border_side(ta, LV_BORDER_SIDE_LEFT, LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_set_style_border_color(ta, lv_color_hex(SHELF_COL_PRIMARY), LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_set_style_border_opa(ta, LV_OPA_COVER, LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_clear_flag(ta, LV_OBJ_FLAG_GESTURE_BUBBLE);
    shelf_ime_attach(ta);
}

static void show_edit_page(const char * file)
{
    shelf_ime_set_vis_cb(NULL);
    shelf_ime_hide();
    if (g_saved_icon) shelf_anim_cancel(g_saved_icon);
    if (g_fab) shelf_anim_cancel(g_fab);
    if (g_page_list) {
        shelf_anim_cancel(g_page_list);
        lv_obj_delete(g_page_list);
    }
    if (g_page_edit) {
        shelf_anim_cancel(g_page_edit);
        lv_obj_delete(g_page_edit);
    }
    g_page_list = NULL;
    g_page_edit = NULL;
    g_count_sub = NULL;
    g_search = NULL;
    g_list = NULL;
    g_fab = NULL;
    g_fab_lbl = NULL;
    g_empty = NULL;
    g_empty_search = NULL;
    g_sheet = NULL;
    g_save_btn = NULL;
    g_saved_icon = NULL;
    g_title = NULL;
    g_body = NULL;
    g_status = NULL;
    memset(&g_collapsible, 0, sizeof(g_collapsible));
    g_cur_file[0] = '\0';
    g_dirty = false;

    char title_text[SHELF_NOTE_TITLE_MAX] = "";
    char body_text[SHELF_NOTE_BODY_MAX + 1];
    body_text[0] = '\0';
    int64_t updated = 0;
    g_loading = true;
    if (file && file[0]) {
        if (shelf_notes_load(file, title_text, sizeof(title_text),
                             body_text, sizeof(body_text), &updated)) {
            snprintf(g_cur_file, sizeof(g_cur_file), "%s", file);
        }
    }

    lv_obj_t * page = shelf_ui_box(g_parent, 0, 0, SHELF_W, SHELF_H);
    lv_obj_clear_flag(page, LV_OBJ_FLAG_CLICKABLE);
    g_page_edit = page;

    shelf_header_t hdr = shelf_ui_header_sub(page,
                                             file ? "编辑笔记" : "新建笔记",
                                             file ? "已保存" : "新笔记",
                                             back_to_list_cb, NULL);
    /* Constrain header text width so trailing Save pill + Delete circle have crisp clearance */
    if (hdr.title) lv_obj_set_width(hdr.title, 218);
    if (hdr.subtitle) lv_obj_set_width(hdr.subtitle, 196);
    g_status = hdr.subtitle;

    /* Auto-save confirmation checkmark beside status subtitle (0 timers) */
    g_saved_icon = shelf_ui_icon(page, "check_circle_fill", 282, 75, 18, SHELF_COL_SUCCESS);
    lv_obj_clear_flag(g_saved_icon, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(g_saved_icon, LV_OBJ_FLAG_HIDDEN);

    /* Dirty-aware Save pill button (preserves "保存" label) + Delete icon button */
    g_save_btn = shelf_ui_button(page, 310, 38, 92, 44,
                                 SHELF_BTN_SECONDARY, "check", "保存", save_btn_cb, NULL);
    shelf_ui_button(page, 412, 36, SHELF_TOUCH_MIN, SHELF_TOUCH_MIN,
                    SHELF_BTN_ICON_TONAL, "delete", NULL, editor_delete_btn_cb, NULL);

    /* Stationery Porcelain writing sheet — dynamically resizes above IME */
    lv_obj_t * sheet = shelf_ui_card_create(page, SHELF_MARGIN_X, NOTE_SHEET_Y,
                                            SHELF_CONTENT_W, NOTE_SHEET_H_FULL);
    g_sheet = sheet;

    g_title = lv_textarea_create(sheet);
    style_stationery_textarea(g_title, SHELF_FONT_TITLE_MD, 10);
    lv_textarea_set_one_line(g_title, true);
    lv_textarea_set_placeholder_text(g_title, "标题");
    lv_textarea_set_max_length(g_title, SHELF_NOTE_TITLE_MAX - 1);
    lv_obj_set_pos(g_title, 0, 12);
    lv_obj_set_size(g_title, SHELF_CONTENT_W, 48);
    lv_obj_add_event_cb(g_title, edit_changed_cb, LV_EVENT_VALUE_CHANGED, NULL);

    shelf_ui_divider(sheet, 22, 66, SHELF_CONTENT_W - 44, false);

    g_body = lv_textarea_create(sheet);
    style_stationery_textarea(g_body, SHELF_FONT_BODY_LG, 10);
    lv_textarea_set_one_line(g_body, false);
    lv_textarea_set_placeholder_text(g_body, "写点什么…");
    lv_textarea_set_max_length(g_body, SHELF_NOTE_BODY_MAX - 1);
    lv_obj_set_pos(g_body, 0, 76);
    lv_obj_set_size(g_body, SHELF_CONTENT_W, NOTE_SHEET_H_FULL - 84);
    lv_obj_set_style_text_line_space(g_body, 6, 0);
    lv_obj_add_event_cb(g_body, edit_changed_cb, LV_EVENT_VALUE_CHANGED, NULL);

    lv_textarea_set_text(g_title, title_text);
    lv_textarea_set_text(g_body, body_text);
    g_loading = false;
    g_dirty = false;
    update_status(file ? "已保存" : "新笔记");
    shelf_ime_set_vis_cb(notes_ime_vis_cb);
    shelf_anim_push_in(page);
}

static void app_create(lv_obj_t * parent, const shelf_app_t * app)
{
    (void) app;
    shelf_ui_apply_page(parent, false);
    g_parent = parent;
    g_page_list = NULL;
    g_page_edit = NULL;
    g_count_sub = NULL;
    g_search = NULL;
    g_list = NULL;
    g_fab = NULL;
    g_fab_lbl = NULL;
    g_empty = NULL;
    g_empty_search = NULL;
    g_sheet = NULL;
    g_save_btn = NULL;
    g_saved_icon = NULL;
    g_title = NULL;
    g_body = NULL;
    g_status = NULL;
    g_modal = NULL;
    memset(&g_collapsible, 0, sizeof(g_collapsible));
    g_last_list_sy = 0;
    g_fab_compact = false;
    g_cur_file[0] = '\0';
    g_pending_delete[0] = '\0';
    g_delete_from_editor = false;
    g_dirty = false;
    g_loading = false;
    free(g_items);
    g_items = (shelf_note_info_t *) calloc(NOTES_INITIAL_MAX, sizeof(shelf_note_info_t));
    shelf_notes_init();
    shelf_svc_set_back_handler(notes_back_handler);
    show_list_page(false);
}

static void app_tick(void)
{
    if (g_modal) return;
    if (g_dirty && g_title && g_body && lv_tick_elaps(g_last_edit_tick) >= 1200) {
        save_current();
    }
}

static void app_destroy(void)
{
    shelf_svc_set_back_handler(NULL);
    shelf_ime_set_vis_cb(NULL);
    close_modal();
    shelf_ime_hide();
    if (g_title && g_body && g_dirty) save_current();
    if (g_saved_icon) shelf_anim_cancel(g_saved_icon);
    if (g_fab) shelf_anim_cancel(g_fab);
    if (g_page_list) shelf_anim_cancel(g_page_list);
    if (g_page_edit) shelf_anim_cancel(g_page_edit);
    g_parent = NULL;
    g_page_list = NULL;
    g_page_edit = NULL;
    g_count_sub = NULL;
    g_search = NULL;
    g_list = NULL;
    g_fab = NULL;
    g_fab_lbl = NULL;
    g_empty = NULL;
    g_empty_search = NULL;
    g_sheet = NULL;
    g_save_btn = NULL;
    g_saved_icon = NULL;
    g_title = NULL;
    g_body = NULL;
    g_status = NULL;
    memset(&g_collapsible, 0, sizeof(g_collapsible));
    g_last_list_sy = 0;
    g_fab_compact = false;
    g_dirty = false;
    free(g_items);
    g_items = NULL;
    g_item_count = 0;
}

static const shelf_app_ops_t g_notes_ops = {
    .id = "notes",
    .create = app_create,
    .tick = app_tick,
    .destroy = app_destroy,
};
SHELF_APP_REGISTER(g_notes_ops);
