#define _GNU_SOURCE
#include "shelf_app_api.h"
#include "shelf_audio.h"
#include "shelf_gallery.h"
#include "shelf_image.h"
#include "shelf_ime.h"
#include "shelf_otg.h"
#include "shelf_services.h"
#include "shelf_ui_kit.h"
#include "shelf_video.h"
#include "shelf_icon.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define FILE_MAX_ENTRIES  256
#define FILE_NAME_MAX     192
#define FILE_ROW_H        72
#define FILE_POOL_SLOTS   12
#define FILE_LIST_Y       192
#define FILE_CRUMB_MAX    12

typedef struct {
    char     name[FILE_NAME_MAX];
    bool     dir;
    uint64_t size;
    time_t   mtime;
} file_entry_t;

typedef struct {
    lv_obj_t * row;
    lv_obj_t * badge;
    lv_obj_t * icon;
    lv_obj_t * name_lbl;
    lv_obj_t * meta_lbl;
    lv_obj_t * more_btn;
    lv_obj_t * divider;
    int        entry_idx;
} file_row_slot_t;

static lv_obj_t *      g_parent;
static lv_obj_t *      g_subtitle;
static lv_obj_t *      g_crumb_bar;
static lv_obj_t *      g_new_folder_btn;
static lv_obj_t *      g_list;
static lv_obj_t *      g_card;
static lv_obj_t *      g_empty;
static lv_obj_t *      g_modal;
static lv_obj_t *      g_modal_input;
static shelf_collapsible_header_t g_collapsible;

static file_row_slot_t g_pool[FILE_POOL_SLOTS];

static char            g_root[512];
static char            g_dir[512];
static char            g_crumb_paths[FILE_CRUMB_MAX][512];
static file_entry_t *  g_entries;
static int             g_entry_count;
static bool            g_dir_truncated;

static char            g_modal_path[800];
static char            g_modal_mode; /* 'r' rename, 'd' delete, 'n' new folder, 'a' action sheet */
static int             g_action_idx = -1;

static uint32_t        g_last_otg_seq;
static uint32_t        g_last_otg_tick;

static const char * ext_of(const char * name)
{
    const char * dot = strrchr(name, '.');
    return dot ? dot : "";
}

static bool is_audio_ext(const char * name)
{
    static const char * const exts[] = {
        ".wav", ".flac", ".mp3", ".ogg", ".oga", ".aac", ".m4a", ".opus", ".aif", ".aiff"
    };
    for (size_t i = 0; i < sizeof(exts) / sizeof(exts[0]); i++) {
        if (strcasecmp(ext_of(name), exts[i]) == 0) return true;
    }
    return false;
}

static int entry_cmp(const void * a, const void * b)
{
    const file_entry_t * x = (const file_entry_t *) a;
    const file_entry_t * y = (const file_entry_t *) b;
    if (x->dir != y->dir) return x->dir ? -1 : 1;
    return strcasecmp(x->name, y->name);
}

static void format_size(uint64_t size, char * out, size_t cap)
{
    if (size >= 1048576ull) snprintf(out, cap, "%.1f MB", (double) size / 1048576.0);
    else if (size >= 1024ull) snprintf(out, cap, "%.1f KB", (double) size / 1024.0);
    else snprintf(out, cap, "%llu B", (unsigned long long) size);
}

static void format_entry_meta(const file_entry_t * en, char * out, size_t cap)
{
    char date[24] = "";
    if (en->mtime > 0) {
        struct tm tmv;
        if (localtime_r(&en->mtime, &tmv)) {
            snprintf(date, sizeof(date), "%04d-%02d-%02d",
                     tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday);
        }
    }
    if (en->dir) {
        if (date[0]) snprintf(out, cap, "文件夹 · %s", date);
        else snprintf(out, cap, "文件夹");
    } else {
        char sz[32];
        format_size(en->size, sz, sizeof(sz));
        if (date[0]) snprintf(out, cap, "%s · %s", sz, date);
        else snprintf(out, cap, "%s", sz);
    }
}

