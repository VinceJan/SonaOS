#define _GNU_SOURCE
#include "shelf_gallery.h"
#include "shelf_image.h"
#include "shelf_ui_kit.h"
#include "shelf_icon.h"

#include "misc/cache/instance/lv_image_cache.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define VIEW_MAX_IMAGES 240
#define VIEW_PATH_MAX   768

extern void shelf_ui_show_toast(const char * msg);

static lv_obj_t * g_view_root;
static lv_obj_t * g_view_top;
static lv_obj_t * g_view_bottom;
static lv_obj_t * g_view_img;
static lv_obj_t * g_view_err_box;
static lv_obj_t * g_view_msg;
static lv_obj_t * g_view_title;
static lv_obj_t * g_view_counter;
static lv_obj_t * g_view_meta;
static lv_obj_t * g_view_prev_btn;
static lv_obj_t * g_view_next_btn;
static lv_obj_t * g_view_info;
static lv_obj_t * g_view_confirm;

static uint16_t * g_view_pixels;
static lv_image_dsc_t g_view_dsc;
static int g_view_w;
static int g_view_h;

static char (*g_view_paths)[VIEW_PATH_MAX];
static int g_view_count;
static int g_view_index;
static bool g_view_chrome = true;
static bool g_view_ok;

static shelf_gallery_change_cb_t g_change_cb;
static void * g_change_ud;

static void format_size(uint64_t size, char * out, size_t cap)
{
    if (size >= 1048576ull)
        snprintf(out, cap, "%.1f MB", (double) size / 1048576.0);
    else if (size >= 1024ull)
        snprintf(out, cap, "%.1f KB", (double) size / 1024.0);
    else
        snprintf(out, cap, "%llu B", (unsigned long long) size);
}

static void format_mtime(const char * path, char * out, size_t cap)
{
    struct stat st;
    if (!path || stat(path, &st) != 0 || st.st_mtime <= 0) {
        snprintf(out, cap, "未知");
        return;
    }
    struct tm tmv;
    if (!localtime_r(&st.st_mtime, &tmv)) {
        snprintf(out, cap, "未知");
        return;
    }
    snprintf(out, cap, "%04d-%02d-%02d %02d:%02d",
             tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
             tmv.tm_hour, tmv.tm_min);
}

int shelf_gallery_path_cmp(const char * a, const char * b)
{
    if (!a && !b) return 0;
    if (!a) return -1;
    if (!b) return 1;
    return strcasecmp(a, b);
}

static int view_path_qsort_cmp(const void * a, const void * b)
{
    return shelf_gallery_path_cmp((const char *) a, (const char *) b);
}

static void format_friendly_path(const char * path, char * out, size_t cap)
{
    if (!out || cap == 0) return;
    if (!path || !path[0]) {
        out[0] = '\0';
        return;
    }

    char normalized[VIEW_PATH_MAX];
    const char * rel = NULL;
    const char * root = shelf_root();
    if (strncmp(path, "/card/", 6) == 0) {
        rel = path + 6;
    } else if (strcmp(path, "/card") == 0) {
        rel = "";
    } else if (root && root[0]) {
        size_t rlen = strlen(root);
        if (strncmp(path, root, rlen) == 0 && (path[rlen] == '/' || path[rlen] == '\0')) {
            rel = path[rlen] == '/' ? path + rlen + 1 : "";
        }
    }
    if (!rel) {
        static const char * const known_roots[] = {
            "/tmp/shelf_preview_root/",
            "/r1fw/work/shelf_card/",
        };
        for (size_t i = 0; i < sizeof(known_roots) / sizeof(known_roots[0]); i++) {
            size_t len = strlen(known_roots[i]);
            if (strncmp(path, known_roots[i], len) == 0) {
                rel = path + len;
                break;
            }
        }
    }

    if (rel) {
        if (rel[0]) snprintf(normalized, sizeof(normalized), "存储卡/%s", rel);
        else snprintf(normalized, sizeof(normalized), "存储卡");
    } else {
        snprintf(normalized, sizeof(normalized), "%s", path);
    }

    /* Preserve filename by middle-eliding long paths so the end is never chopped off. */
    if (strlen(normalized) <= 44) {
        snprintf(out, cap, "%s", normalized);
        return;
    }
    const char * last_slash = strrchr(normalized, '/');
    if (!last_slash || !last_slash[1]) {
        snprintf(out, cap, "%s", normalized);
        return;
    }
    const char * filename = last_slash + 1;
    const char * first_slash = strchr(normalized, '/');
    if (first_slash && first_slash < last_slash) {
        size_t head_len = (size_t) (first_slash - normalized);
        snprintf(out, cap, "%.*s/…/%s", (int) head_len, normalized, filename);
    } else {
        snprintf(out, cap, "…/%s", filename);
    }
}

