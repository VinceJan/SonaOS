#include "shelf.h"
#include "shelf_theme.h"
#include "shelf_ui_kit.h"
#include "shelf_services.h"
#include "shelf_app_api.h"
#include "shelf_notify_ui.h"
#include "shelf_drawer.h"
#include "shelf_audio.h"
#include "shelf_audioc.h"
#include "shelf_power.h"
#include "shelf_battery.h"
#include "shelf_keys.h"
#include "shelf_ime.h"
#include "shelf_clock.h"
#include "shelf_wifi.h"
#include "shelf_bt.h"
#include "shelf_otg.h"
#include "shelf_lockscreen.h"
#include "shelf_icon.h"

#include <errno.h>
#include <fcntl.h>
#ifdef __GLIBC__
#include <malloc.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* Home grid geometry aligned to SHELF_MARGIN_X=20 / SHELF_CONTENT_W=440
 * with regenerated 80x80 Matte Ceramic Squircle icons. */
#define ICON_SIZE 80
#define ICON_X 15
#define ICON_Y 6
#define CELL_W 110
#define CELL_H 116
#define ROW_PITCH 128
#define GRID_X 20
#define GRID_Y 12
#define LABEL_Y 92

#define TV_Y 52
#define TV_H 524
#define DOTS_Y 590
#define DOCK_X 20
#define DOCK_Y 622
#define DOCK_W 440
#define DOCK_H 112
#define DOCK_PAD_X 12
#define DOCK_CELL_W 104
#define DOCK_CELL_H 96
#define HOME_BAR_W 134
#define HOME_BAR_H 5
#define HOME_BAR_Y SHELF_HOME_PILL_Y
#define HOME_HIT_W 180

#define EDGE_BOTTOM_DRAG_Y   770
#define HOME_DRAG_COMMIT_DY  (-56)
#define HOME_DRAG_FLICK_DY   (-28)
#define HOME_DRAG_FLICK_VY   (-450)

#define VOL_HUD_W            312
#define VOL_HUD_H            54
#define VOL_HUD_Y            52
#define VOL_HUD_SLIDER_X     48
#define VOL_HUD_SLIDER_W     196
#define VOL_HUD_SLIDER_H     20
#define VOL_HUD_HOLD_MS      1400

#define POWER_SHEET_W        440
#define POWER_SHEET_H        364
#define POWER_SHEET_Y        416

typedef struct shelf_cell {
    lv_obj_t * obj;
    lv_obj_t * art;
    lv_obj_t * label;
    int app;
    int page;   /* -1 for dock entries */
    int slot;
    int icon_x;
    int icon_y;
    lv_point_t grab;
    int page_px;
    int page_py;
    bool moved;
} shelf_cell_t;

typedef struct {
    lv_obj_t * blocker;
    lv_obj_t * card;
    lv_obj_t * art;
    int x0, y0;
    bool opening;
    bool slide_dismiss;
    int app_index;
    shelf_cell_t * cell;
} transition_t;

typedef struct {
    int8_t     state; /* 0=idle 1=armed 2=active 3=cancelled */
    lv_point_t start_pt;
    int32_t    last_y;
    uint32_t   last_tick;
    int32_t    vy;
} home_drag_t;

/* Shared static styles for launcher chrome (64MB RAM mandate). */
static lv_style_t s_style_home_bg;
static lv_style_t s_style_cell_idle;
static lv_style_t s_style_cell_pressed;
static lv_style_t s_style_cell_drag;
static lv_style_t s_style_cell_label;
static lv_style_t s_style_dot_active;
static lv_style_t s_style_dot_idle;
static lv_style_t s_style_toast;
static lv_style_t s_style_status_hit;
static bool s_launcher_styles_inited;

static lv_obj_t * g_scr;
static lv_obj_t * g_tileview;
static lv_obj_t * g_tiles[SHELF_MAX_PAGES];
static int g_page_count;
static int g_active_page;
static shelf_cell_t g_grid_cells[SHELF_MAX_PAGES][SHELF_PAGE_SIZE];
static shelf_cell_t * g_page_cells[SHELF_MAX_PAGES][SHELF_PAGE_SIZE];
static int g_page_count_cells[SHELF_MAX_PAGES];
static shelf_cell_t g_dock_cells[SHELF_GRID_COLS];
static int g_dock_count;
static lv_obj_t * g_dots[SHELF_MAX_PAGES];

static lv_obj_t * g_time_label;
static lv_obj_t * g_debug_label;
static lv_obj_t * g_brand_label;
static lv_obj_t * g_wifi_status_icon;
static lv_obj_t * g_bt_status_icon;
static lv_obj_t * g_power_icon;
static lv_obj_t * g_dock;
static lv_obj_t * g_home_bar;
static lv_obj_t * g_app_view;
static lv_obj_t * g_app_home_hit;
static lv_obj_t * g_app_home_bar;
static bool g_app_home_dark;
static lv_obj_t * g_batt_group;
static lv_obj_t * g_batt_shell;
static lv_obj_t * g_batt_nub;
static lv_obj_t * g_batt_fill;
static lv_obj_t * g_batt_label;
static lv_obj_t * g_batt_bolt;
static lv_point_precise_t g_batt_bolt_pts[6] = {
    {15, 0}, {10, 6}, {14, 6}, {11, 12}, {17, 5}, {13, 5}
};
static lv_obj_t * g_toast;
static lv_obj_t * g_toast_label;
static bool g_toast_visible;
static uint32_t g_toast_start;
static uint32_t g_toast_ms = 2000;

/* Persistent single-instance Global Volume HUD pill (0 runtime allocs, 0 timers). */
static lv_obj_t * g_vol_hud;
static lv_obj_t * g_vol_hud_icon;
static lv_obj_t * g_vol_hud_slider;
static lv_obj_t * g_vol_hud_cap_tick;
static lv_obj_t * g_vol_hud_label;
static bool g_vol_hud_visible;
static bool g_vol_hud_dragging;
static bool g_vol_hud_syncing;
static int g_vol_hud_val = 60;
static int g_vol_hud_cap = 100;
static uint32_t g_vol_hud_last_key_tick;

static lv_obj_t * g_screen_off_catcher;
static lv_obj_t * g_power_modal;
static lv_obj_t * g_power_card;
static bool g_power_closing;

lv_font_t * g_font_12;
lv_font_t * g_font_14;
lv_font_t * g_font_18;
lv_font_t * g_font_24;
lv_font_t * g_font_30;
lv_font_t * g_font_40;
lv_font_t * g_font_48;
lv_font_t * g_font_72;

static bool g_busy;
static bool g_dragging;
static shelf_cell_t * g_drag_cell;
static uint32_t g_suppress_click_until;
static int g_open_app = -1;
static shelf_cell_t * g_open_cell;
static const shelf_app_ops_t * g_current_ops;
typedef struct {
    lv_indev_t *       indev;
    lv_indev_read_cb_t orig_cb;
    bool               prev_pressed;
    bool               swallowing;
} pointer_hook_t;

#define MAX_POINTER_HOOKS 4
static pointer_hook_t g_ptr_hooks[MAX_POINTER_HOOKS];
static int g_ptr_hook_count;

static transition_t g_trans;
static home_drag_t g_home_drag;

static lv_point_t g_touch_press_pt;
static bool g_touch_press_valid;

static uint32_t g_frame_count;
static uint32_t g_last_fps_tick;
static int g_last_minute = -1;
static int g_last_year = -1;
static int g_last_otg_count = -1;
static uint32_t g_last_net_audio_check;
static uint32_t g_last_sys_poll;
static bool g_sleep_seq_inited;
static uint32_t g_last_sleep_fired;
static bool g_disconn_seq_inited;
static uint32_t g_last_disconn_seq;
#ifndef HOST_PREVIEW
static bool g_idle_shutdown_armed;
static uint32_t g_idle_shutdown_start;
#endif
static int g_last_wifi_vis = -1;
static int g_last_bt_vis = -1;
static bool g_last_batt_valid;
static bool g_last_batt_present;
static int g_last_batt_pct = -1;
static bool g_last_batt_charging;
static bool g_last_batt_full;
static shelf_battery_state_t g_last_batt_st;

static const char * const k_dock_ids[] = { "music", "settings", "files", "clock" };

static bool is_dock_app_id(const char * id)
{
    if (!id) return false;
    for (size_t i = 0; i < sizeof(k_dock_ids) / sizeof(k_dock_ids[0]); i++) {
        if (strcmp(id, k_dock_ids[i]) == 0) return true;
    }
    return false;
}

static const void * g_font_mmap;
static size_t g_font_mmap_size;

static void update_connectivity_icons(void);
static void refresh_battery_ui(const shelf_battery_state_t * st);

static void start_open(shelf_cell_t * cell, int app_index);
static void start_close_ex(bool swipe_dismiss);
static void show_app_view(int app_index);
static void update_dots(int page);
static void set_next_boot_stock(void);
static void ui_screen_set(bool on);
static void show_toast(const char * text, uint32_t ms);
static void show_volume_hud(int vol_pct, bool muted, int max_cap);
static void close_power_menu_ex(bool immediate);
static void ui_key_event_cb(const shelf_key_event_t * ev, void * user);

static void refresh_launcher_styles(void)
{
    const shelf_palette_t * pal = shelf_theme_active();

    lv_style_set_bg_color(&s_style_home_bg, lv_color_hex(pal->wallpaper_base));

    lv_style_set_bg_color(&s_style_cell_pressed, lv_color_hex(pal->cell_pressed));
    lv_style_set_border_color(&s_style_cell_pressed, lv_color_hex(pal->outline));

    lv_style_set_bg_color(&s_style_cell_drag, lv_color_hex(pal->surface_card));
    lv_style_set_border_color(&s_style_cell_drag, lv_color_hex(pal->primary));

    lv_style_set_text_color(&s_style_cell_label, lv_color_hex(pal->on_surface));

    lv_style_set_bg_color(&s_style_dot_active, lv_color_hex(pal->on_surface));
    lv_style_set_bg_color(&s_style_dot_idle, lv_color_hex(pal->outline));

    lv_style_set_bg_color(&s_style_toast, lv_color_hex(pal->ink_pill));
    lv_style_set_border_color(&s_style_toast, lv_color_hex(pal->outline));
}

static void init_launcher_styles(void)
{
    if (s_launcher_styles_inited) return;
    if (!g_shelf_styles.initialized) shelf_theme_init();

    /* Solid architectural backdrop — zero vertical gradient to avoid RGB565 banding. */
    lv_style_init(&s_style_home_bg);
    lv_style_set_bg_opa(&s_style_home_bg, LV_OPA_COVER);
    lv_style_set_bg_grad_dir(&s_style_home_bg, LV_GRAD_DIR_NONE);
    lv_style_set_border_width(&s_style_home_bg, 0);
    lv_style_set_pad_all(&s_style_home_bg, 0);

    /* Grid/dock cell states. */
    lv_style_init(&s_style_cell_idle);
    lv_style_set_radius(&s_style_cell_idle, 22);
    lv_style_set_bg_opa(&s_style_cell_idle, LV_OPA_TRANSP);
    lv_style_set_border_width(&s_style_cell_idle, 0);

    lv_style_init(&s_style_cell_pressed);
    lv_style_set_bg_opa(&s_style_cell_pressed, 140);
    lv_style_set_radius(&s_style_cell_pressed, 22);
    lv_style_set_border_width(&s_style_cell_pressed, 1);
    lv_style_set_border_opa(&s_style_cell_pressed, 210);

    lv_style_init(&s_style_cell_drag);
    lv_style_set_bg_opa(&s_style_cell_drag, 232);
    lv_style_set_border_width(&s_style_cell_drag, 2);
    lv_style_set_border_opa(&s_style_cell_drag, LV_OPA_COVER);

    lv_style_init(&s_style_cell_label);
    if (SHELF_FONT_BODY) lv_style_set_text_font(&s_style_cell_label, SHELF_FONT_BODY);
    lv_style_set_text_align(&s_style_cell_label, LV_TEXT_ALIGN_CENTER);

    /* Refined page indicator pills. */
    lv_style_init(&s_style_dot_active);
    lv_style_set_bg_opa(&s_style_dot_active, LV_OPA_COVER);
    lv_style_set_radius(&s_style_dot_active, 3);

    lv_style_init(&s_style_dot_idle);
    lv_style_set_bg_opa(&s_style_dot_idle, LV_OPA_COVER);
    lv_style_set_radius(&s_style_dot_idle, 3);

    /* Global high-contrast toast pill. */
    lv_style_init(&s_style_toast);
    lv_style_set_bg_opa(&s_style_toast, 245);
    lv_style_set_radius(&s_style_toast, SHELF_RAD_PILL);
    lv_style_set_border_width(&s_style_toast, 1);
    lv_style_set_border_opa(&s_style_toast, LV_OPA_COVER);
    lv_style_set_pad_hor(&s_style_toast, 22);
    lv_style_set_pad_ver(&s_style_toast, 10);
    lv_style_set_min_width(&s_style_toast, 136);
    lv_style_set_max_width(&s_style_toast, 400);
    lv_style_set_shadow_width(&s_style_toast, 0);

    /* Status bar pill touch buttons. */
    lv_style_init(&s_style_status_hit);
    lv_style_set_bg_opa(&s_style_status_hit, LV_OPA_TRANSP);
    lv_style_set_radius(&s_style_status_hit, 22);

    refresh_launcher_styles();
    s_launcher_styles_inited = true;
}