static void entry_badge_style(const file_entry_t * en,
                              const char ** out_icon,
                              uint32_t * out_bg,
                              uint32_t * out_fg)
{
    if (en->dir) {
        /* Folder -> Terracotta Soft */
        *out_icon = "folder";
        *out_bg = SHELF_COL_CAT_AUDIO_BG;
        *out_fg = SHELF_COL_CAT_AUDIO_FG;
    } else if (is_audio_ext(en->name)) {
        /* Audio -> Teal Soft */
        *out_icon = "music_note";
        *out_bg = SHELF_COL_CAT_CONNECT_BG;
        *out_fg = SHELF_COL_CAT_CONNECT_FG;
    } else if (shelf_image_ext_supported(en->name)) {
        /* Image -> Warm Ochre */
        *out_icon = "photo_library";
        *out_bg = SHELF_COL_CAT_FILES_BG;
        *out_fg = SHELF_COL_CAT_FILES_FG;
    } else if (shelf_video_is_supported(en->name)) {
        /* Video -> Slate */
        *out_icon = "video_library";
        *out_bg = SHELF_COL_CAT_SYSTEM_BG;
        *out_fg = SHELF_COL_CAT_SYSTEM_FG;
    } else {
        /* Text / Other -> Warm Stone */
        *out_icon = "description";
        *out_bg = SHELF_COL_SURFACE_CONTAINER;
        *out_fg = SHELF_COL_ON_SURFACE_VARIANT;
    }
}

static void set_status(const char * text)
{
    if (g_subtitle) lv_label_set_text(g_subtitle, text ? text : "");
}

static void close_modal(void)
{
    if (g_modal) {
        lv_obj_delete(g_modal);
        g_modal = NULL;
    }
    g_modal_input = NULL;
    g_modal_mode = 0;
    g_modal_path[0] = '\0';
    g_action_idx = -1;
}

static void refresh_dir_ex(int nav_dir);

static void refresh_dir(void)
{
    refresh_dir_ex(0);
}

static void navigate_to_dir(const char * path, int dir)
{
    if (!path || !path[0]) return;
    snprintf(g_dir, sizeof(g_dir), "%s", path);
    refresh_dir_ex(dir);
}

static void go_parent(void)
{
    size_t rl = strlen(g_root);
    if (strcmp(g_dir, g_root) == 0) return;
    char tmp[512];
    snprintf(tmp, sizeof(tmp), "%s", g_dir);
    char * slash = strrchr(tmp, '/');
    if (!slash) return;
    if (slash == tmp) tmp[1] = '\0';
    else *slash = '\0';
    if (strlen(tmp) < rl) snprintf(tmp, sizeof(tmp), "%s", g_root);
    navigate_to_dir(tmp, -1);
}

static void crumb_back_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    go_parent();
}

static void crumb_jump_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= FILE_CRUMB_MAX || !g_crumb_paths[idx][0]) return;
    if (strcmp(g_crumb_paths[idx], g_dir) == 0) return;
    navigate_to_dir(g_crumb_paths[idx], -1);
}