static void view_free_image(void)
{
    if (g_view_img) lv_image_set_src(g_view_img, NULL);
    if (g_view_pixels) {
        lv_image_cache_drop(&g_view_dsc);
        free(g_view_pixels);
        g_view_pixels = NULL;
    }
    memset(&g_view_dsc, 0, sizeof(g_view_dsc));
    g_view_w = 0;
    g_view_h = 0;
}

static void close_info_sheet(void)
{
    if (g_view_info) {
        lv_obj_delete(g_view_info);
        g_view_info = NULL;
    }
}

static void close_delete_confirm(void)
{
    if (g_view_confirm) {
        lv_obj_delete(g_view_confirm);
        g_view_confirm = NULL;
    }
}

static void info_close_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    close_info_sheet();
}

static void show_info_sheet(const char * path, const shelf_image_info_t * info, bool ok)
{
    close_info_sheet();
    close_delete_confirm();
    if (!g_view_root) return;

    const char * base = strrchr(path ? path : "", '/');
    base = base ? base + 1 : (path ? path : "");

    char size_str[32] = "未知";
    format_size(info ? info->file_size : 0, size_str, sizeof(size_str));

    char date_str[32] = "未知";
    format_mtime(path, date_str, sizeof(date_str));

    char dims_str[64] = "解析失败";
    char orient_str[80] = "未知";
    char note_str[160] = "";
    if (info && info->width > 0 && info->height > 0) {
        snprintf(dims_str, sizeof(dims_str), "%d × %d px", info->width, info->height);
        int o = info->orientation;
        if (o >= 5 && o <= 8)
            snprintf(orient_str, sizeof(orient_str), "EXIF %d（已自动旋转）", o);
        else if (o == 2 || o == 3 || o == 4)
            snprintf(orient_str, sizeof(orient_str), "EXIF %d（已自动翻转）", o);
        else
            snprintf(orient_str, sizeof(orient_str), "正常");
        if (!ok && info->note[0]) snprintf(note_str, sizeof(note_str), "%s", info->note);
    } else if (info && info->note[0]) {
        snprintf(note_str, sizeof(note_str), "%s", info->note);
    }

    char fmt_str[64];
    snprintf(fmt_str, sizeof(fmt_str), "%s%s",
             info ? shelf_image_format_name(info->format) : "未知",
             (info && info->progressive) ? "（渐进式）" : "");

    char path_str[VIEW_PATH_MAX];
    format_friendly_path(path, path_str, sizeof(path_str));

    bool show_warn = (!ok || note_str[0] != '\0');
    int sheet_h = show_warn ? 444 : 396;

    lv_obj_t * card = NULL;
    g_view_info = shelf_ui_bottom_sheet(g_view_root, sheet_h, true,
                                        "图片信息", base, info_close_cb, &card);
    if (!card) return;

    static const char * const keys[6] = {
        "尺寸", "格式", "文件大小", "修改日期", "方向", "路径"
    };
    const char * vals[6] = {
        dims_str, fmt_str, size_str, date_str, orient_str, path_str
    };

    const int row_h = 46;
    const int base_y = 92;
    for (int i = 0; i < 6; i++) {
        int ry = base_y + i * row_h;
        lv_obj_t * k = shelf_ui_label(card, keys[i], SHELF_FONT_BODY, SHELF_DARK_ON_MUTED);
        lv_obj_set_pos(k, SHELF_MARGIN_X, ry + 13);
        lv_obj_set_width(k, 92);

        lv_obj_t * v = shelf_ui_label(card, vals[i],
                                      (i == 5) ? SHELF_FONT_CAPTION : SHELF_FONT_BODY,
                                      (i == 5) ? SHELF_DARK_ON_VARIANT : SHELF_DARK_ON_SURFACE);
        lv_label_set_long_mode(v, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_align(v, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_pos(v, 116, ry + ((i == 5) ? 15 : 13));
        lv_obj_set_width(v, SHELF_W - 116 - SHELF_MARGIN_X);

        if (i < 5) {
            shelf_ui_divider(card, SHELF_MARGIN_X, ry + row_h - 1, SHELF_CONTENT_W, true);
        }
    }

    /* Show decode warning badge only when decoding actually failed or reported an issue. */
    if (show_warn) {
        int chip_y = base_y + 6 * row_h + 14;
        const char * status_txt = note_str[0] ? note_str : "此图片无法解码";
        lv_obj_t * badge = shelf_ui_badge(card, status_txt, 0x3D2020, 0xF5A4A4);
        lv_obj_set_pos(badge, SHELF_MARGIN_X, chip_y);
    }
}

static void view_info_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (!g_view_root || g_view_index < 0 || g_view_index >= g_view_count) return;
    shelf_image_info_t info;
    memset(&info, 0, sizeof(info));
    bool probed = shelf_image_probe(g_view_paths[g_view_index], &info);
    show_info_sheet(g_view_paths[g_view_index], probed ? &info : NULL, g_view_ok);
}

static void view_load_index(int index);

static void view_close_internal(void)
{
    close_info_sheet();
    close_delete_confirm();
    view_free_image();
    if (g_view_root) {
        lv_obj_delete(g_view_root);
        g_view_root = NULL;
    }
    g_view_top = NULL;
    g_view_bottom = NULL;
    g_view_img = NULL;
    g_view_err_box = NULL;
    g_view_msg = NULL;
    g_view_title = NULL;
    g_view_counter = NULL;
    g_view_meta = NULL;
    g_view_prev_btn = NULL;
    g_view_next_btn = NULL;
    free(g_view_paths);
    g_view_paths = NULL;
    g_view_count = 0;
    g_view_index = 0;
    g_view_ok = false;
}

static void delete_cancel_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    close_delete_confirm();
}

