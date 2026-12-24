#include "shelf_notify_ui.h"
#include "shelf_notify.h"
#include "shelf_storage.h"
#include "shelf_drawer.h"
#include "shelf_theme.h"
#include "shelf_ui_kit.h"
#include "shelf_services.h"
#include "shelf_icon.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define NOTIF_MAX       SHELF_NOTIFY_MAX
#define BELL_X          362
#define BELL_Y          0
#define BELL_SIZE       44

#define BANNER_X        16
#define BANNER_Y        44
#define BANNER_W        (SHELF_W - 32)
#define BANNER_H        74
#define BANNER_HIDE_Y   (-BANNER_H - 16)

#define ROW_H           96
#define ROW_GAP         10
#define ROW_DEFAULT_W   416

static shelf_notify_open_app_cb g_open_app;
static shelf_notification_t g_items[NOTIF_MAX];
static bool g_unread[NOTIF_MAX];
static int g_count;
static bool g_first_scan = true;
static bool g_need_refresh;
static bool g_banner_visible;
static uint32_t g_banner_start;
static int g_last_unread = -1;
static uint32_t g_last_scan_tick;
static uint32_t g_last_notify_seq;
static bool g_have_dir_mtime;
static time_t g_last_dir_mtime_sec;
static long g_last_dir_mtime_nsec;

/* Banner interactive upward-flick drag state (0 heap). */
static bool g_banner_dragging;
static bool g_banner_consumed_click;
static int32_t g_banner_press_y;
static int32_t g_banner_last_y;
static uint32_t g_banner_last_tick;
static int32_t g_banner_vy;

static lv_obj_t * g_bell;
static lv_obj_t * g_bell_img;
static lv_obj_t * g_badge;
static lv_obj_t * g_badge_label;
static lv_obj_t * g_banner;
static lv_obj_t * g_banner_icon;
static lv_obj_t * g_banner_fallback;
static lv_obj_t * g_banner_fallback_lbl;
static lv_obj_t * g_banner_dot;
static lv_obj_t * g_banner_app;
static lv_obj_t * g_banner_title;
static lv_obj_t * g_banner_body;

/* Embedded list hosted by the system centre + static swipe-dismiss decks (0 heap). */
static lv_obj_t * g_embed_list;
static shelf_notify_ui_close_cb g_embed_close_cb;
static shelf_swipe_deck_t g_row_decks[NOTIF_MAX];
static lv_obj_t * g_row_slots[NOTIF_MAX];
static int g_row_deck_count;

static void row_clicked_cb(lv_event_t * e);
static void dismiss_clicked_cb(lv_event_t * e);
static void rebuild_embed_list(void);

static void ensure_theme(void)
{
    if (!g_shelf_styles.initialized) shelf_theme_init();
}

static const shelf_app_t * app_for(const char * id)
{
    int idx = shelf_app_find(id);
    return idx >= 0 ? &g_apps[idx] : NULL;
}

static int app_index_for(const char * id)
{
    return shelf_app_find(id);
}

static void make_app_icon(lv_obj_t * parent, const shelf_app_t * app,
                          const char * app_id, int x, int y, int size)
{
    if (app && app->icon[0] && access(app->icon, R_OK) == 0) {
        char src[640];
        snprintf(src, sizeof(src), "S:%s", app->icon);
        lv_obj_t * img = lv_image_create(parent);
        lv_image_set_src(img, src);
        lv_obj_set_pos(img, x, y);
        lv_obj_set_size(img, size, size);
        lv_image_set_inner_align(img, LV_IMAGE_ALIGN_CONTAIN);
        lv_obj_set_style_radius(img, size / 4, 0);
        lv_obj_set_style_clip_corner(img, true, 0);
        lv_obj_clear_flag(img, LV_OBJ_FLAG_CLICKABLE);
        return;
    }

    lv_obj_t * tile = shelf_ui_box(parent, x, y, size, size);
    lv_obj_set_style_bg_color(tile, lv_color_hex(SHELF_COL_PRIMARY_CONTAINER), 0);
    lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(tile, size / 4, 0);
    lv_obj_clear_flag(tile, LV_OBJ_FLAG_CLICKABLE);

    char ch[8];
    shelf_utf8_first_char(app ? app->name : app_id, ch, sizeof(ch));
    lv_obj_t * l = shelf_ui_label(tile, ch, size < 44 ? SHELF_FONT_BODY : SHELF_FONT_BODY_LG,
                                  SHELF_COL_PRIMARY);
    lv_obj_center(l);
}