static void rebuild_breadcrumbs(void)
{
    if (!g_crumb_bar) return;
    lv_obj_clean(g_crumb_bar);
    memset(g_crumb_paths, 0, sizeof(g_crumb_paths));

    const char * labels[FILE_CRUMB_MAX];
    char seg_storage[FILE_CRUMB_MAX][128];
    int count = 0;

    snprintf(g_crumb_paths[0], sizeof(g_crumb_paths[0]), "%s", g_root);
    snprintf(seg_storage[0], sizeof(seg_storage[0]), "存储卡");
    labels[0] = seg_storage[0];
    count = 1;

    size_t rl = strlen(g_root);
    if (strncmp(g_dir, g_root, rl) == 0 && g_dir[rl] != '\0') {
        const char * p = g_dir + rl;
        if (*p == '/') p++;
        char acc[512];
        snprintf(acc, sizeof(acc), "%s", g_root);
        while (*p && count < FILE_CRUMB_MAX) {
            const char * slash = strchr(p, '/');
            size_t len = slash ? (size_t) (slash - p) : strlen(p);
            if (len > 0) {
                if (len >= sizeof(seg_storage[count])) len = sizeof(seg_storage[count]) - 1;
                memcpy(seg_storage[count], p, len);
                seg_storage[count][len] = '\0';

                size_t alen = strlen(acc);
                if (alen + 1 + len < sizeof(acc)) {
                    if (alen == 0 || acc[alen - 1] != '/') strcat(acc, "/");
                    strcat(acc, seg_storage[count]);
                }
                snprintf(g_crumb_paths[count], sizeof(g_crumb_paths[count]), "%s", acc);
                labels[count] = seg_storage[count];
                count++;
            }
            if (!slash) break;
            p = slash + 1;
        }
    }

    /* Quick parent-jump icon capsule when inside a subfolder */
    if (count > 1) {
        lv_obj_t * up = shelf_ui_box(g_crumb_bar, 0, 0, 44, 44);
        lv_obj_add_style(up, &g_shelf_styles.btn_secondary, 0);
        lv_obj_add_style(up, &g_shelf_styles.pressed_tonal, LV_STATE_PRESSED);
        lv_obj_add_flag(up, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(up, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_event_cb(up, crumb_back_cb, LV_EVENT_SHORT_CLICKED, NULL);
        lv_obj_t * ic = shelf_ui_icon(up, "arrow_back", 0, 0, 20, SHELF_COL_ON_SURFACE);
        lv_obj_center(ic);
    }

    for (int i = 0; i < count; i++) {
        if (i > 0) {
            lv_obj_t * sep = shelf_ui_icon(g_crumb_bar, "chevron_right", 0, 0, 16,
                                           SHELF_COL_ON_SURFACE_MUTED);
            lv_obj_clear_flag(sep, LV_OBJ_FLAG_CLICKABLE);
        }
        bool is_current = (i == count - 1);
        lv_obj_t * pill = shelf_ui_box(g_crumb_bar, 0, 0, LV_SIZE_CONTENT, 44);
        if (is_current) {
            lv_obj_add_style(pill, &g_shelf_styles.card_sm, 0);
            lv_obj_set_style_radius(pill, SHELF_RAD_PILL, 0);
        } else {
            lv_obj_add_style(pill, &g_shelf_styles.btn_secondary, 0);
            lv_obj_add_style(pill, &g_shelf_styles.pressed_tonal, LV_STATE_PRESSED);
            lv_obj_add_flag(pill, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_clear_flag(pill, LV_OBJ_FLAG_GESTURE_BUBBLE);
            lv_obj_add_event_cb(pill, crumb_jump_cb, LV_EVENT_SHORT_CLICKED,
                                (void *) (intptr_t) i);
        }
        lv_obj_set_style_pad_hor(pill, 16, 0);
        lv_obj_set_style_pad_ver(pill, 0, 0);
        lv_obj_set_flex_flow(pill, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(pill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(pill, 6, 0);

        if (i == 0) {
            shelf_ui_icon(pill, "sd_storage", 0, 0, 18,
                          is_current ? SHELF_COL_PRIMARY : SHELF_COL_ON_SURFACE_VARIANT);
        }
        shelf_ui_label(pill, labels[i], SHELF_FONT_BODY,
                       is_current ? SHELF_COL_ON_SURFACE : SHELF_COL_ON_SURFACE_VARIANT);
    }

    lv_obj_update_layout(g_crumb_bar);
    int32_t sr = lv_obj_get_scroll_right(g_crumb_bar);
    if (sr > 0) {
        lv_obj_scroll_to_x(g_crumb_bar, lv_obj_get_scroll_x(g_crumb_bar) + sr, LV_ANIM_OFF);
    }
}

static void open_audio_file(const char * path)
{
    shelf_audio_track_t * tracks = NULL;
    int count = 0;
    shelf_audio_read_list(&tracks, &count);
    int found = -1;
    for (int i = 0; i < count; i++) {
        if (strcmp(tracks[i].path, path) == 0) {
            found = i;
            break;
        }
    }
    char msg[256];
    if (found >= 0) {
        shelf_audio_command("play %d", found);
        snprintf(msg, sizeof(msg), "正在播放：%s", tracks[found].title);
    } else {
        const char * base = strrchr(path, '/');
        base = base ? base + 1 : path;
        shelf_audio_command("play_path %s", path);
        snprintf(msg, sizeof(msg), "正在播放：%s", base);
    }
    shelf_audio_free_list(tracks, count);
    set_status(msg);
}

static void open_entry_by_index(int idx)
{
    if (idx < 0 || idx >= g_entry_count) return;
    const file_entry_t * en = &g_entries[idx];
    char path[800];
    snprintf(path, sizeof(path), "%s/%s", g_dir, en->name);
    if (en->dir) {
        navigate_to_dir(path, +1);
        return;
    }
    if (is_audio_ext(en->name)) {
        open_audio_file(path);
    } else if (shelf_video_is_supported(path)) {
        if (shelf_video_launch(path)) shelf_svc_toast("视频播放结束");
        else shelf_svc_toast("无法启动视频播放器");
    } else if (shelf_image_ext_supported(en->name)) {
        const char ** vpaths = (const char **) calloc(160, sizeof(const char *));
        char (*vbufs)[800] = (char (*)[800]) calloc(160, 800);
        int npaths = 0, cur = 0;
        if (vpaths && vbufs) {
            for (int i = 0; i < g_entry_count && npaths < 160; i++) {
                if (g_entries[i].dir || !shelf_image_ext_supported(g_entries[i].name)) continue;
                int n = snprintf(vbufs[npaths], sizeof(vbufs[npaths]), "%s/%s",
                                 g_dir, g_entries[i].name);
                if (n <= 0 || n >= (int) sizeof(vbufs[npaths])) continue;
                vpaths[npaths] = vbufs[npaths];
                if (i == idx) cur = npaths;
                npaths++;
            }
        }
        if (npaths > 0) {
            shelf_gallery_open_viewer(vpaths, npaths, cur);
        } else {
            const char * one[1] = { path };
            shelf_gallery_open_viewer(one, 1, 0);
        }
        free(vbufs);
        free(vpaths);
    } else {
        shelf_svc_toast("此文件类型暂不支持打开");
    }
}

/* =================================================== Modals & Action Sheet */

static void modal_cancel_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_ime_hide();
    close_modal();
}

static void modal_confirm_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (g_modal_mode == 'd') {
        if (unlink(g_modal_path) == 0) {
            shelf_svc_toast("已删除");
        } else if (rmdir(g_modal_path) == 0) {
            shelf_svc_toast("已删除文件夹");
        } else {
            shelf_svc_toast("无法删除（文件夹可能不为空）");
        }
        close_modal();
        refresh_dir();
        return;
    }

    const char * name = g_modal_input ? lv_textarea_get_text(g_modal_input) : "";
    if (!name || !name[0]) {
        shelf_svc_toast("请输入名称");
        return;
    }
    if (strchr(name, '/') || strchr(name, '\\') ||
        strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        shelf_svc_toast("名称无效，不能包含 / 或 \\");
        return;
    }

    char target[1024];
    if (g_modal_mode == 'n') {
        snprintf(target, sizeof(target), "%s/%s", g_dir, name);
        if (mkdir(target, 0755) == 0) {
            shelf_svc_toast("已新建文件夹");
        } else {
            shelf_svc_toast(errno == EEXIST ? "文件夹已存在" : "新建文件夹失败");
            return;
        }
    } else if (g_modal_mode == 'r') {
        char parent_path[800];
        snprintf(parent_path, sizeof(parent_path), "%s", g_modal_path);
        char * slash = strrchr(parent_path, '/');
        if (slash) {
            *slash = '\0';
            snprintf(target, sizeof(target), "%s/%s", parent_path, name);
            if (rename(g_modal_path, target) == 0) {
                shelf_svc_toast("已重命名");
            } else {
                shelf_svc_toast(errno == EEXIST ? "目标名称已存在" : "重命名失败");
                return;
            }
        }
    }
    shelf_ime_hide();
    close_modal();
    refresh_dir();
}

static void open_input_modal(char mode, const char * path, const char * title,
                             const char * placeholder, const char * initial)
{
    close_modal();
    shelf_ime_hide();
    g_modal_mode = mode;
    if (path) snprintf(g_modal_path, sizeof(g_modal_path), "%s", path);
    g_modal = shelf_ui_input_dialog(g_parent, title, placeholder, initial, 120,
                                    &g_modal_input, modal_confirm_cb, modal_cancel_cb, NULL);
    if (g_modal_input) shelf_ime_show(g_modal_input);
}

static void open_delete_modal(const char * path, const char * name)
{
    close_modal();
    shelf_ime_hide();
    g_modal_mode = 'd';
    snprintf(g_modal_path, sizeof(g_modal_path), "%s", path);
    char body[256];
    snprintf(body, sizeof(body), "确定要删除「%s」吗？", name ? name : "");
    g_modal = shelf_ui_confirm_dialog(g_parent, "确认删除", body,
                                      "删除", true,
                                      modal_confirm_cb, modal_cancel_cb, NULL);
}

static void action_open_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = g_action_idx;
    close_modal();
    open_entry_by_index(idx);
}

static void action_rename_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = g_action_idx;
    if (idx < 0 || idx >= g_entry_count) {
        close_modal();
        return;
    }
    char path[800];
    snprintf(path, sizeof(path), "%s/%s", g_dir, g_entries[idx].name);
    open_input_modal('r', path, "重命名", "输入新名称", g_entries[idx].name);
}

static void action_delete_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = g_action_idx;
    if (idx < 0 || idx >= g_entry_count) {
        close_modal();
        return;
    }
    char path[800];
    snprintf(path, sizeof(path), "%s/%s", g_dir, g_entries[idx].name);
    open_delete_modal(path, g_entries[idx].name);
}

