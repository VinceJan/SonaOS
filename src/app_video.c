#define _GNU_SOURCE
#include "shelf_app_api.h"
#include "shelf_ime.h"
#include "shelf_ui_kit.h"
#include "shelf_video.h"
#include "shelf_icon.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define VIDEO_MAX_ITEMS 128
#define VIDEO_NAME_MAX  192
#define VIDEO_PATH_MAX  768
#define VIDEO_CARD_H    88
#define VIDEO_CARD_GAP  12
#define VIDEO_LIST_Y    140

typedef struct {
    char     name[VIDEO_NAME_MAX];
    char     path[VIDEO_PATH_MAX];
    uint64_t size;
} video_item_t;

static lv_obj_t *   g_parent;
static lv_obj_t *   g_subtitle;
static lv_obj_t *   g_list;
static lv_obj_t *   g_empty;
static shelf_collapsible_header_t g_collapsible;
static video_item_t * g_items;
static int            g_count;

static lv_style_t   g_thumb_style;
static lv_style_t   g_play_badge_style;
static bool         g_video_styles_init;
static uint32_t     s_theme_gen;

static void init_video_styles(void)
{
    if (!g_shelf_styles.initialized) shelf_theme_init();
    uint32_t gen = shelf_theme_generation();
    if (g_video_styles_init && s_theme_gen == gen) return;

    if (!g_video_styles_init) {
        lv_style_init(&g_thumb_style);
        lv_style_init(&g_play_badge_style);
        g_video_styles_init = true;
    }

    lv_style_set_bg_color(&g_thumb_style, lv_color_hex(SHELF_DARK_CANVAS));
    lv_style_set_bg_opa(&g_thumb_style, LV_OPA_COVER);
    lv_style_set_radius(&g_thumb_style, 10);
    lv_style_set_border_width(&g_thumb_style, 1);
    lv_style_set_border_color(&g_thumb_style, lv_color_hex(SHELF_DARK_OUTLINE));
    lv_style_set_shadow_width(&g_thumb_style, 0);
    lv_style_set_pad_all(&g_thumb_style, 0);

    lv_style_set_bg_color(&g_play_badge_style, lv_color_hex(SHELF_COL_PRIMARY));
    lv_style_set_bg_opa(&g_play_badge_style, LV_OPA_COVER);
    lv_style_set_radius(&g_play_badge_style, SHELF_RAD_PILL);
    lv_style_set_border_width(&g_play_badge_style, 0);
    lv_style_set_shadow_width(&g_play_badge_style, 0);
    lv_style_set_pad_all(&g_play_badge_style, 0);

    s_theme_gen = gen;
}

static void format_size(uint64_t size, char * out, size_t cap)
{
    if (size >= 1024ull * 1024ull)
        snprintf(out, cap, "%.1f MB", (double) size / (1024.0 * 1024.0));
    else if (size >= 1024ull)
        snprintf(out, cap, "%.1f KB", (double) size / 1024.0);
    else
        snprintf(out, cap, "%llu B", (unsigned long long) size);
}

static const char * format_label_for(const char * name)
{
    const char * dot = strrchr(name ? name : "", '.');
    if (!dot) return "VIDEO";
    if (strcasecmp(dot, ".mpg") == 0 || strcasecmp(dot, ".mpeg") == 0) return "MPEG-1";
    return "VIDEO";
}

static int item_cmp(const void * a, const void * b)
{
    const video_item_t * x = (const video_item_t *) a;
    const video_item_t * y = (const video_item_t *) b;
    return strcasecmp(x->name, y->name);
}

static void set_status(const char * text)
{
    if (g_subtitle) lv_label_set_text(g_subtitle, text ? text : "");
}

static void scan_dir(const char * dir)
{
    DIR * d = opendir(dir);
    if (!d) return;
    struct dirent * ent;
    while (g_items && (ent = readdir(d)) != NULL && g_count < VIDEO_MAX_ITEMS) {
        if (ent->d_name[0] == '.') continue;
        if (!shelf_video_is_supported(ent->d_name)) continue;
        char full[VIDEO_PATH_MAX];
        int n = snprintf(full, sizeof(full), "%s/%s", dir, ent->d_name);
        if (n <= 0 || n >= (int) sizeof(full)) continue;
        struct stat st;
        if (stat(full, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        video_item_t * it = &g_items[g_count];
        memset(it, 0, sizeof(*it));
        snprintf(it->name, sizeof(it->name), "%s", ent->d_name);
        snprintf(it->path, sizeof(it->path), "%s", full);
        it->size = (uint64_t) st.st_size;
        g_count++;
    }
    closedir(d);
}

static void row_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_count) return;
    shelf_ime_hide();
    char msg[256];
    snprintf(msg, sizeof(msg), "正在播放：%s", g_items[idx].name);
    set_status(msg);
    /* Let LVGL flush the status line before the child process takes over fb0. */
    lv_refr_now(NULL);
    bool ok = shelf_video_launch(g_items[idx].path);
    set_status(ok ? "播放结束" : "无法启动视频播放器（请确认已安装 shelf-video）");
}