static void delete_confirm_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    close_delete_confirm();
    if (!g_view_root || g_view_index < 0 || g_view_index >= g_view_count) return;

    char target[VIEW_PATH_MAX];
    snprintf(target, sizeof(target), "%s", g_view_paths[g_view_index]);
    if (unlink(target) != 0) {
        shelf_log("gallery: failed to delete %s", target);
        shelf_ui_show_toast("删除照片失败");
        return;
    }
    shelf_log("gallery: deleted %s", target);
    shelf_ui_show_toast("已删除照片");

    for (int i = g_view_index; i + 1 < g_view_count; i++) {
        memcpy(g_view_paths[i], g_view_paths[i + 1], VIEW_PATH_MAX);
    }
    g_view_count--;

    if (g_change_cb) g_change_cb(g_change_ud);

    if (g_view_count <= 0) {
        view_close_internal();
        return;
    }
    if (g_view_index >= g_view_count) g_view_index = g_view_count - 1;
    view_load_index(g_view_index);
}

static void view_delete_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (!g_view_root || g_view_index < 0 || g_view_index >= g_view_count) return;
    close_info_sheet();
    close_delete_confirm();
    const char * path = g_view_paths[g_view_index];
    const char * base = strrchr(path, '/');
    base = base ? base + 1 : path;
    char body[256];
    snprintf(body, sizeof(body), "确定要永久删除「%s」吗？此操作无法撤销。", base);
    g_view_confirm = shelf_ui_confirm_dialog(g_view_root, "删除照片", body,
                                             "删除", true,
                                             delete_confirm_cb, delete_cancel_cb, NULL);
}

static void view_prev_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (g_view_count > 1) view_load_index(g_view_index - 1);
}

static void view_next_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (g_view_count > 1) view_load_index(g_view_index + 1);
}