static void open_file_action_sheet(int idx)
{
    if (idx < 0 || idx >= g_entry_count) return;
    close_modal();
    shelf_ime_hide();
    g_modal_mode = 'a';
    g_action_idx = idx;

    const file_entry_t * en = &g_entries[idx];
    char meta[80];
    format_entry_meta(en, meta, sizeof(meta));

    lv_obj_t * card = NULL;
    g_modal = shelf_ui_bottom_sheet(g_parent, 300, false,
                                    en->name, meta, modal_cancel_cb, &card);
    if (!card) return;

    const char * open_label = en->dir ? "打开文件夹" :
                              is_audio_ext(en->name) ? "播放音频" :
                              shelf_video_is_supported(en->name) ? "播放视频" :
                              shelf_image_ext_supported(en->name) ? "查看图片" : "打开";
    const char * open_icon = en->dir ? "folder" :
                             (is_audio_ext(en->name) || shelf_video_is_supported(en->name))
                             ? "play_arrow_fill" : "image";

    lv_obj_t * group = shelf_ui_card_create(card, SHELF_MARGIN_X, 96, SHELF_CONTENT_W, 180);
    lv_obj_set_style_radius(group, SHELF_RAD_LG, 0);

    shelf_ui_list_row(group, 0, 60, false,
                      open_icon, SHELF_COL_PRIMARY_CONTAINER, SHELF_COL_PRIMARY,
                      open_label, NULL, NULL, true, action_open_cb, NULL);
    shelf_ui_list_row(group, 60, 60, false,
                      "edit", SHELF_COL_SURFACE_LOW, SHELF_COL_ON_SURFACE_VARIANT,
                      "重命名", NULL, NULL, true, action_rename_cb, NULL);
    shelf_row_t del = shelf_ui_list_row(group, 120, 60, true,
                                        "delete", SHELF_COL_ERROR_CONTAINER, SHELF_COL_ERROR,
                                        "删除", NULL, NULL, false, action_delete_cb, NULL);
    if (del.title) {
        lv_obj_set_style_text_color(del.title, lv_color_hex(SHELF_COL_ERROR), 0);
    }
}