static void rebuild_list(void)
{
    if (!g_list) return;
    g_count = 0;
    scan_dir("/card/Videos");
    scan_dir("/card/videos");
    scan_dir("/card/.Firmware/shelf/videos");
    const char * env;
    if (g_count == 0 && (env = getenv("SHELF_ROOT")) && env[0]) {
        char host_dir[600];
        snprintf(host_dir, sizeof(host_dir), "%s/Videos", env);
        scan_dir(host_dir);
    }
    if (g_count > 1)
        qsort(g_items, (size_t) g_count, sizeof(g_items[0]), item_cmp);

    lv_obj_clean(g_list);
    shelf_ui_collapsible_reset(&g_collapsible, false);
    for (int i = 0; i < g_count; i++) {
        const video_item_t * it = &g_items[i];
        int y = VIDEO_LIST_Y + i * (VIDEO_CARD_H + VIDEO_CARD_GAP);

        lv_obj_t * card = shelf_ui_box(g_list, SHELF_MARGIN_X, y, SHELF_CONTENT_W, VIDEO_CARD_H);
        lv_obj_add_style(card, &g_shelf_styles.card_sm, 0);
        shelf_ui_add_tactile(card, SHELF_TACTILE_PULSE_LIGHT);
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(card, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_event_cb(card, row_clicked_cb, LV_EVENT_SHORT_CLICKED,
                            (void *) (intptr_t) i);

        /* 112x64 (16:9) Warm Obsidian thumbnail box with centered Terracotta play badge */
        lv_obj_t * thumb = shelf_ui_box(card, 12, 12, 112, 64);
        lv_obj_add_style(thumb, &g_thumb_style, 0);
        lv_obj_clear_flag(thumb, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t * play_badge = shelf_ui_box(thumb, (112 - 34) / 2, (64 - 34) / 2, 34, 34);
        lv_obj_add_style(play_badge, &g_play_badge_style, 0);
        lv_obj_clear_flag(play_badge, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_t * play_ic = shelf_ui_icon(play_badge, "play_arrow_fill", 0, 0, 18,
                                           SHELF_COL_ON_PRIMARY);
        lv_obj_center(play_ic);

        /* Right-side title & format/size metadata */
        lv_obj_t * title = shelf_ui_label(card, it->name, SHELF_FONT_BODY_LG,
                                          SHELF_COL_ON_SURFACE);
        lv_label_set_long_mode(title, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_pos(title, 138, 18);
        lv_obj_set_width(title, SHELF_CONTENT_W - 154);

        char sz[32], meta[72];
        format_size(it->size, sz, sizeof(sz));
        snprintf(meta, sizeof(meta), "%s · %s", format_label_for(it->name), sz);
        lv_obj_t * sub = shelf_ui_label(card, meta, SHELF_FONT_BODY,
                                        SHELF_COL_ON_SURFACE_VARIANT);
        lv_label_set_long_mode(sub, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_pos(sub, 138, 48);
        lv_obj_set_width(sub, SHELF_CONTENT_W - 154);
    }

    if (g_count > 0) {
        lv_obj_t * spacer = shelf_ui_box(g_list, 0,
                                         VIDEO_LIST_Y + g_count * (VIDEO_CARD_H + VIDEO_CARD_GAP) + 8,
                                         1, 16);
        lv_obj_clear_flag(spacer, LV_OBJ_FLAG_CLICKABLE);
        if (g_empty) lv_obj_add_flag(g_empty, LV_OBJ_FLAG_HIDDEN);
        char st[64];
        snprintf(st, sizeof(st), "%d 个视频", g_count);
        set_status(st);
    } else {
        if (g_empty) {
            lv_obj_remove_flag(g_empty, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(g_empty);
        }
        set_status("本地 MPEG-1 视频");
    }
}

static void refresh_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    rebuild_list();
}

static void app_create(lv_obj_t * parent, const shelf_app_t * app)
{
    (void) app;
    init_video_styles();
    shelf_ui_apply_page(parent, false);

    g_parent = parent;
    g_subtitle = NULL;
    g_list = NULL;
    g_empty = NULL;
    free(g_items);
    g_items = (video_item_t *) calloc(VIDEO_MAX_ITEMS, sizeof(video_item_t));

    g_list = shelf_ui_scroll_col(parent, 0, 0, SHELF_W, SHELF_HOME_SAFE_Y);

    shelf_header_t hdr = shelf_ui_header_large(parent, "视频", "本地 MPEG-1 视频",
                                               "refresh", NULL, refresh_cb, NULL);
    g_subtitle = hdr.subtitle;

    shelf_collapsible_cfg_t ccfg = {
        .parent = parent,
        .scroll = g_list,
        .header = hdr.box,
        .floating_bar = NULL,
        .collapse_px = 104,
        .pinned_apron_h = 44,
        .dark = false,
        .use_pinned_rim = false,
        .tap_top_to_scroll = true,
    };
    shelf_ui_collapsible_init(&g_collapsible, &ccfg);

    g_empty = shelf_ui_empty_state(parent, 250, "video_library", "暂无视频",
                                   "将 MPEG-1 (.mpg / .mpeg) 视频放到\n存储卡 Videos 文件夹");
    lv_obj_add_flag(g_empty, LV_OBJ_FLAG_HIDDEN);

    rebuild_list();
}

static void app_tick(void)
{
}

static void app_destroy(void)
{
    shelf_ime_hide();
    memset(&g_collapsible, 0, sizeof(g_collapsible));
    g_parent = NULL;
    g_subtitle = NULL;
    g_list = NULL;
    g_empty = NULL;
    free(g_items);
    g_items = NULL;
    g_count = 0;
}

static const shelf_app_ops_t g_video_ops = {
    .id = "video",
    .create = app_create,
    .tick = app_tick,
    .destroy = app_destroy,
};
SHELF_APP_REGISTER(g_video_ops);