static void view_update_nav_buttons(void)
{
    bool multi = g_view_count > 1;
    if (g_view_prev_btn) {
        if (multi) lv_obj_remove_flag(g_view_prev_btn, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_view_prev_btn, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_view_next_btn) {
        if (multi) lv_obj_remove_flag(g_view_next_btn, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_view_next_btn, LV_OBJ_FLAG_HIDDEN);
    }
}

static void view_load_index(int index)
{
    if (!g_view_root || g_view_count <= 0) return;
    if (index < 0) index = g_view_count - 1;
    if (index >= g_view_count) index = 0;
    g_view_index = index;
    view_free_image();
    close_info_sheet();
    close_delete_confirm();
    view_update_nav_buttons();

    const char * path = g_view_paths[g_view_index];
    const char * base = strrchr(path, '/');
    base = base ? base + 1 : path;
    if (g_view_title) lv_label_set_text(g_view_title, base);

    shelf_image_info_t info;
    memset(&info, 0, sizeof(info));
    bool probed = shelf_image_probe(path, &info);
    uint16_t * px = NULL;
    int w = 0, h = 0;
    bool ok = shelf_image_decode_fit(path, SHELF_W, SHELF_H, &px, &w, &h);
    g_view_ok = ok && px != NULL;
    if (g_view_ok) {
        g_view_pixels = px;
        g_view_w = w;
        g_view_h = h;
        int x = (SHELF_W - w) / 2;
        int y = (SHELF_H - h) / 2;
        if (x < 0) x = 0;
        if (y < 0) y = 0;
        memset(&g_view_dsc, 0, sizeof(g_view_dsc));
        g_view_dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
        g_view_dsc.header.cf = LV_COLOR_FORMAT_RGB565;
        g_view_dsc.header.w = (uint32_t) w;
        g_view_dsc.header.h = (uint32_t) h;
        g_view_dsc.header.stride = (uint32_t) w * 2;
        g_view_dsc.data_size = (uint32_t) w * (uint32_t) h * 2;
        g_view_dsc.data = (const uint8_t *) px;
        lv_image_set_src(g_view_img, &g_view_dsc);
        lv_obj_set_pos(g_view_img, x, y);
        lv_obj_set_size(g_view_img, w, h);
        lv_obj_remove_flag(g_view_img, LV_OBJ_FLAG_HIDDEN);
        if (g_view_err_box) lv_obj_add_flag(g_view_err_box, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(g_view_img, LV_OBJ_FLAG_HIDDEN);
        if (g_view_msg) {
            char msg[192];
            snprintf(msg, sizeof(msg), "无法显示此图片%s%s",
                     (probed && info.note[0]) ? "\n" : "",
                     (probed && info.note[0]) ? info.note : "");
            lv_label_set_text(g_view_msg, msg);
        }
        if (g_view_err_box) lv_obj_remove_flag(g_view_err_box, LV_OBJ_FLAG_HIDDEN);
    }

    char counter[32], meta[112];
    snprintf(counter, sizeof(counter), "%d / %d", g_view_index + 1, g_view_count);
    if (g_view_counter) lv_label_set_text(g_view_counter, counter);

    if (probed && info.width > 0) {
        char sz[32];
        format_size(info.file_size, sz, sizeof(sz));
        snprintf(meta, sizeof(meta), "%s · %d×%d · %s",
                 shelf_image_format_name(info.format), info.width, info.height, sz);
    } else if (probed) {
        snprintf(meta, sizeof(meta), "%s", shelf_image_format_name(info.format));
    } else {
        snprintf(meta, sizeof(meta), "无法解析元信息");
    }
    if (g_view_meta) lv_label_set_text(g_view_meta, meta);
    shelf_log("gallery: view %s %s", path, g_view_ok ? "ok" : "failed");
}

static void view_back_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    view_close_internal();
}

static void view_gesture_cb(lv_event_t * e)
{
    if (g_view_info || g_view_confirm) return;
    lv_indev_t * indev = lv_event_get_indev(e);
    if (!indev || g_view_count <= 1) return;
    lv_dir_t dir = lv_indev_get_gesture_dir(indev);
    if (dir == LV_DIR_LEFT) view_load_index(g_view_index + 1);
    else if (dir == LV_DIR_RIGHT) view_load_index(g_view_index - 1);
}

static void view_tap_cb(lv_event_t * e)
{
    if (lv_event_get_code(e) != LV_EVENT_SHORT_CLICKED) return;
    if (g_view_info || g_view_confirm) return;
    g_view_chrome = !g_view_chrome;
    if (g_view_chrome) {
        if (g_view_top) lv_obj_remove_flag(g_view_top, LV_OBJ_FLAG_HIDDEN);
        if (g_view_bottom) lv_obj_remove_flag(g_view_bottom, LV_OBJ_FLAG_HIDDEN);
    } else {
        if (g_view_top) lv_obj_add_flag(g_view_top, LV_OBJ_FLAG_HIDDEN);
        if (g_view_bottom) lv_obj_add_flag(g_view_bottom, LV_OBJ_FLAG_HIDDEN);
    }
}

void shelf_gallery_open_viewer(const char * const * paths, int count, int index)
{
    if (!paths || count <= 0) return;
    if (!g_shelf_styles.initialized) shelf_theme_init();
    view_close_internal();

    if (count > VIEW_MAX_IMAGES) count = VIEW_MAX_IMAGES;
    if (index < 0) index = 0;
    if (index >= count) index = count - 1;
    g_view_paths = (char (*)[VIEW_PATH_MAX]) calloc((size_t) count, VIEW_PATH_MAX);
    if (!g_view_paths) return;
    char wanted_path[VIEW_PATH_MAX] = "";
    if (paths[index]) {
        snprintf(wanted_path, sizeof(wanted_path), "%s", paths[index]);
    }
    for (int i = 0; i < count; i++) {
        if (!paths[i]) continue;
        if (snprintf(g_view_paths[g_view_count], VIEW_PATH_MAX, "%s", paths[i]) >= VIEW_PATH_MAX)
            continue;
        g_view_count++;
    }
    if (g_view_count == 0) {
        free(g_view_paths);
        g_view_paths = NULL;
        return;
    }
    /* Deterministic path sort matching Gallery grid so tile #N always opens as N / total. */
    if (g_view_count > 1) {
        qsort(g_view_paths, (size_t) g_view_count, VIEW_PATH_MAX, view_path_qsort_cmp);
    }
    int mapped = 0;
    if (wanted_path[0]) {
        for (int i = 0; i < g_view_count; i++) {
            if (strcmp(g_view_paths[i], wanted_path) == 0) {
                mapped = i;
                break;
            }
        }
    }
    g_view_index = mapped;

    /* Solid Warm Obsidian (#141312) immersion backdrop — zero banding */
    g_view_root = shelf_ui_box(lv_layer_top(), 0, 0, SHELF_W, SHELF_H);
    lv_obj_add_style(g_view_root, &g_shelf_styles.page_dark, 0);
    lv_obj_add_flag(g_view_root, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_view_root, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_view_root, view_gesture_cb, LV_EVENT_GESTURE, NULL);
    lv_obj_add_event_cb(g_view_root, view_tap_cb, LV_EVENT_SHORT_CLICKED, NULL);

    g_view_img = lv_image_create(g_view_root);
    lv_obj_clear_flag(g_view_img, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(g_view_img, LV_OBJ_FLAG_HIDDEN);

    /* Centered error state */
    g_view_err_box = shelf_ui_box(g_view_root, 40, 300, 400, 180);
    lv_obj_clear_flag(g_view_err_box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(g_view_err_box, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t * err_badge = shelf_ui_box(g_view_err_box, (400 - 64) / 2, 0, 64, 64);
    lv_obj_add_style(err_badge, &g_shelf_styles.btn_icon_dark, 0);
    lv_obj_set_style_radius(err_badge, 32, 0);
    shelf_ui_icon(err_badge, "broken_image", 18, 18, 28, SHELF_DARK_ON_VARIANT);
    g_view_msg = shelf_ui_label(g_view_err_box, "", SHELF_FONT_BODY_LG, SHELF_DARK_ON_VARIANT);
    lv_obj_set_style_text_align(g_view_msg, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(g_view_msg, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_pos(g_view_msg, 0, 82);
    lv_obj_set_width(g_view_msg, 400);

    /* Translucent Top HUD */
    g_view_top = shelf_ui_box(g_view_root, 0, 0, SHELF_W, 96);
    lv_obj_set_style_bg_color(g_view_top, lv_color_hex(SHELF_DARK_CANVAS), 0);
    lv_obj_set_style_bg_opa(g_view_top, 204, 0);
    lv_obj_clear_flag(g_view_top, LV_OBJ_FLAG_CLICKABLE);
    shelf_ui_divider(g_view_top, 0, 95, SHELF_W, true);

    shelf_ui_button(g_view_top, SHELF_MARGIN_X, 32, SHELF_TOUCH_MIN, SHELF_TOUCH_MIN,
                    SHELF_BTN_ICON_DARK, "arrow_back", NULL, view_back_cb, NULL);

    /* Subtle filename + index inside fullscreen HUD only */
    g_view_title = shelf_ui_label(g_view_top, "", SHELF_FONT_BODY, SHELF_DARK_ON_SURFACE);
    lv_label_set_long_mode(g_view_title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(g_view_title, 80, 35);
    lv_obj_set_width(g_view_title, 232);

    g_view_counter = shelf_ui_label(g_view_top, "", SHELF_FONT_CAPTION, SHELF_DARK_ON_VARIANT);
    lv_obj_set_pos(g_view_counter, 80, 58);
    lv_obj_set_width(g_view_counter, 140);

    /* Info pill button — preserves exact "信息" direct child label for gallery-info preview hook */
    lv_obj_t * info_btn = shelf_ui_box(g_view_top, 320, 34, 84, 44);
    lv_obj_add_style(info_btn, &g_shelf_styles.btn_icon_dark, 0);
    lv_obj_add_style(info_btn, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
    lv_obj_set_style_radius(info_btn, SHELF_RAD_PILL, 0);
    lv_obj_add_flag(info_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(info_btn, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(info_btn, view_info_cb, LV_EVENT_SHORT_CLICKED, NULL);
    shelf_ui_icon(info_btn, "info", 12, 13, 18, SHELF_DARK_ON_SURFACE);
    lv_obj_t * info_lbl = shelf_ui_label(info_btn, "信息", SHELF_FONT_BODY, SHELF_DARK_ON_SURFACE);
    lv_obj_set_pos(info_lbl, 36, 13);

    /* Delete button */
    shelf_ui_button(g_view_top, 416, 34, 44, 44,
                    SHELF_BTN_ICON_DARK, "delete", NULL, view_delete_cb, NULL);

    /* Translucent Bottom HUD with Prev / Next and metadata */
    g_view_bottom = shelf_ui_box(g_view_root, 0, SHELF_H - 88, SHELF_W, 88);
    lv_obj_set_style_bg_color(g_view_bottom, lv_color_hex(SHELF_DARK_CANVAS), 0);
    lv_obj_set_style_bg_opa(g_view_bottom, 210, 0);
    lv_obj_clear_flag(g_view_bottom, LV_OBJ_FLAG_CLICKABLE);
    shelf_ui_divider(g_view_bottom, 0, 0, SHELF_W, true);

    g_view_prev_btn = shelf_ui_button(g_view_bottom, SHELF_MARGIN_X, 20,
                                      SHELF_TOUCH_MIN, SHELF_TOUCH_MIN,
                                      SHELF_BTN_ICON_DARK, "chevron_left", NULL,
                                      view_prev_cb, NULL);

    g_view_next_btn = shelf_ui_button(g_view_bottom, SHELF_W - SHELF_MARGIN_X - SHELF_TOUCH_MIN, 20,
                                      SHELF_TOUCH_MIN, SHELF_TOUCH_MIN,
                                      SHELF_BTN_ICON_DARK, "chevron_right", NULL,
                                      view_next_cb, NULL);

    g_view_meta = shelf_ui_label(g_view_bottom, "", SHELF_FONT_BODY, SHELF_DARK_ON_SURFACE);
    lv_label_set_long_mode(g_view_meta, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(g_view_meta, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(g_view_meta, 80, 22);
    lv_obj_set_width(g_view_meta, 320);

    lv_obj_t * hint = shelf_ui_label(g_view_bottom, "左右滑动切换 · 点击隐藏",
                                     SHELF_FONT_CAPTION, 0xA8A39A);
    lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(hint, 80, 48);
    lv_obj_set_width(hint, 320);

    g_view_chrome = true;
    lv_obj_move_foreground(g_view_root);
    view_load_index(g_view_index);
}

bool shelf_gallery_viewer_is_open(void)
{
    return g_view_root != NULL;
}

bool shelf_gallery_handle_back(void)
{
    if (!g_view_root) return false;
    if (g_view_confirm) {
        close_delete_confirm();
        return true;
    }
    if (g_view_info) {
        close_info_sheet();
        return true;
    }
    view_close_internal();
    return true;
}

void shelf_gallery_close_viewer(void)
{
    view_close_internal();
}

void shelf_gallery_set_change_cb(shelf_gallery_change_cb_t cb, void * user_data)
{
    g_change_cb = cb;
    g_change_ud = user_data;
}