static void refresh_app_home_bar_style(bool armed)
{
    if (!g_app_home_bar || !lv_obj_is_valid(g_app_home_bar)) return;
    uint32_t col;
    lv_opa_t opa;
    if (armed) {
        col = SHELF_COL_PRIMARY;
        opa = LV_OPA_COVER;
    } else if (g_app_home_dark) {
        col = SHELF_DARK_ON_SURFACE;
        opa = 175;
    } else {
        col = SHELF_COL_HOME_INDICATOR;
        opa = shelf_theme_is_dark() ? 185 : 145;
    }
    lv_obj_set_style_bg_color(g_app_home_bar, lv_color_hex(col), 0);
    lv_obj_set_style_bg_opa(g_app_home_bar, opa, 0);
}

static void refresh_vol_hud_visuals(int vol_pct, bool muted, int max_cap)
{
    if (!g_vol_hud || !lv_obj_is_valid(g_vol_hud)) return;
    const shelf_palette_t * pal = shelf_theme_active();
    bool warn = (vol_pct > 85) || (max_cap >= 50 && max_cap < 100 && vol_pct >= max_cap);
    uint32_t acc = warn ? pal->warning : pal->primary;
    uint32_t icon_col = warn ? pal->warning : (muted ? pal->on_surface_muted : pal->on_surface);

    lv_obj_set_style_border_color(g_vol_hud, lv_color_hex(warn ? pal->warning : pal->outline), 0);

    if (g_vol_hud_icon) {
        shelf_icon_set(g_vol_hud_icon, (muted || vol_pct == 0) ? "volume_off" : "volume_up");
        lv_obj_set_style_image_recolor(g_vol_hud_icon, lv_color_hex(icon_col), 0);
        lv_obj_set_style_image_recolor_opa(g_vol_hud_icon, LV_OPA_COVER, 0);
    }
    if (g_vol_hud_slider) {
        lv_obj_set_style_bg_color(g_vol_hud_slider, lv_color_hex(pal->surface_container), LV_PART_MAIN);
        lv_obj_set_style_border_color(g_vol_hud_slider, lv_color_hex(pal->outline_subtle), LV_PART_MAIN);
        lv_obj_set_style_bg_color(g_vol_hud_slider, lv_color_hex(acc), LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(g_vol_hud_slider, lv_color_hex(pal->surface_card), LV_PART_KNOB);
        lv_obj_set_style_border_color(g_vol_hud_slider, lv_color_hex(acc), LV_PART_KNOB);
        g_vol_hud_syncing = true;
        lv_slider_set_value(g_vol_hud_slider, vol_pct, LV_ANIM_OFF);
        g_vol_hud_syncing = false;
    }
    if (g_vol_hud_cap_tick) {
        if (max_cap >= 50 && max_cap < 100) {
            int tx = VOL_HUD_SLIDER_X + (VOL_HUD_SLIDER_W * max_cap) / 100;
            lv_obj_set_pos(g_vol_hud_cap_tick, tx, (VOL_HUD_H - 14) / 2);
            lv_obj_set_style_bg_color(g_vol_hud_cap_tick, lv_color_hex(pal->warning), 0);
            lv_obj_remove_flag(g_vol_hud_cap_tick, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(g_vol_hud_cap_tick, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (g_vol_hud_label) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d%%", vol_pct);
        lv_label_set_text(g_vol_hud_label, buf);
        lv_obj_set_style_text_color(g_vol_hud_label,
                                    lv_color_hex(warn ? pal->warning : pal->on_surface), 0);
    }
}

static void apply_shell_theme(void * ud)
{
    (void) ud;
    if (!s_launcher_styles_inited) return;
    const shelf_palette_t * pal = shelf_theme_active();
    refresh_launcher_styles();

    if (g_home_bar && lv_obj_is_valid(g_home_bar)) {
        lv_obj_set_style_bg_color(g_home_bar, lv_color_hex(pal->home_indicator), 0);
        lv_obj_set_style_bg_opa(g_home_bar, pal->is_dark ? 140 : 95, 0);
    }
    if (g_time_label && lv_obj_is_valid(g_time_label)) {
        lv_obj_set_style_text_color(g_time_label, lv_color_hex(pal->on_surface), 0);
    }
    if (g_debug_label && lv_obj_is_valid(g_debug_label)) {
        lv_obj_set_style_text_color(g_debug_label, lv_color_hex(pal->on_surface_muted), 0);
    }
    if (g_brand_label && lv_obj_is_valid(g_brand_label)) {
        lv_obj_set_style_text_color(g_brand_label, lv_color_hex(pal->on_surface_muted), 0);
    }
    if (g_power_icon && lv_obj_is_valid(g_power_icon)) {
        lv_obj_set_style_image_recolor(g_power_icon, lv_color_hex(pal->on_surface_variant), 0);
    }
    if (g_batt_shell && lv_obj_is_valid(g_batt_shell)) {
        lv_obj_set_style_border_color(g_batt_shell, lv_color_hex(pal->on_surface), 0);
    }
    if (g_batt_nub && lv_obj_is_valid(g_batt_nub)) {
        lv_obj_set_style_bg_color(g_batt_nub, lv_color_hex(pal->on_surface), 0);
    }
    if (g_batt_bolt && lv_obj_is_valid(g_batt_bolt)) {
        lv_obj_set_style_line_color(g_batt_bolt, lv_color_hex(pal->on_primary), 0);
    }
    if (g_toast_label && lv_obj_is_valid(g_toast_label)) {
        lv_obj_set_style_text_color(g_toast_label, lv_color_hex(pal->on_ink_pill), 0);
    }

    g_last_wifi_vis = -1;
    g_last_bt_vis = -1;
    update_connectivity_icons();

    if (g_last_batt_valid) {
        g_last_batt_valid = false;
        refresh_battery_ui(&g_last_batt_st);
    }

    refresh_vol_hud_visuals(g_vol_hud_val, g_vol_hud_val == 0, g_vol_hud_cap);
    if (g_app_home_bar) refresh_app_home_bar_style(false);

    lv_obj_report_style_change(&s_style_home_bg);
    lv_obj_report_style_change(&s_style_cell_label);
    lv_obj_report_style_change(&s_style_dot_active);
    lv_obj_report_style_change(&s_style_dot_idle);
    lv_obj_report_style_change(&s_style_toast);
    if (g_scr) lv_obj_invalidate(g_scr);
}

static int lerp(int a, int b, int t)
{
    return a + (b - a) * t / 1000;
}

static void log_input_devices(void)
{
    for (int i = 0; i < 8; i++) {
        char path[96];
        snprintf(path, sizeof(path), "/sys/class/input/event%d/device/name", i);
        FILE * f = fopen(path, "r");
        if (!f) continue;
        char name[64] = "";
        if (fgets(name, sizeof(name), f)) {
            char * p = strchr(name, '\n');
            if (p) *p = '\0';
            shelf_log("input event%d = %s", i, name);
        }
        fclose(f);
    }
}

static void init_shared_font_mmap(const char * relative)
{
    if (g_font_mmap) return;
    char path[640];
    shelf_path(path, sizeof(path), relative);
    int fd = open(path, O_RDONLY);
    if (fd < 0) return;
    struct stat st;
    if (fstat(fd, &st) == 0 && st.st_size > 0) {
        void * map = mmap(NULL, (size_t) st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (map != MAP_FAILED) {
            (void) madvise(map, (size_t) st.st_size, MADV_RANDOM);
            g_font_mmap = map;
            g_font_mmap_size = (size_t) st.st_size;
            shelf_log("font: mmap shared %s (%zu KB)", path, g_font_mmap_size / 1024);
        }
    }
    close(fd);
}

static lv_font_t * load_font(const char * relative, int size, size_t cache_cnt)
{
    lv_font_t * f = NULL;
    if (g_font_mmap && g_font_mmap_size > 0) {
        f = lv_tiny_ttf_create_data_ex(g_font_mmap, g_font_mmap_size, size,
                                       LV_FONT_KERNING_NONE, cache_cnt);
    }
    if (!f) {
        char path[640];
        shelf_path(path, sizeof(path), relative);
        char fs[700];
        snprintf(fs, sizeof(fs), "S:%s", path);
        f = lv_tiny_ttf_create_file_ex(fs, size, LV_FONT_KERNING_NONE, cache_cnt);
        if (!f) shelf_log("font load failed: %s (%dpx)", fs, size);
    }
    return f;
}

static lv_obj_t * create_art(lv_obj_t * parent, const shelf_app_t * app, int x, int y)
{
    if (app->icon[0]) {
        lv_obj_t * img = lv_image_create(parent);
        char src[256];
        snprintf(src, sizeof(src), "S:%s", app->icon);
        lv_image_set_src(img, src);
        lv_obj_set_pos(img, x, y);
        lv_obj_set_size(img, ICON_SIZE, ICON_SIZE);
        lv_image_set_inner_align(img, LV_IMAGE_ALIGN_CONTAIN);
        lv_obj_clear_flag(img, LV_OBJ_FLAG_CLICKABLE);
        return img;
    }

    lv_obj_t * tile = shelf_ui_box(parent, x, y, ICON_SIZE, ICON_SIZE);
    lv_obj_set_style_bg_color(tile, lv_color_hex(app->color), 0);
    lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(tile, 22, 0);
    lv_obj_set_style_border_width(tile, 1, 0);
    lv_obj_set_style_border_color(tile, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);
    lv_obj_clear_flag(tile, LV_OBJ_FLAG_CLICKABLE);

    char ch[8];
    shelf_utf8_first_char(app->name, ch, sizeof(ch));
    lv_obj_t * l = shelf_ui_label(tile, ch, SHELF_FONT_TITLE_LG, SHELF_COL_ON_PRIMARY);
    lv_obj_center(l);
    return tile;
}

static lv_obj_t * new_obj(lv_obj_t * parent, int x, int y, int w, int h)
{
    return shelf_ui_box(parent, x, y, w, h);
}

static void cell_event_cb(lv_event_t * e);

static shelf_cell_t * build_cell(lv_obj_t * parent, shelf_cell_t * storage, int app_index,
                                 int page, int slot, int x, int y, int icon_x, int icon_y,
                                 bool show_label)
{
    memset(storage, 0, sizeof(*storage));
    storage->app = app_index;
    storage->page = page;
    storage->slot = slot;
    storage->icon_x = icon_x;
    storage->icon_y = icon_y;

    lv_obj_t * cell = new_obj(parent, x, y, page >= 0 ? CELL_W : DOCK_CELL_W,
                              page >= 0 ? CELL_H : DOCK_CELL_H);
    storage->obj = cell;
    lv_obj_add_flag(cell, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_style(cell, &s_style_cell_idle, 0);
    lv_obj_add_style(cell, &s_style_cell_pressed, LV_STATE_PRESSED);
    shelf_ui_add_tactile(cell, SHELF_TACTILE_ICON_RING);

    const shelf_app_t * app = &g_apps[app_index];
    storage->art = create_art(cell, app, icon_x, icon_y);

    if (show_label) {
        lv_obj_t * label = lv_label_create(cell);
        lv_label_set_text(label, app->name);
        lv_obj_add_style(label, &s_style_cell_label, 0);
        lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
        lv_obj_set_pos(label, 2, LABEL_Y);
        lv_obj_set_width(label, CELL_W - 4);
        storage->label = label;
    }

    static const lv_event_code_t codes[] = {
        LV_EVENT_SHORT_CLICKED, LV_EVENT_LONG_PRESSED,
        LV_EVENT_PRESSING, LV_EVENT_RELEASED, LV_EVENT_PRESS_LOST,
    };
    for (size_t i = 0; i < sizeof(codes) / sizeof(codes[0]); i++)
        lv_obj_add_event_cb(cell, cell_event_cb, codes[i], storage);
    return storage;
}

static bool compute_icon_rect(shelf_cell_t * cell, int * x, int * y)
{
    if (!cell || !cell->obj) {
        *x = (SHELF_W - ICON_SIZE) / 2;
        *y = 340;
        return false;
    }
    lv_area_t a;
    lv_obj_get_coords(cell->obj, &a);
    int ix = a.x1 + cell->icon_x;
    int iy = a.y1 + cell->icon_y;
    *x = ix;
    *y = iy;
    return (ix >= -40 && ix <= SHELF_W - 40 && iy >= 0 && iy <= SHELF_H - 80);
}

/* ---------------------------------------------------------------- transitions */

static void trans_delete(transition_t * tr)
{
    if (tr->art) { lv_obj_delete(tr->art); tr->art = NULL; }
    if (tr->card) { lv_obj_delete(tr->card); tr->card = NULL; }
    if (tr->blocker) { lv_obj_delete(tr->blocker); tr->blocker = NULL; }
}

static void trans_complete_cb(lv_anim_t * a)
{
    transition_t * tr = (transition_t *) a->var;
    if (tr->opening) {
        show_app_view(tr->app_index);
        trans_delete(tr);
        g_busy = false;
    } else {
        shelf_svc_set_back_handler(NULL);
        g_app_home_hit = NULL;
        g_app_home_bar = NULL;
        if (g_app_view) {
            if (g_current_ops && g_current_ops->destroy)
                g_current_ops->destroy();
            g_current_ops = NULL;
            lv_obj_delete(g_app_view);
            g_app_view = NULL;
        }
        trans_delete(tr);
        g_open_app = -1;
        g_open_cell = NULL;
        g_busy = false;
        shelf_notify_ui_set_chrome_visible(true);
#ifdef __GLIBC__
        malloc_trim(0);
#endif
    }
}

static void trans_anim_cb(void * var, int32_t t)
{
    transition_t * tr = (transition_t *) var;
    int x, y, w, h, rad, bg_opa, art_opa;

    if (tr->opening) {
        x = lerp(tr->x0, 0, t);
        y = lerp(tr->y0, 0, t);
        w = lerp(ICON_SIZE, SHELF_W, t);
        h = lerp(ICON_SIZE, SHELF_H, t);
        rad = lerp(22, 0, t);
        bg_opa = t < 220 ? t * 255 / 220 : 255;
        art_opa = t < 360 ? 255 : (t >= 820 ? 0 : 255 * (820 - t) / 460);
    } else if (tr->slide_dismiss) {
        /* Downward slide + fade close for upward home-bar drag or offscreen icons. */
        x = lerp(0, 16, t);
        y = lerp(0, 72, t);
        w = lerp(SHELF_W, SHELF_W - 32, t);
        h = lerp(SHELF_H, SHELF_H - 72, t);
        rad = lerp(0, 24, t);
        bg_opa = (1000 - t) * 255 / 1000;
        art_opa = t < 500 ? (1000 - t * 2) * 180 / 1000 : 0;
    } else {
        x = lerp(0, tr->x0, t);
        y = lerp(0, tr->y0, t);
        w = lerp(SHELF_W, ICON_SIZE, t);
        h = lerp(SHELF_H, ICON_SIZE, t);
        rad = lerp(0, 22, t);
        bg_opa = t > 780 ? (1000 - t) * 255 / 220 : 255;
        art_opa = t < 420 ? 0 : (t >= 880 ? 255 : (t - 420) * 255 / 460);
    }
    if (bg_opa < 0) bg_opa = 0;
    if (bg_opa > 255) bg_opa = 255;
    if (art_opa < 0) art_opa = 0;
    if (art_opa > 255) art_opa = 255;

    lv_obj_set_pos(tr->card, x, y);
    lv_obj_set_size(tr->card, w, h);
    lv_obj_set_style_radius(tr->card, rad, 0);
    lv_obj_set_style_border_width(tr->card, rad > 2 ? 1 : 0, 0);
    lv_obj_set_style_bg_opa(tr->card, (lv_opa_t) bg_opa, 0);
    lv_obj_set_pos(tr->art, (w - ICON_SIZE) / 2, (h - ICON_SIZE) / 2);
    lv_obj_set_style_opa(tr->art, (lv_opa_t) art_opa, 0);
    lv_obj_set_style_image_opa(tr->art, (lv_opa_t) art_opa, 0);
}

static void trans_start(bool opening, bool slide_dismiss, shelf_cell_t * cell,
                        int app_index, int x0, int y0, lv_color_t card_bg)
{
    memset(&g_trans, 0, sizeof(g_trans));
    g_trans.opening = opening;
    g_trans.slide_dismiss = slide_dismiss;
    g_trans.cell = cell;
    g_trans.app_index = app_index;
    g_trans.x0 = x0;
    g_trans.y0 = y0;

    g_busy = true;
    g_trans.blocker = new_obj(lv_layer_top(), 0, 0, SHELF_W, SHELF_H);
    lv_obj_add_flag(g_trans.blocker, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(g_trans.blocker, LV_OPA_TRANSP, 0);

    g_trans.card = new_obj(lv_layer_top(), opening ? x0 : 0, opening ? y0 : 0,
                           opening ? ICON_SIZE : SHELF_W, opening ? ICON_SIZE : SHELF_H);
    lv_obj_clear_flag(g_trans.card, LV_OBJ_FLAG_CLICKABLE);
    const shelf_app_t * app = &g_apps[app_index];
    lv_obj_set_style_bg_color(g_trans.card, card_bg, 0);
    lv_obj_set_style_bg_opa(g_trans.card, opening ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_trans.card, opening ? 22 : 0, 0);
    lv_obj_set_style_clip_corner(g_trans.card, true, 0);
    lv_obj_set_style_border_width(g_trans.card, opening ? 1 : 0, 0);
    lv_obj_set_style_border_color(g_trans.card, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);
    lv_obj_set_style_pad_all(g_trans.card, 0, 0);

    g_trans.art = create_art(g_trans.card, app, 0, 0);
    lv_obj_set_pos(g_trans.art, (lv_obj_get_width(g_trans.card) - ICON_SIZE) / 2,
                   (lv_obj_get_height(g_trans.card) - ICON_SIZE) / 2);
    lv_obj_set_style_opa(g_trans.art, opening ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_image_opa(g_trans.art, opening ? LV_OPA_COVER : LV_OPA_TRANSP, 0);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, &g_trans);
    lv_anim_set_values(&a, 0, 1000);
    lv_anim_set_duration(&a, slide_dismiss ? 190 : SHELF_ANIM_ZOOM_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, trans_anim_cb);
    lv_anim_set_completed_cb(&a, trans_complete_cb);
    lv_anim_start(&a);
}

static void start_open(shelf_cell_t * cell, int app_index)
{
    if (g_busy || app_index < 0 || app_index >= g_app_count) return;
    shelf_log("open app %s (index %d)", g_apps[app_index].id, app_index);
    shelf_notify_ui_set_chrome_visible(false);
    int x0, y0;
    if (!compute_icon_rect(cell, &x0, &y0)) {
        x0 = (SHELF_W - ICON_SIZE) / 2;
        y0 = 340;
    }
    g_open_app = app_index;
    g_open_cell = cell;
    trans_start(true, false, cell, app_index, x0, y0, lv_color_hex(SHELF_COL_CANVAS));
}

static void start_close_ex(bool swipe_dismiss)
{
    if (g_busy || g_open_app < 0) return;
    shelf_svc_set_back_handler(NULL);
    shelf_ime_hide();
    int x0, y0;
    bool on_screen = compute_icon_rect(g_open_cell, &x0, &y0);
    lv_color_t card_bg = g_app_view
        ? lv_obj_get_style_bg_color(g_app_view, 0)
        : lv_color_hex(SHELF_COL_CANVAS);
    if (g_app_view) lv_obj_add_flag(g_app_view, LV_OBJ_FLAG_HIDDEN);
    trans_start(false, swipe_dismiss || !on_screen, g_open_cell, g_open_app, x0, y0, card_bg);
}

static void reset_home_bar_geometry(void)
{
    if (!g_app_home_bar || !lv_obj_is_valid(g_app_home_bar)) return;
    lv_obj_set_pos(g_app_home_bar, (HOME_HIT_W - HOME_BAR_W) / 2, HOME_BAR_Y - SHELF_HOME_HIT_Y);
    lv_obj_set_width(g_app_home_bar, HOME_BAR_W);
    refresh_app_home_bar_style(false);
}

static bool handle_bottom_home_drag(lv_event_code_t code, lv_point_t pt)
{
    if (g_open_app < 0 || g_busy || g_power_modal ||
        shelf_drawer_is_open() || shelf_lockscreen_is_locked()) {
        if (g_home_drag.state == 2) {
            reset_home_bar_geometry();
            if (g_app_home_bar && lv_obj_is_valid(g_app_home_bar))
                lv_obj_set_style_translate_y(g_app_home_bar, 0, 0);
        }
        g_home_drag.state = 0;
        return false;
    }

    if (code == LV_EVENT_PRESSED) {
        if (pt.y >= EDGE_BOTTOM_DRAG_Y) {
            g_home_drag.state = 1;
            g_home_drag.start_pt = pt;
            g_home_drag.last_y = pt.y;
            g_home_drag.last_tick = lv_tick_get();
            g_home_drag.vy = 0;
        } else {
            g_home_drag.state = 0;
        }
        return false;
    }

    if (code == LV_EVENT_PRESSING) {
        if (g_home_drag.state == 0 || g_home_drag.state == 3) return false;
        uint32_t now = lv_tick_get();
        uint32_t dt = now - g_home_drag.last_tick;
        if (dt >= 8) {
            int32_t inst = ((pt.y - g_home_drag.last_y) * 1000) / (int32_t) dt;
            g_home_drag.vy = (g_home_drag.vy + inst) / 2;
            g_home_drag.last_y = pt.y;
            g_home_drag.last_tick = now;
        }
        int32_t dx = pt.x - g_home_drag.start_pt.x;
        int32_t dy = pt.y - g_home_drag.start_pt.y;
        int32_t adx = dx < 0 ? -dx : dx;
        int32_t ady = dy < 0 ? -dy : dy;

        if (g_home_drag.state == 1) {
            if (dy > 12 || (adx > 14 && adx >= ady)) {
                g_home_drag.state = 3;
                return false;
            }
            if (dy <= -12 && ady * 10 > adx * 14) {
                g_home_drag.state = 2;
                if (g_app_home_bar && lv_obj_is_valid(g_app_home_bar))
                    shelf_anim_cancel(g_app_home_bar);
            } else {
                return false;
            }
        }

        /* Subtle upward lift & pill expansion while dragging upward. */
        if (g_app_home_bar && lv_obj_is_valid(g_app_home_bar)) {
            int32_t ty = dy / 4;
            if (ty < -14) ty = -14;
            if (ty > 0) ty = 0;
            lv_obj_set_style_translate_y(g_app_home_bar, ty, 0);

            int32_t grow = (-ty * 22) / 14;
            int32_t w = HOME_BAR_W + grow;
            lv_obj_set_pos(g_app_home_bar, (HOME_HIT_W - w) / 2, HOME_BAR_Y - SHELF_HOME_HIT_Y);
            lv_obj_set_width(g_app_home_bar, w);
            refresh_app_home_bar_style(dy <= HOME_DRAG_COMMIT_DY);
        }
        return true;
    }

    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (g_home_drag.state != 2) {
            g_home_drag.state = 0;
            return false;
        }
        g_home_drag.state = 0;
        int32_t dy = pt.y - g_home_drag.start_pt.y;
        bool commit = (code == LV_EVENT_RELEASED) &&
                      (dy <= HOME_DRAG_COMMIT_DY ||
                       (dy <= HOME_DRAG_FLICK_DY && g_home_drag.vy <= HOME_DRAG_FLICK_VY));

        reset_home_bar_geometry();
        if (commit) {
            /* Dismiss IME FIRST so swiping up never accidentally closes Notes/Settings! */
            if (shelf_ime_is_open()) {
                shelf_ime_hide();
                if (g_app_home_bar && lv_obj_is_valid(g_app_home_bar))
                    shelf_anim_spring_reset(g_app_home_bar, NULL);
            } else if (shelf_svc_dispatch_back()) {
                if (g_app_home_bar && lv_obj_is_valid(g_app_home_bar))
                    shelf_anim_spring_reset(g_app_home_bar, NULL);
            } else {
                if (g_app_home_bar && lv_obj_is_valid(g_app_home_bar))
                    lv_obj_set_style_translate_y(g_app_home_bar, 0, 0);
                start_close_ex(true);
            }
        } else {
            if (g_app_home_bar && lv_obj_is_valid(g_app_home_bar))
                shelf_anim_spring_reset(g_app_home_bar, NULL);
        }
        return true;
    }

    return false;
}

/* Global raw pointer read_cb hook (runs BEFORE any app widget or scroll container).
 * LVGL 9.5 does not dispatch LV_EVENT_PRESSING to indev listeners, so wrapping
 * read_cb guarantees 100% reliable top-edge Control Center pull-down and
 * bottom-edge Home drag across Launcher AND every open App! */
static void pointer_read_wrapper_cb(lv_indev_t * indev, lv_indev_data_t * data)
{
    pointer_hook_t * hook = NULL;
    for (int i = 0; i < g_ptr_hook_count; i++) {
        if (g_ptr_hooks[i].indev == indev) {
            hook = &g_ptr_hooks[i];
            break;
        }
    }
    if (!hook || !hook->orig_cb) return;

    hook->orig_cb(indev, data);

    bool now_pressed = (data->state == LV_INDEV_STATE_PRESSED);
    lv_point_t pt = data->point;
    bool had_pressed = hook->prev_pressed;
    hook->prev_pressed = now_pressed;

    if (!now_pressed && !had_pressed) {
        hook->swallowing = false;
        return;
    }

    lv_event_code_t code;
    if (now_pressed && !had_pressed) {
        code = LV_EVENT_PRESSED;
        g_touch_press_pt = pt;
        g_touch_press_valid = true;
        shelf_power_note_activity();
    } else if (now_pressed) {
        code = LV_EVENT_PRESSING;
    } else {
        code = LV_EVENT_RELEASED;
    }

    /* Do not intercept system edge gestures while screen is off. */
    if (!shelf_power_screen_is_on()) {
        if (hook->swallowing || code == LV_EVENT_RELEASED) {
            shelf_drawer_edge_touch_cb(LV_EVENT_PRESS_LOST, pt);
            handle_bottom_home_drag(LV_EVENT_PRESS_LOST, pt);
            hook->swallowing = false;
        }
        return;
    }

    bool consumed = false;
    if (!g_busy && !g_power_modal && !shelf_lockscreen_is_locked() && !shelf_ime_is_open()) {
        consumed = shelf_drawer_edge_touch_cb(code, pt);
        if (consumed) g_home_drag.state = 0;
    } else if (code == LV_EVENT_RELEASED) {
        shelf_drawer_edge_touch_cb(LV_EVENT_PRESS_LOST, pt);
    }

    if (!consumed) {
        consumed = handle_bottom_home_drag(code, pt);
    }

    if (consumed) {
        if (!hook->swallowing) {
            /* Cancel any underlying app button press or scroll view immediately
             * so headers/back buttons never fire accidental clicks and lists
             * never steal the edge pull! */
            hook->swallowing = true;
            lv_obj_t * act = lv_indev_get_active_obj();
            if (act && lv_obj_is_valid(act))
                lv_obj_clear_state(act, LV_STATE_PRESSED);
            lv_indev_reset(indev, NULL);
        }
        data->state = LV_INDEV_STATE_RELEASED;
        if (code == LV_EVENT_RELEASED) {
            hook->swallowing = false;
        }
    } else if (hook->swallowing) {
        data->state = LV_INDEV_STATE_RELEASED;
        if (code == LV_EVENT_RELEASED) {
            hook->swallowing = false;
        }
    }
}

static void pointer_indev_cb(lv_event_t * e)
{
    lv_indev_t * indev = (lv_indev_t *) lv_event_get_target(e);
    if (!indev) return;
    lv_indev_get_point(indev, &g_touch_press_pt);
    g_touch_press_valid = true;
    shelf_power_note_activity();
}

static void placeholder_back_cb(lv_event_t * e)
{
    (void) e;
    start_close_ex(false);
}

/* Short press: reboot into HiByOS. Long press: power off. Both hand the next
 * boot back to HiByOS first, so the device does not land in Shelf again. */
static void set_next_boot_stock(void)
{
    static const char * paths[] = {
        "/card/.Firmware/boot_target.txt",
        "/boot_target.txt",
    };
    for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); i++) {
        FILE * f = fopen(paths[i], "w");
        if (!f) {
            shelf_log("cannot write %s: %s", paths[i], strerror(errno));
            continue;
        }
        fputs("stock\n", f);
        fflush(f);
        fsync(fileno(f));
        fclose(f);
        shelf_log("next boot target: stock (%s)", paths[i]);
        sync();
        return;
    }
    shelf_log("could not write the next-boot marker");
    sync();
}

static void power_scrim_opa_exec(void * var, int32_t v)
{
    if (v < 0) v = 0;
    if (v > 255) v = 255;
    lv_obj_set_style_bg_opa((lv_obj_t *) var, (lv_opa_t) v, 0);
}

static void power_close_done_cb(lv_anim_t * a)
{
    (void) a;
    if (g_power_modal && lv_obj_is_valid(g_power_modal)) {
        lv_obj_delete(g_power_modal);
    }
    g_power_modal = NULL;
    g_power_card = NULL;
    g_power_closing = false;
}

static void close_power_menu_ex(bool immediate)
{
    if (!g_power_modal) return;
    if (immediate) {
        lv_anim_delete(g_power_modal, NULL);
        if (g_power_card) lv_anim_delete(g_power_card, NULL);
        lv_obj_delete(g_power_modal);
        g_power_modal = NULL;
        g_power_card = NULL;
        g_power_closing = false;
        return;
    }
    if (g_power_closing) return;
    g_power_closing = true;
    lv_obj_clear_flag(g_power_modal, LV_OBJ_FLAG_CLICKABLE);
    if (g_power_card) {
        shelf_anim_move_y(g_power_card, SHELF_H + 16, SHELF_ANIM_TAB_MS, power_close_done_cb);
    }
    lv_anim_delete(g_power_modal, power_scrim_opa_exec);
    lv_opa_t cur = lv_obj_get_style_bg_opa(g_power_modal, 0);
    lv_anim_t sa;
    lv_anim_init(&sa);
    lv_anim_set_var(&sa, g_power_modal);
    lv_anim_set_values(&sa, (int32_t) cur, 0);
    lv_anim_set_duration(&sa, SHELF_ANIM_TAB_MS);
    lv_anim_set_path_cb(&sa, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&sa, power_scrim_opa_exec);
    lv_anim_start(&sa);
}

static void power_menu_cancel_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    close_power_menu_ex(false);
}

static void power_menu_screen_off_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    close_power_menu_ex(true);
    ui_screen_set(false);
}

static void power_menu_stock_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    close_power_menu_ex(true);
    set_next_boot_stock();
#ifndef HOST_PREVIEW
    shelf_log("reboot to HiByOS requested");
    reboot(RB_AUTOBOOT);
#else
    shelf_log("preview: reboot to HiByOS suppressed");
    show_toast("预览模式：已模拟切回原厂", 1800);
#endif
}

static void power_menu_shutdown_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    close_power_menu_ex(true);
    set_next_boot_stock();
#ifndef HOST_PREVIEW
    shelf_log("power off requested");
    shelf_power_shutdown();
#else
    shelf_log("preview: power off suppressed");
    show_toast("预览模式：已模拟关机", 1800);
#endif
}