static void new_folder_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    open_input_modal('n', NULL, "新建文件夹", "输入文件夹名称", "");
}

/* =================================================== Virtualized Row Pool */

static void row_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int slot = (int) (intptr_t) lv_event_get_user_data(e);
    if (slot < 0 || slot >= FILE_POOL_SLOTS) return;
    open_entry_by_index(g_pool[slot].entry_idx);
}

static void more_btn_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int slot = (int) (intptr_t) lv_event_get_user_data(e);
    if (slot < 0 || slot >= FILE_POOL_SLOTS) return;
    open_file_action_sheet(g_pool[slot].entry_idx);
}

static void bind_row_slot(int slot, int idx)
{
    file_row_slot_t * r = &g_pool[slot];
    if (!r->row) return;
    if (idx < 0 || idx >= g_entry_count) {
        r->entry_idx = -1;
        lv_obj_add_flag(r->row, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    lv_obj_remove_flag(r->row, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_y(r->row, idx * FILE_ROW_H);

    if (r->entry_idx == idx) return;
    r->entry_idx = idx;

    const file_entry_t * en = &g_entries[idx];
    const char * icon_name = "description";
    uint32_t bg = SHELF_COL_SURFACE_CONTAINER;
    uint32_t fg = SHELF_COL_ON_SURFACE_VARIANT;
    entry_badge_style(en, &icon_name, &bg, &fg);

    lv_obj_set_style_bg_color(r->badge, lv_color_hex(bg), 0);
    shelf_icon_set(r->icon, icon_name);
    lv_obj_set_style_image_recolor(r->icon, lv_color_hex(fg), 0);

    lv_label_set_text(r->name_lbl, en->name);
    char meta[80];
    format_entry_meta(en, meta, sizeof(meta));
    lv_label_set_text(r->meta_lbl, meta);

    if (idx == g_entry_count - 1) lv_obj_add_flag(r->divider, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(r->divider, LV_OBJ_FLAG_HIDDEN);
}

static void sync_visible_rows(void)
{
    if (!g_list || !g_card) return;
    if (g_entry_count <= 0) {
        for (int s = 0; s < FILE_POOL_SLOTS; s++) bind_row_slot(s, -1);
        return;
    }
    int32_t sy = lv_obj_get_scroll_y(g_list);
    int32_t content_sy = (sy > FILE_LIST_Y) ? (sy - FILE_LIST_Y) : 0;
    int first = (int) (content_sy / FILE_ROW_H);
    int max_first = g_entry_count > FILE_POOL_SLOTS ? (g_entry_count - FILE_POOL_SLOTS) : 0;
    if (first > max_first) first = max_first;

    for (int i = 0; i < FILE_POOL_SLOTS; i++) {
        int idx = first + i;
        int slot = idx % FILE_POOL_SLOTS;
        bind_row_slot(slot, idx < g_entry_count ? idx : -1);
    }
}

static void list_scroll_cb(lv_event_t * e)
{
    (void) e;
    sync_visible_rows();
}

static void files_collapse_cb(shelf_collapsible_header_t * ctrl,
                              int32_t progress_1000, bool pinned, void * ud)
{
    (void) ctrl;
    (void) pinned;
    (void) ud;
    if (g_crumb_bar && lv_obj_is_valid(g_crumb_bar)) {
        int32_t cw = SHELF_CONTENT_W - (56 * progress_1000) / 1000;
        if (lv_obj_get_width(g_crumb_bar) != cw) {
            lv_obj_set_width(g_crumb_bar, cw);
        }
    }
    if (g_new_folder_btn && lv_obj_is_valid(g_new_folder_btn)) {
        int32_t ny = (SHELF_HDR_LARGE_TITLE_Y + 4) - (44 * progress_1000) / 1000;
        if (lv_obj_get_y(g_new_folder_btn) != ny) {
            lv_obj_set_y(g_new_folder_btn, ny);
        }
    }
}

static void refresh_dir_ex(int nav_dir)
{
    if (!g_list || !g_card) return;
    shelf_ime_hide();
    close_modal();
    g_entry_count = 0;
    g_dir_truncated = false;

    DIR * d = opendir(g_dir);
    if (!d) {
        set_status("无法读取目录");
        shelf_svc_toast("无法读取目录");
        rebuild_breadcrumbs();
        lv_obj_add_flag(g_card, LV_OBJ_FLAG_HIDDEN);
        if (g_empty) lv_obj_remove_flag(g_empty, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    struct dirent * ent;
    while (g_entries && (ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        if (g_entry_count >= FILE_MAX_ENTRIES) {
            g_dir_truncated = true;
            break;
        }
        char path[800];
        snprintf(path, sizeof(path), "%s/%s", g_dir, ent->d_name);
        struct stat st;
        if (stat(path, &st) != 0) continue;
        file_entry_t * en = &g_entries[g_entry_count++];
        memset(en, 0, sizeof(*en));
        snprintf(en->name, sizeof(en->name), "%s", ent->d_name);
        en->dir = S_ISDIR(st.st_mode);
        en->size = (uint64_t) st.st_size;
        en->mtime = st.st_mtime;
    }
    closedir(d);

    if (g_entry_count > 1)
        qsort(g_entries, (size_t) g_entry_count, sizeof(g_entries[0]), entry_cmp);

    rebuild_breadcrumbs();
    shelf_ui_collapsible_reset(&g_collapsible, false);

    for (int s = 0; s < FILE_POOL_SLOTS; s++) g_pool[s].entry_idx = -1;

    if (g_entry_count > 0) {
        int card_h = g_entry_count * FILE_ROW_H;
        lv_obj_set_size(g_card, SHELF_CONTENT_W, card_h);
        lv_obj_remove_flag(g_card, LV_OBJ_FLAG_HIDDEN);
        if (g_empty) lv_obj_add_flag(g_empty, LV_OBJ_FLAG_HIDDEN);
        sync_visible_rows();
        if (nav_dir != 0) {
            shelf_anim_page_slide(g_card, nav_dir, nav_dir > 0 ? 140 : 110);
        }
        char sub[64];
        if (g_dir_truncated) {
            snprintf(sub, sizeof(sub), "仅显示前 %d 项", FILE_MAX_ENTRIES);
        } else {
            snprintf(sub, sizeof(sub), "%d 个项目", g_entry_count);
        }
        set_status(sub);
    } else {
        lv_obj_add_flag(g_card, LV_OBJ_FLAG_HIDDEN);
        if (g_empty) {
            lv_obj_remove_flag(g_empty, LV_OBJ_FLAG_HIDDEN);
            if (nav_dir != 0) {
                shelf_anim_page_slide(g_empty, nav_dir, nav_dir > 0 ? 140 : 110);
            }
        }
        sync_visible_rows();
        set_status("0 个项目");
    }
}

static void viewer_changed_cb(void * ud)
{
    (void) ud;
    if (g_parent && g_list) refresh_dir();
}

static bool files_back_handler(void)
{
    if (shelf_gallery_handle_back()) return true;
    if (g_modal) {
        shelf_ime_hide();
        close_modal();
        return true;
    }
    if (strcmp(g_dir, g_root) != 0) {
        go_parent();
        return true;
    }
    return false;
}

static void app_create(lv_obj_t * parent, const shelf_app_t * app)
{
    (void) app;
    shelf_ui_apply_page(parent, false);

    g_parent = parent;
    g_subtitle = NULL;
    g_crumb_bar = NULL;
    g_new_folder_btn = NULL;
    g_list = NULL;
    g_card = NULL;
    g_empty = NULL;
    g_modal = NULL;
    g_modal_input = NULL;
    memset(&g_collapsible, 0, sizeof(g_collapsible));
    g_entry_count = 0;
    g_action_idx = -1;
    free(g_entries);
    g_entries = (file_entry_t *) calloc(FILE_MAX_ENTRIES, sizeof(file_entry_t));
    memset(g_pool, 0, sizeof(g_pool));

    if (access("/card", F_OK) == 0) {
        snprintf(g_root, sizeof(g_root), "/card");
    } else {
        const char * env = getenv("SHELF_ROOT");
        snprintf(g_root, sizeof(g_root), "%s", (env && env[0]) ? env : "/");
    }
    snprintf(g_dir, sizeof(g_dir), "%s", g_root);

    /* Full-height vertical scroll list behind collapsible header & floating chrome */
    g_list = shelf_ui_scroll_col(parent, 0, 0, SHELF_W, SHELF_HOME_SAFE_Y);
    lv_obj_set_style_pad_bottom(g_list, 20, 0);
    lv_obj_add_event_cb(g_list, list_scroll_cb, LV_EVENT_SCROLL, NULL);

    g_card = shelf_ui_card_group(g_list, FILE_LIST_Y, FILE_ROW_H);

    for (int s = 0; s < FILE_POOL_SLOTS; s++) {
        lv_obj_t * row = shelf_ui_box(g_card, 0, 0, SHELF_CONTENT_W, FILE_ROW_H);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_style(row, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        lv_obj_add_event_cb(row, row_clicked_cb, LV_EVENT_SHORT_CLICKED, (void *) (intptr_t) s);

        /* 36x36 r=10 tonal file-type icon badge */
        lv_obj_t * badge = shelf_ui_box(row, 16, (FILE_ROW_H - 36) / 2, 36, 36);
        lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(badge, 10, 0);
        lv_obj_clear_flag(badge, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_t * ic = shelf_ui_icon(badge, "folder", 0, 0, 20, SHELF_COL_CAT_AUDIO_FG);
        lv_obj_center(ic);

        /* Crisp 18px filename + 14px metadata */
        lv_obj_t * name_lbl = shelf_ui_label(row, "", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
        lv_label_set_long_mode(name_lbl, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_pos(name_lbl, 64, 13);
        lv_obj_set_width(name_lbl, 304);

        lv_obj_t * meta_lbl = shelf_ui_label(row, "", SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_MUTED);
        lv_label_set_long_mode(meta_lbl, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_pos(meta_lbl, 64, 41);
        lv_obj_set_width(meta_lbl, 304);

        /* Visible 48x48 tonal more-action button */
        lv_obj_t * more = shelf_ui_button(row, SHELF_CONTENT_W - 60, (FILE_ROW_H - 48) / 2,
                                          SHELF_TOUCH_MIN, SHELF_TOUCH_MIN,
                                          SHELF_BTN_ICON_TONAL, "more_vert", NULL,
                                          more_btn_cb, (void *) (intptr_t) s);

        lv_obj_t * div = shelf_ui_divider(row, 64, FILE_ROW_H - 1, SHELF_CONTENT_W - 80, false);

        g_pool[s].row = row;
        g_pool[s].badge = badge;
        g_pool[s].icon = ic;
        g_pool[s].name_lbl = name_lbl;
        g_pool[s].meta_lbl = meta_lbl;
        g_pool[s].more_btn = more;
        g_pool[s].divider = div;
        g_pool[s].entry_idx = -1;
    }

    /* Large header + visible 48x48 tonal New Folder icon button */
    shelf_header_t hdr = shelf_ui_header_large(parent, "文件", "存储卡",
                                               NULL, NULL, NULL, NULL);
    g_subtitle = hdr.subtitle;

    /* Interactive horizontal breadcrumb capsule bar (44px tall) */
    g_crumb_bar = lv_obj_create(parent);
    lv_obj_remove_style_all(g_crumb_bar);
    lv_obj_set_pos(g_crumb_bar, SHELF_MARGIN_X, 136);
    lv_obj_set_size(g_crumb_bar, SHELF_CONTENT_W, 44);
    lv_obj_add_flag(g_crumb_bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(g_crumb_bar, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(g_crumb_bar, LV_SCROLLBAR_MODE_OFF);
    lv_obj_clear_flag(g_crumb_bar, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_flex_flow(g_crumb_bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_crumb_bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g_crumb_bar, 6, 0);

    shelf_collapsible_cfg_t ccfg = {
        .parent = parent,
        .scroll = g_list,
        .header = hdr.box,
        .floating_bar = g_crumb_bar,
        .collapse_px = 124,
        .pinned_apron_h = 68,
        .dark = false,
        .use_pinned_rim = false,
        .tap_top_to_scroll = true,
        .on_change = files_collapse_cb,
    };
    shelf_ui_collapsible_init(&g_collapsible, &ccfg);

    g_new_folder_btn = shelf_ui_button(parent,
                                       SHELF_W - SHELF_MARGIN_X - SHELF_TOUCH_MIN,
                                       SHELF_HDR_LARGE_TITLE_Y + 4,
                                       SHELF_TOUCH_MIN, SHELF_TOUCH_MIN,
                                       SHELF_BTN_TONAL, "create_new_folder", NULL,
                                       new_folder_cb, NULL);
    lv_obj_move_foreground(g_new_folder_btn);

    g_empty = shelf_ui_empty_state(parent, 270, "folder", "此文件夹为空",
                                   "点击右上角按钮可新建文件夹");
    lv_obj_add_flag(g_empty, LV_OBJ_FLAG_HIDDEN);

    shelf_gallery_set_change_cb(viewer_changed_cb, NULL);
    shelf_svc_set_back_handler(files_back_handler);

    shelf_otg_state_t ost;
    shelf_otg_get_state(&ost);
    g_last_otg_seq = ost.seq;
    g_last_otg_tick = lv_tick_get();
    refresh_dir();
}

static void app_tick(void)
{
    if (lv_tick_elaps(g_last_otg_tick) < 800) return;
    g_last_otg_tick = lv_tick_get();
    shelf_otg_state_t ost;
    shelf_otg_get_state(&ost);
    if (ost.seq == g_last_otg_seq) return;
    g_last_otg_seq = ost.seq;
    if (g_modal) return;
    if (strcmp(g_dir, g_root) == 0) {
        refresh_dir();
    } else if (access(g_dir, F_OK) != 0) {
        snprintf(g_dir, sizeof(g_dir), "%s", g_root);
        refresh_dir();
    } else if (strncmp(g_dir, "/card/USB", 9) == 0) {
        refresh_dir();
    }
}

static void app_destroy(void)
{
    shelf_svc_set_back_handler(NULL);
    shelf_gallery_set_change_cb(NULL, NULL);
    shelf_gallery_close_viewer();
    if (g_card) shelf_anim_cancel(g_card);
    if (g_empty) shelf_anim_cancel(g_empty);
    close_modal();
    shelf_ime_hide();
    free(g_entries);
    g_entries = NULL;
    memset(g_pool, 0, sizeof(g_pool));
    memset(&g_collapsible, 0, sizeof(g_collapsible));
    g_parent = NULL;
    g_subtitle = NULL;
    g_crumb_bar = NULL;
    g_new_folder_btn = NULL;
    g_list = NULL;
    g_card = NULL;
    g_empty = NULL;
    g_entry_count = 0;
}

static const shelf_app_ops_t g_files_ops = {
    .id = "files",
    .create = app_create,
    .tick = app_tick,
    .destroy = app_destroy,
};
SHELF_APP_REGISTER(g_files_ops);
