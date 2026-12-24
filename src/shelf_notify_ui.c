#include "shelf_notify_ui.h"
#include "shelf_notify.h"
#include "shelf_storage.h"
#include "shelf_drawer.h"
#include "shelf_theme.h"
#include "shelf_ui_kit.h"
#include "shelf_icon.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define NOTIF_MAX       SHELF_NOTIFY_MAX
#define BELL_X          362
#define BELL_Y          0
#define BELL_SIZE       44
/* Stop before the status-bar WiFi/Bluetooth button (x=196..260) so the
 * home control-center entry keeps its full touch height. */
#define HOTZONE_W       192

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

static lv_obj_t * g_bell;
static lv_obj_t * g_bell_img;
static lv_obj_t * g_badge;
static lv_obj_t * g_badge_label;
static lv_obj_t * g_hotzone;
static lv_obj_t * g_banner;
static lv_obj_t * g_banner_icon;
static lv_obj_t * g_banner_fallback;
static lv_obj_t * g_banner_fallback_lbl;
static lv_obj_t * g_banner_dot;
static lv_obj_t * g_banner_app;
static lv_obj_t * g_banner_title;
static lv_obj_t * g_banner_body;
/* Embedded list hosted by the system centre. */
static lv_obj_t * g_embed_list;
static shelf_notify_ui_close_cb g_embed_close_cb;

static void row_clicked_cb(lv_event_t * e);
static void dismiss_clicked_cb(lv_event_t * e);

static void ensure_theme(void)
{
    if (!g_shelf_styles.initialized) shelf_theme_init();
}

static void first_utf8(const char * s, char out[8])
{
    memset(out, 0, 8);
    if (!s || !s[0]) return;
    unsigned char c = (unsigned char) s[0];
    int n = 1;
    if ((c & 0xe0) == 0xc0) n = 2;
    else if ((c & 0xf0) == 0xe0) n = 3;
    else if ((c & 0xf8) == 0xf0) n = 4;
    for (int i = 0; i < n && s[i]; i++) out[i] = s[i];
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
    first_utf8(app ? app->name : app_id, ch);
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

static void hide_banner(bool animate)
{
    bool was_visible = g_banner_visible;
    g_banner_visible = false;
    if (!g_banner) return;
    if (animate && was_visible) {
        shelf_anim_move_y(g_banner, BANNER_HIDE_Y, SHELF_ANIM_TAB_MS, banner_hide_done_cb);
    } else {
        lv_anim_delete(g_banner, NULL);
        lv_obj_set_y(g_banner, BANNER_HIDE_Y);
        lv_obj_add_flag(g_banner, LV_OBJ_FLAG_HIDDEN);
    }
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
            first_utf8(app ? app->name : n->app_id, ch);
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
    g_banner_start = lv_tick_get();

    lv_obj_clear_flag(g_banner, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_banner);
    if (!already_shown) {
        lv_obj_set_y(g_banner, BANNER_HIDE_Y);
    }
    shelf_anim_move_y(g_banner, BANNER_Y, SHELF_ANIM_SHEET_MS, NULL);
}

static void build_notification_rows(lv_obj_t * list)
{
    if (!list) return;
    ensure_theme();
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

    for (int i = 0; i < g_count; i++) {
        const shelf_notification_t * n = &g_items[i];
        const shelf_app_t * app = app_for(n->app_id);

        lv_obj_t * row = shelf_ui_box(list, 0, i * (ROW_H + ROW_GAP), row_w, ROW_H);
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

static void hotzone_gesture_cb(lv_event_t * e)
{
    lv_indev_t * indev = lv_event_get_indev(e);
    if (!indev) return;
    if (lv_indev_get_gesture_dir(indev) == LV_DIR_BOTTOM)
        shelf_drawer_open();
}

static void banner_clicked_cb(lv_event_t * e)
{
    (void) e;
    hide_banner(false);
    shelf_drawer_open_notifications();
}

static void banner_gesture_cb(lv_event_t * e)
{
    lv_indev_t * indev = lv_event_get_indev(e);
    if (!indev) return;
    if (lv_indev_get_gesture_dir(indev) == LV_DIR_TOP)
        hide_banner(true);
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

    g_hotzone = shelf_ui_box(lv_layer_top(), 0, 0, HOTZONE_W, 28);
    lv_obj_add_flag(g_hotzone, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_hotzone, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_hotzone, hotzone_gesture_cb, LV_EVENT_GESTURE, NULL);
}

void shelf_notify_ui_set_chrome_visible(bool visible)
{
    if (g_bell) {
        if (visible) lv_obj_remove_flag(g_bell, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_bell, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_hotzone) {
        if (visible) lv_obj_remove_flag(g_hotzone, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_hotzone, LV_OBJ_FLAG_HIDDEN);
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
    lv_obj_add_event_cb(g_banner, banner_gesture_cb, LV_EVENT_GESTURE, NULL);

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
    g_bell = NULL;
    g_bell_img = NULL;
    g_badge = NULL;
    g_badge_label = NULL;
    g_hotzone = NULL;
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

    create_bell();
    create_banner();
    scan_notifications();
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
    if (g_banner_visible && lv_tick_elaps(g_banner_start) >= 3000)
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
    g_embed_list = NULL;
    g_embed_close_cb = NULL;
}

int shelf_notify_ui_count(void)
{
    return g_count;
}