static void power_menu_card_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
}

static void open_power_menu(void)
{
    if (g_power_modal) return;
    if (shelf_drawer_is_open()) shelf_drawer_close();

    lv_obj_t * scrim = shelf_ui_box(lv_layer_top(), 0, 0, SHELF_W, SHELF_H);
    lv_obj_add_style(scrim, &g_shelf_styles.scrim, 0);
    lv_obj_set_style_bg_opa(scrim, 0, 0);
    lv_obj_add_flag(scrim, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(scrim, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(scrim, power_menu_cancel_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_power_modal = scrim;
    g_power_closing = false;

    /* Floating bottom action sheet (440x364, x=20, to_y=416). */
    lv_obj_t * card = shelf_ui_card_create(scrim, (SHELF_W - POWER_SHEET_W) / 2,
                                           POWER_SHEET_Y, POWER_SHEET_W, POWER_SHEET_H);
    lv_obj_set_style_radius(card, SHELF_RAD_XXL, 0);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(card, power_menu_card_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_power_card = card;

    lv_obj_t * grab = shelf_ui_box(card, (POWER_SHEET_W - 44) / 2, 10, 44, 4);
    lv_obj_set_style_bg_color(grab, lv_color_hex(SHELF_COL_OUTLINE), 0);
    lv_obj_set_style_bg_opa(grab, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(grab, 2, 0);
    lv_obj_clear_flag(grab, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t * tl = shelf_ui_label(card, "电源选项", SHELF_FONT_TITLE_MD, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(tl, 24, 24);
    lv_obj_set_width(tl, POWER_SHEET_W - 48);

    lv_obj_t * sub = shelf_ui_label(card, "请选择电源操作", SHELF_FONT_BODY,
                                    SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_set_pos(sub, 24, 58);
    lv_obj_set_width(sub, POWER_SHEET_W - 48);

    const int bw = POWER_SHEET_W - 48;
    const int bh = 50;
    shelf_ui_button(card, 24, 98, bw, bh, SHELF_BTN_TONAL, "lock", "熄屏",
                    power_menu_screen_off_cb, NULL);
    shelf_ui_button(card, 24, 160, bw, bh, SHELF_BTN_OUTLINED, "refresh", "切回原厂",
                    power_menu_stock_cb, NULL);
    shelf_ui_button(card, 24, 222, bw, bh, SHELF_BTN_DESTRUCTIVE, "power_settings_new", "关机",
                    power_menu_shutdown_cb, NULL);
    shelf_ui_button(card, 24, 286, bw, bh, SHELF_BTN_SECONDARY, NULL, "取消",
                    power_menu_cancel_cb, NULL);

    lv_anim_t sa;
    lv_anim_init(&sa);
    lv_anim_set_var(&sa, scrim);
    lv_anim_set_values(&sa, 0, 145);
    lv_anim_set_duration(&sa, SHELF_ANIM_TAB_MS);
    lv_anim_set_path_cb(&sa, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&sa, power_scrim_opa_exec);
    lv_anim_start(&sa);

    shelf_anim_sheet_enter(card, SHELF_H + 16, POWER_SHEET_Y);
}

static void power_action_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    open_power_menu();
}

static void home_control_center_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_drawer_open();
}

static void screen_catcher_cb(lv_event_t * e)
{
    (void) e;
    if (shelf_keys_is_hold()) return;
    lv_indev_t * indev = lv_indev_active();
    ui_screen_set(true);
    if (indev) lv_indev_wait_release(indev);
}

static void ui_screen_set(bool on)
{
    bool was_on = shelf_power_screen_is_on();
    lv_point_t zero_pt = {0, 0};
    g_home_drag.state = 0;
    shelf_drawer_edge_touch_cb(LV_EVENT_PRESS_LOST, zero_pt);

    if (!on) {
        close_power_menu_ex(true);
        if (was_on && (shelf_lockscreen_enabled_get() || shelf_keys_is_hold()))
            shelf_lockscreen_set_locked(true);
        shelf_lockscreen_show(false);
        if (shelf_drawer_is_open()) shelf_drawer_close();
        if (g_screen_off_catcher) {
            lv_obj_remove_flag(g_screen_off_catcher, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(g_screen_off_catcher);
        }
        shelf_power_screen_set(false);
    } else {
        /* 1. Update UI visibility (show lockscreen, hide off-catcher) FIRST
         *    while backlight is still OFF. */
        if (g_screen_off_catcher) {
            lv_obj_add_flag(g_screen_off_catcher, LV_OBJ_FLAG_HIDDEN);
        }
        shelf_power_note_activity();
        lv_display_trigger_activity(NULL);
#ifndef HOST_PREVIEW
        g_idle_shutdown_armed = false;
#endif
        shelf_lockscreen_show(shelf_lockscreen_is_locked());

        /* 2. Flush BOTH double-buffers cleanly while still dark so no half-black
         *    tiles or stale GRAM can ever appear. */
        lv_obj_invalidate(lv_screen_active());
        lv_obj_invalidate(lv_layer_top());
        lv_refr_now(NULL);
        lv_obj_invalidate(lv_screen_active());
        lv_obj_invalidate(lv_layer_top());
        lv_refr_now(NULL);

        /* 3. Reset LVGL input state cleanly so the first touch after wake is
         *    never swallowed or stuck. */
        lv_indev_reset(NULL, NULL);
        for (int i = 0; i < g_ptr_hook_count; i++) {
            g_ptr_hooks[i].swallowing = false;
        }

        /* 4. ONLY THEN unblank & enable backlight via shelf_power_screen_set(true). */
        shelf_power_screen_set(true);
    }
}

static void toast_hide_done_cb(lv_anim_t * a)
{
    (void) a;
    if (!g_toast_visible && g_toast) {
        lv_obj_add_flag(g_toast, LV_OBJ_FLAG_HIDDEN);
    }
}

static void show_toast(const char * text, uint32_t ms)
{
    if (!g_toast || !g_toast_label) return;
    bool was_visible = g_toast_visible;
    lv_label_set_text(g_toast_label, text ? text : "");
    lv_obj_remove_flag(g_toast, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_toast);
    g_toast_visible = true;
    g_toast_start = lv_tick_get();
    g_toast_ms = ms ? ms : 2000;

    if (!was_visible) {
        lv_obj_set_y(g_toast, 38);
        lv_obj_update_layout(g_toast);
        shelf_anim_move_y(g_toast, 52, SHELF_ANIM_MICRO_MS, NULL);
        shelf_anim_opa(g_toast, LV_OPA_TRANSP, LV_OPA_COVER, SHELF_ANIM_MICRO_MS, NULL);
    } else {
        lv_anim_delete(g_toast, NULL);
        lv_obj_set_y(g_toast, 52);
        lv_obj_set_style_opa(g_toast, LV_OPA_COVER, 0);
    }
}

static void hide_toast_animated(void)
{
    if (!g_toast_visible || !g_toast) return;
    g_toast_visible = false;
    shelf_anim_move_y(g_toast, 40, SHELF_ANIM_MICRO_MS, NULL);
    shelf_anim_opa(g_toast, LV_OPA_COVER, LV_OPA_TRANSP, SHELF_ANIM_MICRO_MS, toast_hide_done_cb);
}

/* ----------------------------------------------------- Unified Global Volume HUD */

static void vol_hud_opa_exec(void * var, int32_t v)
{
    if (v < 0) v = 0;
    if (v > 255) v = 255;
    lv_obj_set_style_opa((lv_obj_t *) var, (lv_opa_t) v, 0);
}

static void vol_hud_hide_done_cb(lv_anim_t * a)
{
    (void) a;
    if (!g_vol_hud_dragging && g_vol_hud && lv_obj_is_valid(g_vol_hud)) {
        g_vol_hud_visible = false;
        lv_obj_add_flag(g_vol_hud, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_opa(g_vol_hud, LV_OPA_COVER, 0);
    }
}

static void vol_hud_schedule_autohide(void)
{
    if (!g_vol_hud) return;
    lv_anim_delete(g_vol_hud, vol_hud_opa_exec);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, g_vol_hud);
    lv_anim_set_values(&a, LV_OPA_COVER, LV_OPA_TRANSP);
    lv_anim_set_delay(&a, VOL_HUD_HOLD_MS);
    lv_anim_set_duration(&a, 180);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, vol_hud_opa_exec);
    lv_anim_set_completed_cb(&a, vol_hud_hide_done_cb);
    lv_anim_start(&a);
}

static void vol_hud_slider_cb(lv_event_t * e)
{
    if (!g_vol_hud_slider) return;
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        g_vol_hud_dragging = true;
        lv_anim_delete(g_vol_hud, NULL);
        lv_obj_set_y(g_vol_hud, VOL_HUD_Y);
        lv_obj_set_style_opa(g_vol_hud, LV_OPA_COVER, 0);
    } else if (code == LV_EVENT_VALUE_CHANGED) {
        if (g_vol_hud_syncing) return;
        int v = (int) lv_slider_get_value(g_vol_hud_slider);
        if (v < 0) v = 0;
        if (g_vol_hud_cap >= 50 && g_vol_hud_cap < 100 && v > g_vol_hud_cap) {
            v = g_vol_hud_cap;
            g_vol_hud_syncing = true;
            lv_slider_set_value(g_vol_hud_slider, v, LV_ANIM_OFF);
            g_vol_hud_syncing = false;
        }
        g_vol_hud_val = v;
        g_vol_hud_last_key_tick = lv_tick_get();
        refresh_vol_hud_visuals(v, v == 0, g_vol_hud_cap);
        shelf_audioc_command("set_volume %d", v);
        shelf_svc_invalidate_states();
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        g_vol_hud_dragging = false;
        vol_hud_schedule_autohide();
    }
}

static void show_volume_hud(int vol_pct, bool muted, int max_cap)
{
    if (!g_vol_hud) return;
    if (vol_pct < 0) vol_pct = 0;
    if (vol_pct > 100) vol_pct = 100;
    if (max_cap < 50 || max_cap > 100) max_cap = 100;

    bool was_visible = g_vol_hud_visible;
    g_vol_hud_val = vol_pct;
    g_vol_hud_cap = max_cap;
    g_vol_hud_visible = true;

    refresh_vol_hud_visuals(vol_pct, muted || vol_pct == 0, max_cap);

    lv_anim_delete(g_vol_hud, NULL);
    lv_obj_remove_flag(g_vol_hud, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_vol_hud);
    lv_obj_set_style_opa(g_vol_hud, LV_OPA_COVER, 0);
    if (!was_visible) {
        lv_obj_set_y(g_vol_hud, VOL_HUD_Y - 12);
        shelf_anim_move_y(g_vol_hud, VOL_HUD_Y, SHELF_ANIM_MICRO_MS, NULL);
    } else {
        lv_obj_set_y(g_vol_hud, VOL_HUD_Y);
    }
    if (!g_vol_hud_dragging) vol_hud_schedule_autohide();
}

static void build_volume_hud(void)
{
    g_vol_hud = new_obj(lv_layer_top(), (SHELF_W - VOL_HUD_W) / 2, VOL_HUD_Y, VOL_HUD_W, VOL_HUD_H);
    lv_obj_add_style(g_vol_hud, &g_shelf_styles.card, 0);
    lv_obj_set_style_radius(g_vol_hud, 27, 0);
    lv_obj_set_style_border_width(g_vol_hud, 1, 0);
    lv_obj_set_style_border_color(g_vol_hud, lv_color_hex(SHELF_COL_OUTLINE), 0);
    lv_obj_add_flag(g_vol_hud, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_vol_hud, LV_OBJ_FLAG_GESTURE_BUBBLE);

    g_vol_hud_icon = shelf_ui_icon(g_vol_hud, "volume_up", 16, (VOL_HUD_H - 22) / 2, 22,
                                   SHELF_COL_ON_SURFACE);
    lv_obj_clear_flag(g_vol_hud_icon, LV_OBJ_FLAG_CLICKABLE);

    g_vol_hud_slider = lv_slider_create(g_vol_hud);
    lv_obj_remove_style_all(g_vol_hud_slider);
    lv_obj_clear_flag(g_vol_hud_slider, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_pos(g_vol_hud_slider, VOL_HUD_SLIDER_X, (VOL_HUD_H - VOL_HUD_SLIDER_H) / 2);
    lv_obj_set_size(g_vol_hud_slider, VOL_HUD_SLIDER_W, VOL_HUD_SLIDER_H);
    lv_obj_set_ext_click_area(g_vol_hud_slider, 14);
    lv_slider_set_range(g_vol_hud_slider, 0, 100);

    lv_obj_set_style_bg_color(g_vol_hud_slider, lv_color_hex(SHELF_COL_SURFACE_CONTAINER), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(g_vol_hud_slider, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(g_vol_hud_slider, VOL_HUD_SLIDER_H / 2, LV_PART_MAIN);
    lv_obj_set_style_border_width(g_vol_hud_slider, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(g_vol_hud_slider, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), LV_PART_MAIN);

    lv_obj_set_style_bg_color(g_vol_hud_slider, lv_color_hex(SHELF_COL_PRIMARY), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(g_vol_hud_slider, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(g_vol_hud_slider, VOL_HUD_SLIDER_H / 2, LV_PART_INDICATOR);

    lv_obj_set_style_bg_color(g_vol_hud_slider, lv_color_hex(SHELF_COL_SURFACE_CARD), LV_PART_KNOB);
    lv_obj_set_style_bg_opa(g_vol_hud_slider, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_radius(g_vol_hud_slider, SHELF_RAD_PILL, LV_PART_KNOB);
    lv_obj_set_style_border_width(g_vol_hud_slider, 2, LV_PART_KNOB);
    lv_obj_set_style_border_color(g_vol_hud_slider, lv_color_hex(SHELF_COL_PRIMARY), LV_PART_KNOB);
    lv_obj_set_style_pad_all(g_vol_hud_slider, 0, LV_PART_KNOB);

    lv_obj_add_event_cb(g_vol_hud_slider, vol_hud_slider_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_vol_hud_slider, vol_hud_slider_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(g_vol_hud_slider, vol_hud_slider_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(g_vol_hud_slider, vol_hud_slider_cb, LV_EVENT_PRESS_LOST, NULL);

    g_vol_hud_cap_tick = new_obj(g_vol_hud, VOL_HUD_SLIDER_X, (VOL_HUD_H - 14) / 2, 2, 14);
    lv_obj_set_style_bg_color(g_vol_hud_cap_tick, lv_color_hex(SHELF_COL_WARNING), 0);
    lv_obj_set_style_bg_opa(g_vol_hud_cap_tick, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_vol_hud_cap_tick, 1, 0);
    lv_obj_clear_flag(g_vol_hud_cap_tick, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(g_vol_hud_cap_tick, LV_OBJ_FLAG_HIDDEN);

    g_vol_hud_label = shelf_ui_label(g_vol_hud, "60%", SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
    lv_obj_set_style_text_align(g_vol_hud_label, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(g_vol_hud_label, 250, (VOL_HUD_H - 18) / 2);
    lv_obj_set_width(g_vol_hud_label, 48);
    lv_obj_clear_flag(g_vol_hud_label, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_add_flag(g_vol_hud, LV_OBJ_FLAG_HIDDEN);
    g_vol_hud_visible = false;
}

static void run_target_action(int action)
{
    shelf_bt_state_t st;
    shelf_bt_get_state(&st);
    if (st.dac_mode) return;
    if (action == 0) shelf_audio_command("toggle");
    else if (action == 1) shelf_audio_command("next");
    else if (action == 2) shelf_audio_command("prev");
    else return;
    shelf_svc_invalidate_states();
}

static void ui_key_event_cb(const shelf_key_event_t * ev, void * user)
{
    (void) user;
    if (!ev) return;

    bool screen_on = shelf_power_screen_is_on();

    /* Bluetooth AVRCP remote transport keys execute silently in any screen state. */
    if (ev->avrcp) {
        if (ev->action == SHELF_ACT_PLAY_PAUSE ||
            ev->action == SHELF_ACT_NEXT ||
            ev->action == SHELF_ACT_PREV) {
            int mapped = ev->action == SHELF_ACT_PLAY_PAUSE ? 0 :
                         ev->action == SHELF_ACT_NEXT ? 1 : 2;
            shelf_bt_post_avrcp_action(mapped);
            shelf_power_note_activity();
#ifndef HOST_PREVIEW
            g_idle_shutdown_armed = false;
#endif
        }
        return;
    }

    if (ev->action == SHELF_ACT_KEY_LOCK) {
        bool locked = shelf_keys_toggle_hold();
        shelf_lockscreen_update(NULL);
        if (screen_on) {
            shelf_power_note_activity();
            lv_display_trigger_activity(NULL);
            show_toast(locked ? "按键已锁定 (HOLD)" : "按键锁定已解除", 1600);
        }
        return;
    }

    if (!screen_on) {
        if (ev->action == SHELF_ACT_POWER_OFF) {
            shelf_log("keys: power off requested");
            set_next_boot_stock();
            shelf_power_shutdown();
            return;
        }
        if (ev->action == SHELF_ACT_SCREEN_TOGGLE || ev->key == SHELF_KEY_POWER) {
            ui_screen_set(true);
            return;
        }
        if (!shelf_keys_action_allowed_screen_off(ev->action)) {
            if (!shelf_keys_is_hold())
                ui_screen_set(true);
            return;
        }
        shelf_power_note_activity();
#ifndef HOST_PREVIEW
        g_idle_shutdown_armed = false;
#endif
    } else {
        shelf_power_note_activity();
        lv_display_trigger_activity(NULL);
        if (shelf_keys_is_hold() &&
            ev->action != SHELF_ACT_SCREEN_TOGGLE &&
            ev->action != SHELF_ACT_POWER_OFF) {
            show_toast("按键已锁定 (HOLD)", 1400);
            return;
        }
    }

    switch (ev->action) {
    case SHELF_ACT_PLAY_PAUSE:
    case SHELF_ACT_NEXT:
    case SHELF_ACT_PREV: {
        shelf_bt_state_t st;
        shelf_bt_get_state(&st);
        if (st.dac_mode) {
            int dir = ev->action == SHELF_ACT_PLAY_PAUSE ? 0 :
                      ev->action == SHELF_ACT_NEXT ? 1 : -1;
            shelf_bt_dac_control(dir);
            break;
        }
        if (ev->action == SHELF_ACT_PLAY_PAUSE) shelf_audio_command("toggle");
        else if (ev->action == SHELF_ACT_NEXT) shelf_audio_command("next");
        else shelf_audio_command("prev");
        shelf_svc_invalidate_states();
        break;
    }
    case SHELF_ACT_VOL_UP:
    case SHELF_ACT_VOL_DOWN: {
        shelf_audioc_state_t st;
        memset(&st, 0, sizeof(st));
        int cur = 60;
        int cap = 100;
        if (shelf_svc_audio_state(&st, false)) {
            if (st.volume >= 0 && st.volume <= 100) cur = st.volume;
            if (st.max_volume >= 50 && st.max_volume <= 100) cap = st.max_volume;
        }
        if (g_vol_hud_visible && lv_tick_elaps(g_vol_hud_last_key_tick) < 400) {
            cur = g_vol_hud_val;
        }
        int step = ev->hold ? (ev->repeat > 0 ? ev->repeat * 2 : 2) : 5;
        int nv = cur + (ev->action == SHELF_ACT_VOL_UP ? step : -step);
        if (nv < 0) nv = 0;
        if (nv > cap) nv = cap;
        g_vol_hud_last_key_tick = lv_tick_get();
        shelf_audioc_command("set_volume %d", nv);
        shelf_svc_invalidate_states();
        if (screen_on) {
            shelf_svc_volume_hud(nv, nv == 0, cap);
        }
        break;
    }
    case SHELF_ACT_SCREEN_TOGGLE:
        ui_screen_set(!shelf_power_screen_is_on());
        break;
    case SHELF_ACT_POWER_OFF:
        shelf_log("keys: power off requested");
        set_next_boot_stock();
        shelf_power_shutdown();
        break;
    case SHELF_ACT_SEEK_FWD:
    case SHELF_ACT_SEEK_BACK: {
        int steps = ev->repeat > 0 ? ev->repeat : 1;
        int delta = 3000 * steps * (ev->action == SHELF_ACT_SEEK_FWD ? 1 : -1);
        shelf_audio_command("seek_rel %d", delta);
        if (screen_on)
            show_toast(ev->action == SHELF_ACT_SEEK_FWD ? "快进" : "快退", 900);
        break;
    }
    default:
        break;
    }
}

static void keys_timer_cb(lv_timer_t * timer)
{
    (void) timer;
    shelf_keys_poll(lv_tick_get(), ui_key_event_cb, NULL);
    int action;
    while (shelf_bt_take_avrcp_action(&action)) run_target_action(action);
}

static void build_battery_widget(void)
{
    /* Home status bar only (x=268..350, clear of WiFi/BT at 196..260 and bell at 362..406). */
    g_batt_group = new_obj(g_scr, 268, 10, 82, 24);
    lv_obj_clear_flag(g_batt_group, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(g_batt_group, LV_OBJ_FLAG_HIDDEN);

    g_batt_shell = new_obj(g_batt_group, 0, 4, 32, 16);
    lv_obj_clear_flag(g_batt_shell, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_border_width(g_batt_shell, 2, 0);
    lv_obj_set_style_border_color(g_batt_shell, lv_color_hex(SHELF_COL_ON_SURFACE), 0);
    lv_obj_set_style_border_opa(g_batt_shell, 215, 0);
    lv_obj_set_style_radius(g_batt_shell, 5, 0);
    lv_obj_set_style_bg_opa(g_batt_shell, LV_OPA_TRANSP, 0);

    g_batt_nub = new_obj(g_batt_group, 33, 9, 3, 6);
    lv_obj_clear_flag(g_batt_nub, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_batt_nub, lv_color_hex(SHELF_COL_ON_SURFACE), 0);
    lv_obj_set_style_bg_opa(g_batt_nub, 215, 0);
    lv_obj_set_style_radius(g_batt_nub, 1, 0);

    g_batt_fill = new_obj(g_batt_shell, 2, 2, 2, 8);
    lv_obj_clear_flag(g_batt_fill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(g_batt_fill, 2, 0);
    lv_obj_set_style_bg_color(g_batt_fill, lv_color_hex(SHELF_COL_ON_SURFACE), 0);
    lv_obj_set_style_bg_opa(g_batt_fill, LV_OPA_COVER, 0);

    g_batt_bolt = lv_line_create(g_batt_shell);
    lv_line_set_points(g_batt_bolt, g_batt_bolt_pts, 6);
    lv_obj_set_pos(g_batt_bolt, 0, 0);
    lv_obj_set_size(g_batt_bolt, 28, 12);
    lv_obj_clear_flag(g_batt_bolt, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_line_width(g_batt_bolt, 2, 0);
    lv_obj_set_style_line_color(g_batt_bolt, lv_color_hex(SHELF_COL_ON_PRIMARY), 0);
    lv_obj_set_style_line_rounded(g_batt_bolt, true, 0);
    lv_obj_add_flag(g_batt_bolt, LV_OBJ_FLAG_HIDDEN);

    g_batt_label = shelf_ui_label(g_batt_group, "", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(g_batt_label, 38, 4);
    lv_obj_set_width(g_batt_label, 44);
}

static void refresh_battery_ui(const shelf_battery_state_t * st)
{
    if (!g_batt_group) return;
    if (st) g_last_batt_st = *st;
    bool present = st && st->present && st->percent >= 0;
    int pct = present ? st->percent : -1;
    if (pct > 100) pct = 100;
    bool charging = present && st->charging;
    bool full = present && st->full;

    if (g_last_batt_valid &&
        g_last_batt_present == present &&
        g_last_batt_pct == pct &&
        g_last_batt_charging == charging &&
        g_last_batt_full == full) {
        return;
    }
    g_last_batt_valid = true;
    g_last_batt_present = present;
    g_last_batt_pct = pct;
    g_last_batt_charging = charging;
    g_last_batt_full = full;

    if (!present) {
        lv_obj_add_flag(g_batt_group, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_remove_flag(g_batt_group, LV_OBJ_FLAG_HIDDEN);
    int w = pct * 24 / 100;
    if (pct > 0 && w < 2) w = 2;
    if (w > 24) w = 24;
    lv_obj_set_width(g_batt_fill, w);

    uint32_t col = (charging || full) ? SHELF_COL_SUCCESS :
                   pct < 10 ? SHELF_COL_ERROR : SHELF_COL_ON_SURFACE;
    lv_obj_set_style_bg_color(g_batt_fill, lv_color_hex(col), 0);
    lv_obj_set_style_text_color(g_batt_label, lv_color_hex(col), 0);

    if (g_batt_bolt) {
        if (charging && !full) {
            lv_obj_remove_flag(g_batt_bolt, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(g_batt_bolt);
        } else {
            lv_obj_add_flag(g_batt_bolt, LV_OBJ_FLAG_HIDDEN);
        }
    }

    char buf[32];
    if (full) snprintf(buf, sizeof(buf), "100%%");
    else snprintf(buf, sizeof(buf), "%d%%", pct);
    lv_label_set_text(g_batt_label, buf);
}

static void build_global_status(void)
{
    build_battery_widget();

    g_toast = new_obj(lv_layer_top(), 0, 52, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_add_style(g_toast, &s_style_toast, 0);
    lv_obj_align(g_toast, LV_ALIGN_TOP_MID, 0, 52);
    lv_obj_clear_flag(g_toast, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(g_toast, LV_OBJ_FLAG_HIDDEN);

    g_toast_label = shelf_ui_label(g_toast, "", SHELF_FONT_BODY, SHELF_COL_ON_INK_PILL);
    lv_obj_set_style_text_align(g_toast_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(g_toast_label);

    build_volume_hud();

    g_screen_off_catcher = new_obj(lv_layer_top(), 0, 0, SHELF_W, SHELF_H);
    lv_obj_add_flag(g_screen_off_catcher, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_screen_off_catcher, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(g_screen_off_catcher, screen_catcher_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_flag(g_screen_off_catcher, LV_OBJ_FLAG_HIDDEN);
}

static void show_app_view(int app_index)
{
    shelf_svc_set_back_handler(NULL);
    g_app_home_hit = NULL;
    g_app_home_bar = NULL;
    if (g_current_ops && g_current_ops->destroy)
        g_current_ops->destroy();
    g_current_ops = NULL;
    if (g_app_view) {
        lv_obj_delete(g_app_view);
        g_app_view = NULL;
    }
    const shelf_app_t * app = &g_apps[app_index];

    g_app_view = new_obj(g_scr, 0, 0, SHELF_W, SHELF_H);
    shelf_ui_apply_page(g_app_view, false);
    lv_obj_add_flag(g_app_view, LV_OBJ_FLAG_CLICKABLE);

    const shelf_app_ops_t * ops = shelf_app_ops_find(app->id);
    if (ops) {
        g_current_ops = ops;
        ops->create(g_app_view, app);
    } else {
        shelf_ui_header_sub(g_app_view, app->name, "Shelf 演示应用", placeholder_back_cb, NULL);

        lv_obj_t * id_card = shelf_ui_card_group(g_app_view, 132, 112);
        create_art(id_card, app, 16, 16);

        lv_obj_t * name_lbl = shelf_ui_label(id_card, app->name,
                                             SHELF_FONT_TITLE_MD, SHELF_COL_ON_SURFACE);
        lv_obj_set_pos(name_lbl, 112, 26);
        lv_obj_set_width(name_lbl, SHELF_CONTENT_W - 128);
        lv_label_set_long_mode(name_lbl, LV_LABEL_LONG_DOT);

        char meta[96];
        if (app->version[0]) {
            snprintf(meta, sizeof(meta), "%s · v%s", app->id, app->version);
        } else {
            snprintf(meta, sizeof(meta), "ID: %s", app->id);
        }
        lv_obj_t * meta_lbl = shelf_ui_label(id_card, meta,
                                             SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_VARIANT);
        lv_obj_set_pos(meta_lbl, 112, 62);
        lv_obj_set_width(meta_lbl, SHELF_CONTENT_W - 128);
        lv_label_set_long_mode(meta_lbl, LV_LABEL_LONG_DOT);

        shelf_ui_empty_state(g_app_view, 292, "info", "演示页面待接入",
                             "当前应用尚未实现原生界面，从底部上滑或点击左上角返回桌面");
    }

    /* Visual bottom Home Indicator (y=756..800). Zero-misoperation: NEVER closes
     * on single tap; intentional upward drag from y>=770 is tracked globally by
     * pointer_indev_cb -> handle_bottom_home_drag(). */
    g_app_home_hit = new_obj(g_app_view, (SHELF_W - HOME_HIT_W) / 2,
                             SHELF_HOME_HIT_Y, HOME_HIT_W, SHELF_H - SHELF_HOME_HIT_Y);
    lv_obj_clear_flag(g_app_home_hit, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);

    lv_color_t bg = lv_obj_get_style_bg_color(g_app_view, 0);
    g_app_home_dark = (lv_color_luminance(bg) < 128) && !shelf_theme_is_dark();

    g_app_home_bar = new_obj(g_app_home_hit, (HOME_HIT_W - HOME_BAR_W) / 2,
                             HOME_BAR_Y - SHELF_HOME_HIT_Y, HOME_BAR_W, HOME_BAR_H);
    lv_obj_clear_flag(g_app_home_bar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(g_app_home_bar, 3, 0);
    refresh_app_home_bar_style(false);
}

/* ---------------------------------------------------------------- drag / reorder */

static void drag_start(shelf_cell_t * cell)
{
    if (!cell || cell->page < 0) return;
    lv_indev_t * indev = lv_indev_active();
    if (!indev) return;
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    lv_area_t ca, pa;
    lv_obj_get_coords(cell->obj, &ca);
    lv_obj_get_coords(g_tiles[cell->page], &pa);
    cell->grab.x = p.x - ca.x1;
    cell->grab.y = p.y - ca.y1;
    cell->page_px = pa.x1;
    cell->page_py = pa.y1;
    cell->moved = false;
    g_drag_cell = cell;
    g_dragging = true;
    g_suppress_click_until = lv_tick_get() + 600;
    shelf_log("drag start %s (page %d slot %d)", g_apps[cell->app].id, cell->page, cell->slot);
    lv_obj_clear_flag(g_tileview, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_style(cell->obj, &s_style_cell_drag, 0);
    lv_obj_move_foreground(cell->obj);
}

static void drag_move(shelf_cell_t * cell)
{
    lv_indev_t * indev = lv_indev_active();
    if (!indev) return;
    lv_point_t p;
    lv_indev_get_point(indev, &p);
    int nx = p.x - cell->grab.x - cell->page_px;
    int ny = p.y - cell->grab.y - cell->page_py;
    int old_x = lv_obj_get_x(cell->obj);
    int old_y = lv_obj_get_y(cell->obj);
    if (abs(nx - old_x) > 4 || abs(ny - old_y) > 4) cell->moved = true;
    lv_obj_set_pos(cell->obj, nx, ny);
}

/* Zero-heap cell animation using shared lv_obj_set_x/y animators. */
static void animate_cell_pos(lv_obj_t * obj, int to_x, int to_y)
{
    if (!obj) return;
    shelf_anim_move_x(obj, to_x, 180, NULL);
    shelf_anim_move_y(obj, to_y, 180, NULL);
}

static void reorder_page(int page, int old_slot, int new_slot)
{
    int count = g_page_count_cells[page];
    if (count <= 0 || old_slot < 0 || old_slot >= count) return;
    if (new_slot < 0) new_slot = 0;
    if (new_slot >= count) new_slot = count - 1;
    if (new_slot == old_slot) return;

    shelf_cell_t * oldcells[SHELF_PAGE_SIZE];
    shelf_cell_t * newcells[SHELF_PAGE_SIZE];
    for (int i = 0; i < count; i++) oldcells[i] = g_page_cells[page][i];
    shelf_cell_t * dragged = oldcells[old_slot];

    int k = 0;
    for (int i = 0; i < count; i++) {
        if (i == old_slot) continue;
        if (k == new_slot) newcells[k++] = dragged;
        newcells[k++] = oldcells[i];
    }
    if (k == new_slot) newcells[k++] = dragged;
    if (k != count) return;

    for (int i = 0; i < count; i++) {
        newcells[i]->slot = i;
        g_page_cells[page][i] = newcells[i];
        int col = i % SHELF_GRID_COLS;
        int row = i / SHELF_GRID_COLS;
        animate_cell_pos(newcells[i]->obj, GRID_X + col * CELL_W, GRID_Y + row * ROW_PITCH);
    }
    shelf_log("reordered page %d: slot %d -> %d", page, old_slot, new_slot);
}

static void drag_end(shelf_cell_t * cell, bool dropped)
{
    if (!g_dragging || cell != g_drag_cell) return;

    int page = cell->page;
    int count = g_page_count_cells[page];
    int target = cell->slot;
    lv_indev_t * indev = lv_indev_active();
    lv_point_t p = {0, 0};
    if (indev) lv_indev_get_point(indev, &p);

    if (dropped && indev) {
        int col = (p.x - cell->page_px - GRID_X) / CELL_W;
        int row = (p.y - cell->page_py - GRID_Y) / ROW_PITCH;
        if (col < 0) col = 0;
        if (col >= SHELF_GRID_COLS) col = SHELF_GRID_COLS - 1;
        if (row < 0) row = 0;
        if (row >= SHELF_GRID_ROWS) row = SHELF_GRID_ROWS - 1;
        target = row * SHELF_GRID_COLS + col;
        if (target >= count) target = count - 1;
    }

    shelf_log("drag end %s: slot %d -> %d (%s)", g_apps[cell->app].id, cell->slot, target,
              dropped ? "drop" : "cancel");
    g_dragging = false;
    g_drag_cell = NULL;
    g_suppress_click_until = lv_tick_get() + 450;
    lv_obj_remove_style(cell->obj, &s_style_cell_drag, 0);
    if (g_page_count > 1) lv_obj_add_flag(g_tileview, LV_OBJ_FLAG_SCROLLABLE);

    if (dropped && target != cell->slot) {
        reorder_page(page, cell->slot, target);
    } else {
        int col = cell->slot % SHELF_GRID_COLS;
        int row = cell->slot / SHELF_GRID_COLS;
        animate_cell_pos(cell->obj, GRID_X + col * CELL_W, GRID_Y + row * ROW_PITCH);
    }
}

static void cell_event_cb(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);
    shelf_cell_t * cell = (shelf_cell_t *) lv_event_get_user_data(e);
    if (!cell) return;

    if (code == LV_EVENT_SHORT_CLICKED) {
        if (g_busy || g_dragging) return;
        if ((int32_t) (lv_tick_get() - g_suppress_click_until) < 0) return;
        if (cell->app >= 0 && cell->app < g_app_count) start_open(cell, cell->app);
    } else if (code == LV_EVENT_LONG_PRESSED) {
        if (g_busy || g_dragging) return;
        if (cell->page >= 0) drag_start(cell);
    } else if (code == LV_EVENT_PRESSING) {
        if (g_dragging && g_drag_cell == cell) drag_move(cell);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (g_dragging && g_drag_cell == cell) drag_end(cell, code == LV_EVENT_RELEASED);
    }
}

static void update_dots(int page)
{
    if (g_page_count <= 1) return;
    const int active_w = 18;
    const int idle_w = 6;
    const int gap = 8;
    int total = active_w + (g_page_count - 1) * idle_w + (g_page_count - 1) * gap;
    int cx = (SHELF_W - total) / 2;

    for (int i = 0; i < g_page_count && i < SHELF_MAX_PAGES; i++) {
        if (!g_dots[i]) continue;
        bool act = (i == page);
        int w = act ? active_w : idle_w;
        lv_obj_remove_style(g_dots[i], &s_style_dot_active, 0);
        lv_obj_remove_style(g_dots[i], &s_style_dot_idle, 0);
        lv_obj_add_style(g_dots[i], act ? &s_style_dot_active : &s_style_dot_idle, 0);
        lv_obj_set_pos(g_dots[i], cx, DOTS_Y);
        lv_obj_set_size(g_dots[i], w, 6);
        cx += w + gap;
    }
}

static void build_dots(void)
{
    memset(g_dots, 0, sizeof(g_dots));
    if (g_page_count <= 1) return;
    for (int i = 0; i < g_page_count && i < SHELF_MAX_PAGES; i++) {
        lv_obj_t * d = new_obj(g_scr, 0, DOTS_Y, 6, 6);
        lv_obj_clear_flag(d, LV_OBJ_FLAG_CLICKABLE);
        g_dots[i] = d;
    }
    update_dots(0);
}

static void build_dock(void)
{
    g_dock = new_obj(g_scr, DOCK_X, DOCK_Y, DOCK_W, DOCK_H);
    lv_obj_add_style(g_dock, &g_shelf_styles.card, 0);
    lv_obj_set_style_radius(g_dock, SHELF_RAD_XXL, 0);
    lv_obj_clear_flag(g_dock, LV_OBJ_FLAG_CLICKABLE);

    g_dock_count = 0;
    for (size_t i = 0; i < sizeof(k_dock_ids) / sizeof(k_dock_ids[0]); i++) {
        int idx = shelf_app_find(k_dock_ids[i]);
        if (idx < 0) continue;
        int slot = g_dock_count++;
        build_cell(g_dock, &g_dock_cells[slot], idx, -1, slot,
                   DOCK_PAD_X + slot * DOCK_CELL_W, 8,
                   (DOCK_CELL_W - ICON_SIZE) / 2, (DOCK_CELL_H - ICON_SIZE) / 2, false);
    }
}

static void update_clock(void)
{
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    if (tm.tm_year != g_last_year || tm.tm_min != g_last_minute) {
        g_last_year = tm.tm_year;
        g_last_minute = tm.tm_min;
        char buf[16];
        if (tm.tm_year + 1900 < 2020)
            snprintf(buf, sizeof(buf), "--:--");
        else
            snprintf(buf, sizeof(buf), "%02d:%02d", tm.tm_hour, tm.tm_min);
        if (g_time_label) lv_label_set_text(g_time_label, buf);
    }
}

static void ui_timer_cb(lv_timer_t * t)
{
    (void) t;
    update_clock();
    shelf_power_poll();
    shelf_bt_poll();
    shelf_otg_state_t ost;
    shelf_otg_get_state(&ost);
    if (g_last_otg_count < 0) g_last_otg_count = ost.count;
    else if (ost.count != g_last_otg_count) {
        int prev_count = g_last_otg_count;
        g_last_otg_count = ost.count;
        show_toast(ost.count > prev_count ? "USB 存储已挂载" : "USB 存储已移除", 2200);
    }
    shelf_battery_state_t bst;
    shelf_battery_event_t bev;
    bool bchanged = shelf_battery_poll(&bst, &bev);
    if (bchanged) {
        refresh_battery_ui(&bst);
        if (bev == SHELF_BATTERY_EVENT_PLUGGED) show_toast("正在充电", 2200);
        else if (bev == SHELF_BATTERY_EVENT_FULL) show_toast(bst.percent < 0 ? "已充满" : "已充满 100%", 2200);
        else if (bev == SHELF_BATTERY_EVENT_UNPLUGGED) show_toast("已断开电源", 2200);
    }
    shelf_lockscreen_update(&bst);
    if (g_toast_visible && lv_tick_elaps(g_toast_start) >= g_toast_ms) {
        hide_toast_animated();
    }
    int alarm_h = 0, alarm_m = 0;
    if (shelf_clock_alarm_due(&alarm_h, &alarm_m)) {
        if (!shelf_power_screen_is_on()) ui_screen_set(true);
        char mbuf[32];
        snprintf(mbuf, sizeof(mbuf), "闹钟 %02d:%02d", alarm_h, alarm_m);
        show_toast(mbuf, 5000);
        shelf_log("alarm: %02d:%02d", alarm_h, alarm_m);
    }
    shelf_svc_run_bg_ticks();

    if (g_debug_label) {
        uint32_t now = lv_tick_get();
        if (now - g_last_fps_tick >= 1000) {
            uint32_t elapsed = now - g_last_fps_tick;
            int fps = elapsed ? (int) (((uint64_t) g_frame_count * 1000u) / elapsed) : 0;
            g_frame_count = 0;
            g_last_fps_tick = now;

            int mem_mb = 0;
            FILE * f = fopen("/proc/self/statm", "r");
            if (f) {
                unsigned long size = 0, resident = 0;
                if (fscanf(f, "%lu %lu", &size, &resident) == 2) {
                    long ps = sysconf(_SC_PAGESIZE);
                    if (ps > 0) mem_mb = (int) (resident * (unsigned long) ps / 1048576ul);
                }
                fclose(f);
            }
            char buf[40];
            snprintf(buf, sizeof(buf), "%dfps %dM", fps, mem_mb);
            lv_label_set_text(g_debug_label, buf);
            shelf_log("perf fps=%d rss=%dMB", fps, mem_mb);
        }
    }

    if (g_tileview) {
        lv_obj_t * active = lv_tileview_get_tile_active(g_tileview);
        int page = 0;
        for (int i = 0; i < g_page_count; i++) {
            if (g_tiles[i] == active) { page = i; break; }
        }
        if (page != g_active_page) {
            g_active_page = page;
            update_dots(page);
        }
    }
    shelf_notify_ui_update();
    shelf_drawer_update();
    if (!g_busy && g_app_view && g_current_ops && g_current_ops->tick)
        g_current_ops->tick();

    uint32_t now = lv_tick_get();

#ifndef HOST_PREVIEW
    /* Auto screen-off policy (disabled in HOST_PREVIEW so renders never blank). */
    if (shelf_power_screen_is_on()) {
        int off_sec = shelf_power_auto_screen_off_get();
        if (off_sec > 0) {
            uint32_t lv_idle = lv_display_get_inactive_time(NULL) / 1000u;
            uint32_t key_idle = shelf_power_idle_sec();
            uint32_t idle_sec = lv_idle < key_idle ? lv_idle : key_idle;
            if (idle_sec >= (uint32_t) off_sec) {
                shelf_log("power: auto screen off after %us", (unsigned) idle_sec);
                ui_screen_set(false);
            }
        }
    }
#endif

    if (now - g_last_sys_poll >= 1000) {
        g_last_sys_poll = now;

        shelf_audio_state_t mst;
        memset(&mst, 0, sizeof(mst));
        bool have_mst = shelf_svc_music_state(&mst, false);
        if (have_mst) {
            if (!g_sleep_seq_inited) {
                g_sleep_seq_inited = true;
                g_last_sleep_fired = mst.sleep_fired;
            } else if (mst.sleep_fired != g_last_sleep_fired) {
                g_last_sleep_fired = mst.sleep_fired;
                if (mst.sleep_shutdown) {
                    shelf_log("sleep timer: shutdown triggered");
#ifndef HOST_PREVIEW
                    set_next_boot_stock();
                    shelf_power_shutdown();
#else
                    show_toast("睡眠定时已触发（预览模式）", 2400);
#endif
                } else {
                    shelf_log("sleep timer: paused playback");
                    if (shelf_power_screen_is_on())
                        show_toast("睡眠定时已暂停播放", 2600);
                }
            }
        }

        shelf_audioc_state_t ast;
        memset(&ast, 0, sizeof(ast));
        bool have_ast = shelf_svc_audio_state(&ast, false);
        if (have_ast) {
            if (!g_disconn_seq_inited) {
                g_disconn_seq_inited = true;
                g_last_disconn_seq = ast.disconnect_seq;
            } else if (ast.disconnect_seq != g_last_disconn_seq) {
                g_last_disconn_seq = ast.disconnect_seq;
                const char * msg;
                if (strcmp(ast.disconnect_reason, "headphone") == 0) {
                    msg = ast.auto_pause_disconnect ? "耳机已拔出，已暂停播放" : "耳机已拔出";
                } else if (strcmp(ast.disconnect_reason, "usb_dac") == 0) {
                    msg = ast.auto_pause_disconnect ? "USB DAC 已断开，已暂停播放" : "USB DAC 已断开";
                } else if (strcmp(ast.disconnect_reason, "bluetooth") == 0) {
                    msg = ast.auto_pause_disconnect ? "蓝牙已断开，已暂停播放" : "蓝牙已断开";
                } else {
                    msg = ast.auto_pause_disconnect ? "音频输出已断开，已暂停播放" : "音频输出已断开";
                }
                shelf_log("audio: disconnect reason=%s seq=%u",
                          ast.disconnect_reason, (unsigned) ast.disconnect_seq);
                if (shelf_power_screen_is_on())
                    show_toast(msg, 2600);
            }
        }

        shelf_bt_state_t bst_bt;
        shelf_bt_get_state(&bst_bt);

#ifndef HOST_PREVIEW
        /* Idle auto-shutdown: screen off, not playing, not charging, not BT DAC. */
        int idle_min = shelf_power_idle_shutdown_get();
        bool charging = bst.present && (bst.charging || bst.full);
        bool playing = have_mst && mst.state == SHELF_AUDIO_PLAYING;
        bool streaming = have_ast && ast.streaming;
        bool eligible = !shelf_power_screen_is_on() && idle_min > 0 &&
                        !playing && !charging && !bst_bt.dac_mode && !streaming;
        if (eligible) {
            if (!g_idle_shutdown_armed) {
                g_idle_shutdown_armed = true;
                g_idle_shutdown_start = now;
            } else if (now - g_idle_shutdown_start >= (uint32_t) idle_min * 60000u) {
                shelf_log("power: idle auto-shutdown after %d min", idle_min);
                set_next_boot_stock();
                shelf_power_shutdown();
            }
        } else {
            g_idle_shutdown_armed = false;
        }
#endif

        if (now - g_last_net_audio_check >= 2000) {
            g_last_net_audio_check = now;
            update_connectivity_icons();
            if (have_ast && strcmp(ast.output, "bluetooth") == 0 &&
                !bst_bt.audio_connected && !bst_bt.dac_mode) {
                shelf_audioc_command("set_output internal");
                shelf_svc_invalidate_states();
                if (shelf_power_screen_is_on())
                    show_toast("蓝牙音频已断开，切回内置音频", 2000);
            }
        }
    }
}

static void display_event_cb(lv_event_t * e)
{
    if (lv_event_get_code(e) == LV_EVENT_FLUSH_FINISH) g_frame_count++;
}

static void update_connectivity_icons(void)
{
    if (!g_wifi_status_icon && !g_bt_status_icon) return;
    shelf_wifi_state_t wifi;
    shelf_bt_state_t bt;
    memset(&wifi, 0, sizeof(wifi));
    memset(&bt, 0, sizeof(bt));
    shelf_wifi_get_state(&wifi);
    shelf_bt_get_state(&bt);
    if (g_wifi_status_icon) {
        int vis = !wifi.enabled ? 0 : (wifi.associated ? 2 : 1);
        if (vis != g_last_wifi_vis) {
            g_last_wifi_vis = vis;
            uint32_t col = vis == 0 ? SHELF_COL_ON_SURFACE_MUTED :
                           (vis == 2 ? SHELF_COL_ON_SURFACE : SHELF_COL_ON_SURFACE_VARIANT);
            lv_opa_t opa = vis == 0 ? 115 : (vis == 2 ? LV_OPA_COVER : 185);
            lv_obj_set_style_image_recolor(g_wifi_status_icon, lv_color_hex(col), 0);
            lv_obj_set_style_opa(g_wifi_status_icon, opa, 0);
        }
    }
    if (g_bt_status_icon) {
        bool connected = bt.connected || bt.audio_connected;
        int vis = !bt.enabled ? 0 : (connected ? 2 : 1);
        if (vis != g_last_bt_vis) {
            g_last_bt_vis = vis;
            uint32_t col = vis == 0 ? SHELF_COL_ON_SURFACE_MUTED :
                           (vis == 2 ? SHELF_COL_ON_SURFACE : SHELF_COL_ON_SURFACE_VARIANT);
            lv_opa_t opa = vis == 0 ? 115 : (vis == 2 ? LV_OPA_COVER : 185);
            lv_obj_set_style_image_recolor(g_bt_status_icon, lv_color_hex(col), 0);
            lv_obj_set_style_opa(g_bt_status_icon, opa, 0);
        }
    }
}

static void build_home(void)
{
    init_launcher_styles();

    g_busy = false;
    g_dragging = false;
    g_drag_cell = NULL;
    g_open_app = -1;
    g_open_cell = NULL;
    g_frame_count = 0;
    g_last_fps_tick = lv_tick_get();
    g_last_minute = -1;
    g_last_year = -1;

    lv_obj_add_style(g_scr, &s_style_home_bg, 0);
    lv_obj_clear_flag(g_scr, LV_OBJ_FLAG_SCROLLABLE);

    /* Deduplicate Dock apps from the upper Launcher Grid. */
    int grid_apps[SHELF_MAX_APPS];
    int grid_count = 0;
    for (int i = 0; i < g_app_count; i++) {
        if (!is_dock_app_id(g_apps[i].id))
            grid_apps[grid_count++] = i;
    }

    g_page_count = (grid_count + SHELF_PAGE_SIZE - 1) / SHELF_PAGE_SIZE;
    if (g_page_count < 1) g_page_count = 1;
    if (g_page_count > SHELF_MAX_PAGES) g_page_count = SHELF_MAX_PAGES;
    g_active_page = 0;

    g_tileview = lv_tileview_create(g_scr);
    lv_obj_set_pos(g_tileview, 0, TV_Y);
    lv_obj_set_size(g_tileview, SHELF_W, TV_H);
    lv_obj_set_style_bg_opa(g_tileview, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(g_tileview, 0, 0);
    lv_obj_set_style_radius(g_tileview, 0, 0);
    lv_obj_set_style_pad_all(g_tileview, 0, 0);
    lv_obj_set_scrollbar_mode(g_tileview, LV_SCROLLBAR_MODE_OFF);
    lv_obj_clear_flag(g_tileview, LV_OBJ_FLAG_CLICKABLE);
    if (g_page_count <= 1)
        lv_obj_clear_flag(g_tileview, LV_OBJ_FLAG_SCROLLABLE);

    for (int p = 0; p < g_page_count; p++) {
        g_tiles[p] = lv_tileview_add_tile(g_tileview, (uint8_t) p, 0,
                                          g_page_count > 1 ? LV_DIR_HOR : LV_DIR_NONE);
        lv_obj_set_style_bg_opa(g_tiles[p], LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(g_tiles[p], 0, 0);
        lv_obj_set_style_radius(g_tiles[p], 0, 0);
        lv_obj_set_style_pad_all(g_tiles[p], 0, 0);
        lv_obj_clear_flag(g_tiles[p], LV_OBJ_FLAG_SCROLLABLE);

        int base = p * SHELF_PAGE_SIZE;
        int count = grid_count - base;
        if (count > SHELF_PAGE_SIZE) count = SHELF_PAGE_SIZE;
        if (count < 0) count = 0;
        g_page_count_cells[p] = count;

        for (int i = 0; i < count; i++) {
            int col = i % SHELF_GRID_COLS;
            int row = i / SHELF_GRID_COLS;
            g_page_cells[p][i] = build_cell(g_tiles[p], &g_grid_cells[p][i],
                                            grid_apps[base + i],
                                            p, i, GRID_X + col * CELL_W,
                                            GRID_Y + row * ROW_PITCH, ICON_X, ICON_Y, true);
        }
    }

    build_dots();
    build_dock();

    /* Theme-adaptive subtle home pill on launcher screen. */
    g_home_bar = new_obj(g_scr, (SHELF_W - HOME_BAR_W) / 2, HOME_BAR_Y, HOME_BAR_W, HOME_BAR_H);
    lv_obj_set_style_bg_color(g_home_bar, lv_color_hex(SHELF_COL_HOME_INDICATOR), 0);
    lv_obj_set_style_bg_opa(g_home_bar, shelf_theme_is_dark() ? 140 : 95, 0);
    lv_obj_set_style_radius(g_home_bar, 3, 0);
    lv_obj_clear_flag(g_home_bar, LV_OBJ_FLAG_CLICKABLE);

    /* Status bar (y=0..44): time + brand/debug + WiFi/BT + battery + power. */
    g_time_label = shelf_ui_label(g_scr, "--:--", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(g_time_label, 20, 10);

    if (shelf_debug_enabled()) {
        g_brand_label = NULL;
        g_debug_label = shelf_ui_label(g_scr, "0fps 0M",
                                       SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(g_debug_label, 86, 14);
    } else {
        g_debug_label = NULL;
        g_brand_label = shelf_ui_label(g_scr, "SHELF",
                                       SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_style_text_letter_space(g_brand_label, 2, 0);
        lv_obj_set_pos(g_brand_label, 86, 14);
    }

    /* Control-center tap target (WiFi + BT). */
    lv_obj_t * cc_btn = new_obj(g_scr, 196, 0, 64, SHELF_STATUS_BAR_H);
    lv_obj_add_style(cc_btn, &s_style_status_hit, 0);
    lv_obj_add_style(cc_btn, &g_shelf_styles.pressed_tonal, LV_STATE_PRESSED);
    lv_obj_add_flag(cc_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(cc_btn, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(cc_btn, home_control_center_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_wifi_status_icon = shelf_ui_icon(cc_btn, "wifi", 6, 11, 22, SHELF_COL_ON_SURFACE);
    g_bt_status_icon = shelf_ui_icon(cc_btn, "bluetooth", 34, 11, 22, SHELF_COL_ON_SURFACE);
    update_connectivity_icons();

    /* Power button (opens floating power action sheet). */
    lv_obj_t * power_hit = new_obj(g_scr, 428, 0, 44, SHELF_STATUS_BAR_H);
    lv_obj_add_style(power_hit, &s_style_status_hit, 0);
    lv_obj_add_style(power_hit, &g_shelf_styles.pressed_tonal, LV_STATE_PRESSED);
    lv_obj_add_flag(power_hit, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(power_hit, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(power_hit, power_action_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(power_hit, power_action_cb, LV_EVENT_LONG_PRESSED, NULL);
    g_power_icon = shelf_ui_icon(power_hit, "power_settings_new", 11, 11, 22,
                                 SHELF_COL_ON_SURFACE_VARIANT);

    update_clock();
    lv_timer_create(ui_timer_cb, 250, NULL);
    shelf_log("home built: %d apps (%d grid, %d dock), %d pages",
              g_app_count, grid_count, g_dock_count, g_page_count);
}

static void shell_open_app_by_id(const char * app_id, const char * subpage)
{
    (void) subpage;
    if (!app_id || !app_id[0]) return;
    if (shelf_drawer_is_open()) shelf_drawer_close();
    int idx = shelf_app_find(app_id);
    if (idx < 0) return;
    if (g_open_app == idx && g_app_view && !g_busy) {
        show_app_view(idx);
    } else {
        shelf_ui_open_app_index(idx);
    }
}

void shelf_ui_close_app(void)
{
    start_close_ex(false);
}

void shelf_ui_screen_off(void)
{
    ui_screen_set(false);
}

void shelf_ui_register_back_handler(bool (*fn)(void))
{
    shelf_svc_set_back_handler(fn);
}

void shelf_ui_show_toast(const char * msg)
{
    show_toast(msg, 2200);
}

void shelf_ui_open_settings_page(const char * page_id)
{
    shelf_svc_open_app("settings", page_id);
}

void shelf_ui_open_app_index(int index)
{
    if (index < 0 || index >= g_app_count || g_busy) return;
    shelf_cell_t * cell = NULL;
    for (int p = 0; p < SHELF_MAX_PAGES && !cell; p++) {
        for (int i = 0; i < g_page_count_cells[p]; i++) {
            if (g_page_cells[p][i] && g_page_cells[p][i]->app == index) {
                cell = g_page_cells[p][i];
                break;
            }
        }
    }
    for (int i = 0; i < g_dock_count && !cell; i++) {
        if (g_dock_cells[i].app == index) cell = &g_dock_cells[i];
    }
    start_open(cell, index);
}

void shelf_ui_init(lv_display_t * disp)
{
#ifdef __GLIBC__
    /* Keep transient full-screen buffers (snapshots, blur, image decode) on
     * mmap/munmap so glibc never pins them inside the brk arena. */
    mallopt(M_MMAP_THRESHOLD, 128 * 1024);
    mallopt(M_TRIM_THRESHOLD, 128 * 1024);
#endif
    shelf_log("=== Shelf UI init: root=%s debug=%d display=%p",
              shelf_root(), shelf_debug_enabled() ? 1 : 0, (void *) disp);
    log_input_devices();

    init_shared_font_mmap("/assets/fonts/ui.ttf");
    g_font_12 = load_font("/assets/fonts/ui.ttf", 12, 192);
    g_font_14 = load_font("/assets/fonts/ui.ttf", 14, 384);
    g_font_18 = load_font("/assets/fonts/ui.ttf", 18, 224);
    g_font_24 = load_font("/assets/fonts/ui.ttf", 24, 96);
    g_font_30 = load_font("/assets/fonts/ui.ttf", 30, 64);
    g_font_40 = load_font("/assets/fonts/ui.ttf", 40, 48);
    g_font_48 = load_font("/assets/fonts/ui.ttf", 48, 48);
    g_font_72 = load_font("/assets/fonts/ui.ttf", 72, 24);
    shelf_theme_init();
    shelf_theme_set_change_notifier(shelf_svc_notify_theme_changed);

    static const shelf_shell_ops_t shell_ops = {
        .show_toast      = shelf_ui_show_toast,
        .show_volume_hud = show_volume_hud,
        .screen_off      = shelf_ui_screen_off,
        .open_app        = shell_open_app_by_id,
    };
    shelf_svc_register_shell(&shell_ops);

    shelf_apps_scan();
    shelf_power_init();
    shelf_battery_init();
    shelf_keys_init();
    shelf_clock_init();
    shelf_wifi_init();
    shelf_bt_init();
    shelf_otg_init();

    g_scr = lv_screen_active();
    lv_display_add_event_cb(disp, display_event_cb, LV_EVENT_FLUSH_FINISH, NULL);
    g_ptr_hook_count = 0;
    for (lv_indev_t * indev = lv_indev_get_next(NULL); indev; indev = lv_indev_get_next(indev)) {
        if (lv_indev_get_type(indev) == LV_INDEV_TYPE_POINTER) {
            lv_indev_add_event_cb(indev, pointer_indev_cb, LV_EVENT_PRESSED, NULL);
            lv_indev_read_cb_t orig = lv_indev_get_read_cb(indev);
            if (orig && orig != pointer_read_wrapper_cb && g_ptr_hook_count < MAX_POINTER_HOOKS) {
                g_ptr_hooks[g_ptr_hook_count].indev = indev;
                g_ptr_hooks[g_ptr_hook_count].orig_cb = orig;
                g_ptr_hooks[g_ptr_hook_count].prev_pressed = false;
                g_ptr_hooks[g_ptr_hook_count].swallowing = false;
                g_ptr_hook_count++;
                lv_indev_set_read_cb(indev, pointer_read_wrapper_cb);
            }
        }
    }
    build_home();
    build_global_status();
    shelf_svc_add_theme_listener(apply_shell_theme, NULL);
    shelf_ime_init();
    shelf_battery_state_t bst;
    shelf_battery_event_t bev;
    (void) shelf_battery_poll(&bst, &bev);
    refresh_battery_ui(&bst);
    shelf_notify_ui_init(shelf_ui_open_app_index);
    shelf_drawer_init(shelf_ui_open_app_index);
    shelf_lockscreen_init();
    shelf_lockscreen_update(&bst);
    lv_timer_create(keys_timer_cb, 20, NULL);

#ifndef HOST_PREVIEW
    /* Paint both double-buffered fb0 pages synchronously on cold boot. */
    lv_obj_invalidate(lv_screen_active());
    lv_obj_invalidate(lv_layer_top());
    lv_refr_now(disp);
    lv_obj_invalidate(lv_screen_active());
    lv_obj_invalidate(lv_layer_top());
    lv_refr_now(disp);
#endif
}

#ifdef HOST_PREVIEW
void shelf_preview_show_page(int page)
{
    if (!g_tileview) return;
    if (page < 0) page = 0;
    if (page >= g_page_count) page = g_page_count - 1;
    lv_tileview_set_tile_by_index(g_tileview, (uint32_t) page, 0, LV_ANIM_OFF);
    g_active_page = page;
    update_dots(page);
}

void shelf_preview_open_app(const char * id)
{
    int idx = shelf_app_find(id);
    if (idx >= 0) shelf_ui_open_app_index(idx);
}

void shelf_ui_preview_volume_hud(int vol_pct, bool muted, int max_cap)
{
    show_volume_hud(vol_pct, muted, max_cap);
    if (g_vol_hud) {
        lv_anim_delete(g_vol_hud, NULL);
        lv_obj_set_y(g_vol_hud, VOL_HUD_Y);
        lv_obj_set_style_opa(g_vol_hud, LV_OPA_COVER, 0);
    }
}
#endif