static void update_badge(void)
{
    int unread = 0;
    for (int i = 0; i < g_count; i++)
        if (g_unread[i]) unread++;

    if (unread == g_last_unread) return;
    g_last_unread = unread;

    if (g_badge && g_badge_label) {
        if (unread > 0) {
            char buf[16];
            if (unread > 9) snprintf(buf, sizeof(buf), "9+");
            else snprintf(buf, sizeof(buf), "%d", unread);
            lv_label_set_text(g_badge_label, buf);
            lv_obj_set_width(g_badge, unread > 9 ? 24 : 18);
            lv_obj_set_pos(g_badge, unread > 9 ? 17 : 21, 6);
            lv_obj_clear_flag(g_badge, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(g_badge, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (g_bell_img) {
        shelf_icon_set(g_bell_img, unread ? "notifications_fill" : "notifications");
        uint32_t col = unread ? SHELF_COL_ON_SURFACE : SHELF_COL_ON_SURFACE_VARIANT;
        lv_obj_set_style_image_recolor(g_bell_img, lv_color_hex(col), 0);
        lv_obj_set_style_image_recolor_opa(g_bell_img, LV_OPA_COVER, 0);
        lv_obj_set_style_opa(g_bell_img, LV_OPA_COVER, 0);
    }
}

static void apply_notify_theme(void * ud)
{
    (void) ud;
    if (g_badge && lv_obj_is_valid(g_badge)) {
        lv_obj_set_style_bg_color(g_badge, lv_color_hex(SHELF_COL_PRIMARY), 0);
        lv_obj_set_style_border_color(g_badge, lv_color_hex(SHELF_COL_WALLPAPER_BASE), 0);
    }
    if (g_badge_label && lv_obj_is_valid(g_badge_label)) {
        lv_obj_set_style_text_color(g_badge_label, lv_color_hex(SHELF_COL_ON_PRIMARY), 0);
    }
    g_last_unread = -1;
    update_badge();

    if (g_banner && lv_obj_is_valid(g_banner)) {
        lv_obj_set_style_border_color(g_banner, lv_color_hex(SHELF_COL_OUTLINE), 0);
    }
    if (g_banner_fallback && lv_obj_is_valid(g_banner_fallback)) {
        lv_obj_set_style_bg_color(g_banner_fallback, lv_color_hex(SHELF_COL_PRIMARY_CONTAINER), 0);
    }
    if (g_banner_fallback_lbl && lv_obj_is_valid(g_banner_fallback_lbl)) {
        lv_obj_set_style_text_color(g_banner_fallback_lbl, lv_color_hex(SHELF_COL_PRIMARY), 0);
    }
    if (g_banner_dot && lv_obj_is_valid(g_banner_dot)) {
        lv_obj_set_style_bg_color(g_banner_dot, lv_color_hex(SHELF_COL_PRIMARY), 0);
    }
    if (g_banner_app && lv_obj_is_valid(g_banner_app)) {
        lv_obj_set_style_text_color(g_banner_app, lv_color_hex(SHELF_COL_ON_SURFACE_MUTED), 0);
    }
    if (g_banner_title && lv_obj_is_valid(g_banner_title)) {
        lv_obj_set_style_text_color(g_banner_title, lv_color_hex(SHELF_COL_ON_SURFACE), 0);
    }
    if (g_banner_body && lv_obj_is_valid(g_banner_body)) {
        lv_obj_set_style_text_color(g_banner_body, lv_color_hex(SHELF_COL_ON_SURFACE_VARIANT), 0);
    }

    if (g_embed_list && lv_obj_is_valid(g_embed_list)) {
        rebuild_embed_list();
    }
}

static bool fields_same(const shelf_notification_t * a,
                        const shelf_notification_t * b)
{
    return strcmp(a->app_id, b->app_id) == 0 &&
           strcmp(a->title, b->title) == 0 &&
           strcmp(a->body, b->body) == 0 &&
           a->priority == b->priority &&
           a->timestamp == b->timestamp;
}

static void banner_hide_done_cb(lv_anim_t * a)
{
    (void) a;
    if (!g_banner_visible && g_banner) {
        lv_obj_add_flag(g_banner, LV_OBJ_FLAG_HIDDEN);
    }
}

static void hide_banner_ms(bool animate, uint32_t ms)
{
    bool was_visible = g_banner_visible;
    g_banner_visible = false;
    g_banner_dragging = false;
    if (!g_banner) return;
    if (animate && was_visible) {
        shelf_anim_move_y(g_banner, BANNER_HIDE_Y, ms, banner_hide_done_cb);
    } else {
        lv_anim_delete(g_banner, NULL);
        lv_obj_set_y(g_banner, BANNER_HIDE_Y);
        lv_obj_add_flag(g_banner, LV_OBJ_FLAG_HIDDEN);
    }
}

static void hide_banner(bool animate)
{
    hide_banner_ms(animate, SHELF_ANIM_TAB_MS);
}

static void show_banner(int index)
{
    if (!g_banner || index < 0 || index >= g_count) return;
    const shelf_notification_t * n = &g_items[index];
    const shelf_app_t * app = app_for(n->app_id);

    bool has_icon = app && app->icon[0] && access(app->icon, R_OK) == 0;
    if (g_banner_icon) {
        if (has_icon) {
            char src[640];
            snprintf(src, sizeof(src), "S:%s", app->icon);
            lv_image_set_src(g_banner_icon, src);
            lv_obj_clear_flag(g_banner_icon, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(g_banner_icon, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (g_banner_fallback && g_banner_fallback_lbl) {
        if (has_icon) {
            lv_obj_add_flag(g_banner_fallback, LV_OBJ_FLAG_HIDDEN);
        } else {
            char ch[8];
            shelf_utf8_first_char(app ? app->name : n->app_id, ch, sizeof(ch));
            lv_label_set_text(g_banner_fallback_lbl, ch);
            lv_obj_clear_flag(g_banner_fallback, LV_OBJ_FLAG_HIDDEN);
        }
    }
    const char * app_name = (app && app->name[0]) ? app->name : n->app_id;
    const char * title_txt = n->title[0] ? n->title : app_name;
    bool dup_app = strcmp(title_txt, app_name) == 0;

    if (dup_app) {
        if (g_banner_dot) lv_obj_add_flag(g_banner_dot, LV_OBJ_FLAG_HIDDEN);
        if (g_banner_app) lv_obj_add_flag(g_banner_app, LV_OBJ_FLAG_HIDDEN);
        if (g_banner_title) {
            lv_label_set_text(g_banner_title, title_txt);
            lv_obj_set_pos(g_banner_title, 68, 13);
            lv_obj_set_size(g_banner_title, BANNER_W - 84, 24);
        }
        if (g_banner_body) {
            lv_label_set_text(g_banner_body, n->body);
            lv_obj_set_pos(g_banner_body, 68, 41);
            lv_obj_set_size(g_banner_body, BANNER_W - 84, 22);
        }
    } else {
        if (g_banner_dot) lv_obj_clear_flag(g_banner_dot, LV_OBJ_FLAG_HIDDEN);
        if (g_banner_app) {
            lv_label_set_text(g_banner_app, app_name);
            lv_obj_clear_flag(g_banner_app, LV_OBJ_FLAG_HIDDEN);
        }
        if (g_banner_title) {
            lv_label_set_text(g_banner_title, title_txt);
            lv_obj_set_pos(g_banner_title, 68, 25);
            lv_obj_set_size(g_banner_title, BANNER_W - 84, 22);
        }
        if (g_banner_body) {
            lv_label_set_text(g_banner_body, n->body);
            lv_obj_set_pos(g_banner_body, 68, 48);
            lv_obj_set_size(g_banner_body, BANNER_W - 84, 20);
        }
    }

    bool already_shown = g_banner_visible;
    g_banner_visible = true;
    g_banner_dragging = false;
    g_banner_consumed_click = false;
    g_banner_start = lv_tick_get();

    lv_obj_clear_flag(g_banner, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_banner);
    if (!already_shown) {
        lv_obj_set_y(g_banner, BANNER_HIDE_Y);
    }
    shelf_anim_move_y(g_banner, BANNER_Y, SHELF_ANIM_SHEET_MS, NULL);
}

static void row_swipe_peek_cb(shelf_swipe_deck_t * deck, int dir,
                              shelf_swipe_peek_t * out, void * user_data)
{
    (void) deck;
    (void) dir;
    (void) user_data;
    out->badge = "左滑清除";
    out->title = "清除通知";
    out->subtitle = "";
    out->icon = "delete_sweep";
    out->accent_color = SHELF_COL_ERROR;
    out->available = true;
}

static void row_swipe_commit_cb(shelf_swipe_deck_t * deck, int dir, void * user_data)
{
    (void) deck;
    (void) dir;
    int index = (int) (intptr_t) user_data;
    if (index < 0 || index >= g_count) return;

    shelf_notify_dismiss(g_items[index].file);

    /* Hide dismissed slot and slide remaining rows smoothly upward before refresh. */
    if (index < g_row_deck_count && g_row_slots[index] && lv_obj_is_valid(g_row_slots[index])) {
        lv_obj_add_flag(g_row_slots[index], LV_OBJ_FLAG_HIDDEN);
    }
    for (int j = index + 1; j < g_row_deck_count; j++) {
        if (g_row_slots[j] && lv_obj_is_valid(g_row_slots[j])) {
            shelf_anim_move_y(g_row_slots[j], (j - 1) * (ROW_H + ROW_GAP),
                              SHELF_ANIM_TAB_MS, NULL);
        }
    }
    g_need_refresh = true;
}

static void reset_row_decks(void)
{
    for (int i = 0; i < g_row_deck_count && i < NOTIF_MAX; i++) {
        shelf_ui_swipe_deck_reset(&g_row_decks[i], false);
        if (g_row_slots[i] && lv_obj_is_valid(g_row_slots[i])) {
            lv_anim_delete(g_row_slots[i], NULL);
        }
        g_row_slots[i] = NULL;
    }
    g_row_deck_count = 0;
}

static void build_notification_rows(lv_obj_t * list)
{
    if (!list) return;
    ensure_theme();
    reset_row_decks();
    lv_obj_clean(list);

    int row_w = lv_obj_get_width(list);
    if (row_w <= 0) row_w = ROW_DEFAULT_W;

    if (g_count == 0) {
        lv_obj_t * empty = shelf_ui_empty_state(list, 88, "notifications",
                                                "暂无通知", "新的系统和应用消息将在此显示");
        /* shelf_ui_empty_state is SHELF_CONTENT_W (440px) wide; center cleanly inside list. */
        lv_obj_set_x(empty, (row_w - SHELF_CONTENT_W) / 2);
        return;
    }

    int text_w = row_w - 76 - 58;
    if (text_w < 120) text_w = 120;

    g_row_deck_count = g_count > NOTIF_MAX ? NOTIF_MAX : g_count;
    for (int i = 0; i < g_row_deck_count; i++) {
        const shelf_notification_t * n = &g_items[i];
        const shelf_app_t * app = app_for(n->app_id);

        lv_obj_t * slot = shelf_ui_box(list, 0, i * (ROW_H + ROW_GAP), row_w, ROW_H);
        lv_obj_set_style_radius(slot, SHELF_RAD_MD, 0);
        lv_obj_set_style_clip_corner(slot, true, 0);
        lv_obj_clear_flag(slot, LV_OBJ_FLAG_CLICKABLE);
        g_row_slots[i] = slot;

        lv_obj_t * row = shelf_ui_box(slot, 0, 0, row_w, ROW_H);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_style(row, &g_shelf_styles.card_sm, 0);
        lv_obj_add_style(row, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        lv_obj_add_event_cb(row, row_clicked_cb, LV_EVENT_SHORT_CLICKED,
                            (void *) (intptr_t) i);

        make_app_icon(row, app, n->app_id, 14, (ROW_H - 48) / 2, 48);

        char meta[128];
        char tbuf[16] = "";
        time_t t = (time_t) (n->timestamp / 1000ull);
        struct tm tm;
        if (localtime_r(&t, &tm))
            strftime(tbuf, sizeof(tbuf), "%H:%M", &tm);
        const char * app_name = (app && app->name[0]) ? app->name : n->app_id;
        const char * title_txt = n->title[0] ? n->title : app_name;
        if (strcmp(title_txt, app_name) == 0) {
            snprintf(meta, sizeof(meta), "%s", tbuf[0] ? tbuf : "通知");
        } else {
            snprintf(meta, sizeof(meta), "%s%s%s",
                     app_name,
                     tbuf[0] ? "  ·  " : "", tbuf);
        }

        lv_obj_t * m = shelf_ui_label(row, meta, SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(m, 76, 12);
        lv_obj_set_size(m, text_w, 16);
        lv_label_set_long_mode(m, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_clear_flag(m, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t * title = shelf_ui_label(row, title_txt,
                                          SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
        lv_label_set_long_mode(title, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_pos(title, 76, 30);
        lv_obj_set_size(title, text_w, 24);
        lv_obj_clear_flag(title, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t * body = shelf_ui_label(row, n->body, SHELF_FONT_BODY,
                                         SHELF_COL_ON_SURFACE_VARIANT);
        lv_label_set_long_mode(body, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_pos(body, 76, 56);
        lv_obj_set_size(body, text_w, 24);
        lv_obj_clear_flag(body, LV_OBJ_FLAG_CLICKABLE);

        /* >=44px per-row dismiss circle button */
        shelf_ui_button(row, row_w - 52, (ROW_H - 44) / 2, 44, 44,
                        SHELF_BTN_ICON_TONAL, "close", NULL,
                        dismiss_clicked_cb, (void *) (intptr_t) i);

        /* Left-swipe card dismiss with destructive backdrop & Q-tan spring-back */
        shelf_swipe_cfg_t scfg;
        memset(&scfg, 0, sizeof(scfg));
        scfg.host = slot;
        scfg.card = row;
        scfg.scroll_parent = list;
        scfg.style = SHELF_SWIPE_STYLE_DISMISS;
        scfg.allow_left = true;
        scfg.allow_right = false;
        scfg.spring_in = false;
        scfg.compact = false;
        scfg.threshold_pct = 35;
        scfg.on_peek = row_swipe_peek_cb;
        scfg.on_commit = row_swipe_commit_cb;
        scfg.user_data = (void *) (intptr_t) i;
        shelf_ui_swipe_deck_attach(&g_row_decks[i], &scfg);
    }
}

static void rebuild_embed_list(void)
{
    build_notification_rows(g_embed_list);
}

static void row_clicked_cb(lv_event_t * e)
{
    int index = (int) (intptr_t) lv_event_get_user_data(e);
    lv_event_stop_bubbling(e);
    if (index < 0 || index >= g_count) return;
    if (index < g_row_deck_count && shelf_ui_swipe_deck_consumed(&g_row_decks[index]))
        return;
    int app = app_index_for(g_items[index].app_id);
    if (g_embed_list && g_embed_close_cb) g_embed_close_cb();
    if (app >= 0 && g_open_app)
        g_open_app(app);
}

static void dismiss_clicked_cb(lv_event_t * e)
{
    int index = (int) (intptr_t) lv_event_get_user_data(e);
    lv_event_stop_bubbling(e);
    if (index < 0 || index >= g_count) return;
    shelf_notify_dismiss(g_items[index].file);
    g_need_refresh = true;
}

static void bell_clicked_cb(lv_event_t * e)
{
    (void) e;
    shelf_drawer_open_notifications();
}

static void banner_clicked_cb(lv_event_t * e)
{
    (void) e;
    if (g_banner_consumed_click) {
        g_banner_consumed_click = false;
        return;
    }
    hide_banner(false);
    shelf_drawer_open_notifications();
}

static void banner_drag_cb(lv_event_t * e)
{
    if (!g_banner || !g_banner_visible) return;
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t * indev = lv_indev_active();
    lv_point_t pt = {0, 0};
    if (indev) lv_indev_get_point(indev, &pt);

    if (code == LV_EVENT_PRESSED) {
        lv_anim_delete(g_banner, NULL);
        g_banner_dragging = true;
        g_banner_consumed_click = false;
        g_banner_press_y = pt.y;
        g_banner_last_y = pt.y;
        g_banner_last_tick = lv_tick_get();
        g_banner_vy = 0;
    } else if (code == LV_EVENT_PRESSING) {
        if (!g_banner_dragging || !indev) return;
        uint32_t now = lv_tick_get();
        uint32_t dt = now - g_banner_last_tick;
        if (dt >= 8) {
            int32_t inst = ((pt.y - g_banner_last_y) * 1000) / (int32_t) dt;
            g_banner_vy = (g_banner_vy + inst) / 2;
            g_banner_last_y = pt.y;
            g_banner_last_tick = now;
        }
        int32_t dy = pt.y - g_banner_press_y;
        if (abs(dy) >= 6) {
            g_banner_consumed_click = true;
            lv_obj_clear_state(g_banner, LV_STATE_PRESSED);
        }
        int32_t ny;
        if (dy < 0) {
            ny = BANNER_Y + dy;
            if (ny < BANNER_HIDE_Y) ny = BANNER_HIDE_Y;
        } else {
            int32_t rb = dy / 4;
            if (rb > 14) rb = 14;
            ny = BANNER_Y + rb;
        }
        lv_obj_set_y(g_banner, ny);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (!g_banner_dragging) return;
        g_banner_dragging = false;
        int32_t dy = indev ? (pt.y - g_banner_press_y) : 0;
        if (dy <= -28 || (dy <= -12 && g_banner_vy <= -350)) {
            int32_t cur_y = lv_obj_get_y(g_banner);
            int32_t dist = cur_y - BANNER_HIDE_Y;
            if (dist < 0) dist = 0;
            int32_t spd = g_banner_vy < -700 ? -g_banner_vy : 700;
            uint32_t ms = (uint32_t) ((dist * 1000) / spd);
            if (ms < 80) ms = 80;
            if (ms > 150) ms = 150;
            g_banner_consumed_click = true;
            hide_banner_ms(true, ms);
        } else if (abs(dy) >= 6) {
            g_banner_consumed_click = true;
            g_banner_start = lv_tick_get();
            shelf_anim_move_y_ex(g_banner, BANNER_Y, 190, SHELF_CURVE_SPRING, NULL);
        } else {
            lv_obj_set_y(g_banner, BANNER_Y);
        }
    }
}

static void create_bell(void)
{
    ensure_theme();
    g_bell = shelf_ui_box(lv_layer_top(), BELL_X, BELL_Y, BELL_SIZE, BELL_SIZE);
    lv_obj_add_flag(g_bell, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_bell, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_bell, bell_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);

    g_bell_img = shelf_ui_icon(g_bell, "notifications", 10, 10, 24, SHELF_COL_ON_SURFACE_VARIANT);

    g_badge = shelf_ui_box(g_bell, 21, 6, 18, 18);
    lv_obj_set_style_bg_color(g_badge, lv_color_hex(SHELF_COL_PRIMARY), 0);
    lv_obj_set_style_bg_opa(g_badge, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_badge, SHELF_RAD_PILL, 0);
    lv_obj_set_style_border_width(g_badge, 1, 0);
    lv_obj_set_style_border_color(g_badge, lv_color_hex(SHELF_COL_WALLPAPER_BASE), 0);
    lv_obj_clear_flag(g_badge, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(g_badge, LV_OBJ_FLAG_HIDDEN);

    g_badge_label = shelf_ui_label(g_badge, "", SHELF_FONT_CAPTION, SHELF_COL_ON_PRIMARY);
    lv_obj_center(g_badge_label);
}

void shelf_notify_ui_set_chrome_visible(bool visible)
{
    if (g_bell) {
        if (visible) lv_obj_remove_flag(g_bell, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_bell, LV_OBJ_FLAG_HIDDEN);
    }
    shelf_log("notify: system chrome %s", visible ? "shown" : "hidden");
}

static void create_banner(void)
{
    ensure_theme();
    g_banner = shelf_ui_box(lv_layer_top(), BANNER_X, BANNER_HIDE_Y, BANNER_W, BANNER_H);
    lv_obj_add_flag(g_banner, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_banner, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(g_banner, &g_shelf_styles.card, 0);
    lv_obj_add_style(g_banner, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_set_style_border_color(g_banner, lv_color_hex(SHELF_COL_OUTLINE), 0);
    lv_obj_add_event_cb(g_banner, banner_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(g_banner, banner_drag_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_banner, banner_drag_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(g_banner, banner_drag_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(g_banner, banner_drag_cb, LV_EVENT_PRESS_LOST, NULL);

    g_banner_icon = lv_image_create(g_banner);
    lv_obj_set_pos(g_banner_icon, 14, 16);
    lv_obj_set_size(g_banner_icon, 42, 42);
    lv_image_set_inner_align(g_banner_icon, LV_IMAGE_ALIGN_CONTAIN);
    lv_obj_set_style_radius(g_banner_icon, 10, 0);
    lv_obj_set_style_clip_corner(g_banner_icon, true, 0);
    lv_obj_clear_flag(g_banner_icon, LV_OBJ_FLAG_CLICKABLE);

    g_banner_fallback = shelf_ui_box(g_banner, 14, 16, 42, 42);
    lv_obj_set_style_bg_color(g_banner_fallback, lv_color_hex(SHELF_COL_PRIMARY_CONTAINER), 0);
    lv_obj_set_style_bg_opa(g_banner_fallback, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_banner_fallback, 10, 0);
    lv_obj_clear_flag(g_banner_fallback, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(g_banner_fallback, LV_OBJ_FLAG_HIDDEN);
    g_banner_fallback_lbl = shelf_ui_label(g_banner_fallback, "", SHELF_FONT_BODY_LG,
                                           SHELF_COL_PRIMARY);
    lv_obj_center(g_banner_fallback_lbl);

    g_banner_dot = shelf_ui_box(g_banner, 68, 14, 6, 6);
    lv_obj_set_style_bg_color(g_banner_dot, lv_color_hex(SHELF_COL_PRIMARY), 0);
    lv_obj_set_style_bg_opa(g_banner_dot, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_banner_dot, 3, 0);
    lv_obj_clear_flag(g_banner_dot, LV_OBJ_FLAG_CLICKABLE);

    g_banner_app = shelf_ui_label(g_banner, "", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(g_banner_app, 80, 9);
    lv_obj_set_width(g_banner_app, BANNER_W - 96);
    lv_label_set_long_mode(g_banner_app, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_clear_flag(g_banner_app, LV_OBJ_FLAG_CLICKABLE);

    g_banner_title = shelf_ui_label(g_banner, "", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_label_set_long_mode(g_banner_title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(g_banner_title, 68, 25);
    lv_obj_set_size(g_banner_title, BANNER_W - 84, 22);
    lv_obj_clear_flag(g_banner_title, LV_OBJ_FLAG_CLICKABLE);

    g_banner_body = shelf_ui_label(g_banner, "", SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_VARIANT);
    lv_label_set_long_mode(g_banner_body, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(g_banner_body, 68, 48);
    lv_obj_set_size(g_banner_body, BANNER_W - 84, 20);
    lv_obj_clear_flag(g_banner_body, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_add_flag(g_banner, LV_OBJ_FLAG_HIDDEN);
    g_banner_visible = false;
}

static bool scan_notifications(void)
{
    shelf_notification_t next[NOTIF_MAX];
    bool next_unread[NOTIF_MAX];
    int n = shelf_notify_list(next, NOTIF_MAX);
    bool changed = (n != g_count);
    int candidate = -1;

    for (int i = 0; i < n; i++) {
        int old = -1;
        for (int j = 0; j < g_count; j++) {
            if (strcmp(next[i].file, g_items[j].file) == 0) {
                old = j;
                break;
            }
        }
        if (old >= 0) {
            next_unread[i] = g_unread[old];
            if (!fields_same(&next[i], &g_items[old]))
                changed = true;
        } else {
            next_unread[i] = true;
            changed = true;
            if (!g_first_scan && !g_embed_list &&
                (candidate < 0 || next[i].timestamp > next[candidate].timestamp))
                candidate = i;
        }
        if (g_embed_list)
            next_unread[i] = false;
    }

    memcpy(g_items, next, (size_t) n * sizeof(g_items[0]));
    memcpy(g_unread, next_unread, (size_t) n * sizeof(g_unread[0]));
    g_count = n;

    bool first = g_first_scan;
    g_first_scan = false;

    if (candidate >= 0 && !first && next[candidate].priority >= 1)
        show_banner(candidate);
    update_badge();
    return changed;
}

void shelf_notify_ui_init(shelf_notify_open_app_cb open_app)
{
    g_open_app = open_app;
    g_first_scan = true;
    g_need_refresh = false;
    g_last_unread = -1;
    g_last_scan_tick = 0;
    g_last_notify_seq = shelf_notify_seq();
    g_have_dir_mtime = false;
    g_last_dir_mtime_sec = 0;
    g_last_dir_mtime_nsec = 0;
    g_count = 0;
    g_banner_dragging = false;
    g_banner_consumed_click = false;
    g_bell = NULL;
    g_bell_img = NULL;
    g_badge = NULL;
    g_badge_label = NULL;
    g_banner = NULL;
    g_banner_icon = NULL;
    g_banner_fallback = NULL;
    g_banner_fallback_lbl = NULL;
    g_banner_dot = NULL;
    g_banner_app = NULL;
    g_banner_title = NULL;
    g_banner_body = NULL;
    g_embed_list = NULL;
    g_embed_close_cb = NULL;
    g_row_deck_count = 0;
    memset(g_row_slots, 0, sizeof(g_row_slots));

    create_bell();
    create_banner();
    scan_notifications();
    shelf_svc_add_theme_listener(apply_notify_theme, NULL);
}

static bool notify_dir_changed(void)
{
    uint32_t seq = shelf_notify_seq();
    if (seq != g_last_notify_seq) {
        g_last_notify_seq = seq;
        return true;
    }
    char dir[512];
    if (!shelf_storage_notify_dir(dir, sizeof(dir))) return false;
    struct stat st;
    if (stat(dir, &st) != 0) return false;
    time_t sec = st.st_mtim.tv_sec;
    long nsec = st.st_mtim.tv_nsec;
    if (!g_have_dir_mtime || sec != g_last_dir_mtime_sec || nsec != g_last_dir_mtime_nsec) {
        g_have_dir_mtime = true;
        g_last_dir_mtime_sec = sec;
        g_last_dir_mtime_nsec = nsec;
        return true;
    }
    return false;
}

void shelf_notify_ui_update(void)
{
    if (!g_bell) return;
    if (g_banner_visible && !g_banner_dragging && lv_tick_elaps(g_banner_start) >= 3000)
        hide_banner(true);
    uint32_t now = lv_tick_get();
    bool dirty = g_need_refresh || g_first_scan || notify_dir_changed();
    if (!dirty && now - g_last_scan_tick < 1000)
        return;
    g_last_scan_tick = now;
    bool changed = scan_notifications();
    g_last_notify_seq = shelf_notify_seq();
    if (g_need_refresh || (changed && g_embed_list)) {
        if (g_embed_list)
            rebuild_embed_list();
        g_need_refresh = false;
    }
}

void shelf_notify_ui_embed(lv_obj_t * list, shelf_notify_ui_close_cb close_cb)
{
    g_embed_list = list;
    g_embed_close_cb = close_cb;
    if (!list) return;
    scan_notifications();
    for (int i = 0; i < g_count; i++)
        g_unread[i] = false;
    update_badge();
    rebuild_embed_list();
    hide_banner(false);
}

void shelf_notify_ui_embed_close(void)
{
    reset_row_decks();
    if (g_embed_list && lv_obj_is_valid(g_embed_list)) {
        lv_obj_add_flag(g_embed_list, LV_OBJ_FLAG_SCROLLABLE);
    }
    g_embed_list = NULL;
    g_embed_close_cb = NULL;
}

int shelf_notify_ui_count(void)
{
    return g_count;
}

#ifdef HOST_PREVIEW
void shelf_notify_preview_swipe(int index, int dx)
{
    if (index < 0 || index >= g_row_deck_count) return;
    shelf_ui_swipe_deck_preview_offset(&g_row_decks[index], dx);
}
#endif
