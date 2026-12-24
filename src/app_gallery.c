#define _GNU_SOURCE
#include "shelf_app_api.h"
#include "shelf_gallery.h"
#include "shelf_image.h"
#include "shelf_services.h"
#include "shelf_ui_kit.h"
#include "shelf_icon.h"

#include "misc/cache/instance/lv_image_cache.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

/* Edge-to-edge 3-column photography mosaic:
 * 158 * 3 + 3 * 2 = 480 px exact full-bleed width, zero filenames under tiles. */
#define GALLERY_MAX_ITEMS   240
#define GALLERY_MAX_DIRS    64
#define GALLERY_PATH_MAX    768
#define GALLERY_COLS        3
#define GALLERY_TILE_SZ     158
#define GALLERY_GAP         3
#define GALLERY_ROW_PITCH   (GALLERY_TILE_SZ + GALLERY_GAP) /* 161 px */
#define GALLERY_GRID_Y      136

/* Strict 64MB RAM budget:
 * - Virtualized pool: 6 rows x 3 cols = 18 tiles (viewport holds ~4 rows).
 * - Bounded LRU thumbnail cache: 24 slots x (158*158*2 = 49,928 B) <= 1.14 MB. */
#define GALLERY_POOL_ROWS   6
#define GALLERY_POOL_SLOTS  (GALLERY_POOL_ROWS * GALLERY_COLS) /* 18 */
#define GALLERY_LRU_CAP     24

typedef struct {
    char     path[GALLERY_PATH_MAX];
    int64_t  mtime;
    uint64_t size;
    bool     failed;
} gallery_item_t;

typedef struct {
    int            item_idx;  /* -1 if empty */
    uint32_t       last_use;
    uint16_t *     pixels;
    lv_image_dsc_t dsc;
} thumb_slot_t;

typedef struct {
    lv_obj_t * box;
    lv_obj_t * img;
    lv_obj_t * ph;
    int        item_idx;      /* -1 if hidden/unused */
    int        bound_lru;     /* index into g_lru[] or -1 */
} pool_tile_t;

static gallery_item_t * g_items;
static int            g_count;
static int            g_visited_dirs;

static thumb_slot_t   g_lru[GALLERY_LRU_CAP];
static uint32_t       g_lru_clock;

static pool_tile_t    g_pool[GALLERY_POOL_SLOTS];
static lv_obj_t *     g_parent;
static lv_obj_t *     g_subtitle;
static lv_obj_t *     g_grid;
static lv_obj_t *     g_spacer;
static lv_obj_t *     g_empty;
static lv_obj_t *     g_float_pill;
static lv_obj_t *     g_float_pill_lbl;
static bool           g_float_pill_visible;
static int            g_last_pill_row = -1;
static shelf_collapsible_header_t g_collapsible;
static lv_timer_t *   g_timer;
static char           g_root[512];

static lv_style_t     g_tile_style;
static lv_style_t     g_tile_pressed_style;
static bool           g_tile_styles_init;
static uint32_t       s_theme_gen;

static void init_tile_styles(void)
{
    if (!g_shelf_styles.initialized) shelf_theme_init();
    uint32_t gen = shelf_theme_generation();
    if (g_tile_styles_init && s_theme_gen == gen) return;

    if (!g_tile_styles_init) {
        lv_style_init(&g_tile_style);
        lv_style_init(&g_tile_pressed_style);
        g_tile_styles_init = true;
    }

    lv_style_set_bg_color(&g_tile_style, lv_color_hex(SHELF_COL_SURFACE_CONTAINER));
    lv_style_set_bg_opa(&g_tile_style, LV_OPA_COVER);
    lv_style_set_radius(&g_tile_style, 0);
    lv_style_set_border_width(&g_tile_style, 0);
    lv_style_set_shadow_width(&g_tile_style, 0);
    lv_style_set_pad_all(&g_tile_style, 0);

    lv_style_set_opa(&g_tile_pressed_style, 210);
    s_theme_gen = gen;
}

static bool skip_dir_name(const char * name)
{
    if (!name || name[0] == '.') return true;
    static const char * const skip[] = {
        "apps", "assets", "data", "music", "Music", "Videos", "videos",
        "System Volume Information", "$RECYCLE.BIN", "Android", "LOST.DIR",
    };
    for (size_t i = 0; i < sizeof(skip) / sizeof(skip[0]); i++) {
        if (strcasecmp(name, skip[i]) == 0) return true;
    }
    return false;
}

static void add_image(const char * path, const struct stat * st)
{
    if (!g_items || g_count >= GALLERY_MAX_ITEMS) return;
    gallery_item_t * it = &g_items[g_count];
    memset(it, 0, sizeof(*it));
    if (snprintf(it->path, sizeof(it->path), "%s", path) >= (int) sizeof(it->path)) return;
    it->mtime = (int64_t) st->st_mtime;
    it->size = (uint64_t) st->st_size;
    g_count++;
}

static void scan_dir(const char * dir, int depth)
{
    if (g_count >= GALLERY_MAX_ITEMS || g_visited_dirs >= GALLERY_MAX_DIRS) return;
    DIR * d = opendir(dir);
    if (!d) return;
    g_visited_dirs++;
    struct dirent * ent;
    while ((ent = readdir(d)) != NULL && g_count < GALLERY_MAX_ITEMS) {
        if (ent->d_name[0] == '.') continue;
        char full[GALLERY_PATH_MAX];
        if (snprintf(full, sizeof(full), "%s/%s", dir, ent->d_name) >= (int) sizeof(full))
            continue;
        struct stat st;
        if (stat(full, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (depth < 3 && !skip_dir_name(ent->d_name))
                scan_dir(full, depth + 1);
        } else if (S_ISREG(st.st_mode) && shelf_image_ext_supported(ent->d_name)) {
            add_image(full, &st);
        }
    }
    closedir(d);
}

static int item_cmp(const void * a, const void * b)
{
    const gallery_item_t * x = (const gallery_item_t *) a;
    const gallery_item_t * y = (const gallery_item_t *) b;
    return shelf_gallery_path_cmp(x->path, y->path);
}

/* =================================================== Bounded 24-Slot LRU */

static void lru_detach_pool_slot(int lru_idx)
{
    for (int p = 0; p < GALLERY_POOL_SLOTS; p++) {
        if (g_pool[p].bound_lru == lru_idx) {
            if (g_pool[p].img) {
                lv_image_set_src(g_pool[p].img, NULL);
                lv_obj_add_flag(g_pool[p].img, LV_OBJ_FLAG_HIDDEN);
            }
            if (g_pool[p].ph) {
                lv_obj_remove_flag(g_pool[p].ph, LV_OBJ_FLAG_HIDDEN);
            }
            g_pool[p].bound_lru = -1;
        }
    }
}

static bool lru_is_bound(int lru_idx)
{
    for (int p = 0; p < GALLERY_POOL_SLOTS; p++) {
        if (g_pool[p].bound_lru == lru_idx) return true;
    }
    return false;
}

static void lru_free_slot(int lru_idx)
{
    if (lru_idx < 0 || lru_idx >= GALLERY_LRU_CAP) return;
    lru_detach_pool_slot(lru_idx);
    thumb_slot_t * s = &g_lru[lru_idx];
    if (s->pixels) {
        lv_image_cache_drop(&s->dsc);
        free(s->pixels);
        s->pixels = NULL;
    }
    memset(&s->dsc, 0, sizeof(s->dsc));
    s->item_idx = -1;
    s->last_use = 0;
}

static void lru_free_all(void)
{
    for (int p = 0; p < GALLERY_POOL_SLOTS; p++) {
        if (g_pool[p].img) {
            lv_image_set_src(g_pool[p].img, NULL);
            lv_obj_add_flag(g_pool[p].img, LV_OBJ_FLAG_HIDDEN);
        }
        g_pool[p].bound_lru = -1;
    }
    for (int i = 0; i < GALLERY_LRU_CAP; i++) {
        thumb_slot_t * s = &g_lru[i];
        if (s->pixels) {
            lv_image_cache_drop(&s->dsc);
            free(s->pixels);
            s->pixels = NULL;
        }
        memset(&s->dsc, 0, sizeof(s->dsc));
        s->item_idx = -1;
        s->last_use = 0;
    }
    g_lru_clock = 0;
}

static int lru_find(int item_idx)
{
    for (int i = 0; i < GALLERY_LRU_CAP; i++) {
        if (g_lru[i].item_idx == item_idx && g_lru[i].pixels != NULL) {
            g_lru[i].last_use = ++g_lru_clock;
            return i;
        }
    }
    return -1;
}

static int lru_insert(int item_idx, uint16_t * pixels, int w, int h)
{
    int victim = -1;
    for (int i = 0; i < GALLERY_LRU_CAP; i++) {
        if (g_lru[i].pixels == NULL) {
            victim = i;
            break;
        }
    }
    if (victim < 0) {
        /* Prefer evicting the least-recently-used slot not currently on screen. */
        uint32_t best_use = UINT32_MAX;
        for (int i = 0; i < GALLERY_LRU_CAP; i++) {
            if (!lru_is_bound(i) && g_lru[i].last_use < best_use) {
                best_use = g_lru[i].last_use;
                victim = i;
            }
        }
        if (victim < 0) {
            best_use = UINT32_MAX;
            for (int i = 0; i < GALLERY_LRU_CAP; i++) {
                if (g_lru[i].last_use < best_use) {
                    best_use = g_lru[i].last_use;
                    victim = i;
                }
            }
        }
        lru_free_slot(victim);
    }

    thumb_slot_t * s = &g_lru[victim];
    s->item_idx = item_idx;
    s->last_use = ++g_lru_clock;
    s->pixels = pixels;
    memset(&s->dsc, 0, sizeof(s->dsc));
    s->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    s->dsc.header.cf = LV_COLOR_FORMAT_RGB565;
    s->dsc.header.w = (uint32_t) w;
    s->dsc.header.h = (uint32_t) h;
    s->dsc.header.stride = (uint32_t) w * 2;
    s->dsc.data_size = (uint32_t) w * (uint32_t) h * 2;
    s->dsc.data = (const uint8_t *) pixels;
    return victim;
}

/* =================================================== Virtualized Tile Pool */

static void bind_pool_tile(pool_tile_t * tile, int item_idx)
{
    if (!tile || !tile->box) return;
    if (item_idx < 0 || item_idx >= g_count) {
        if (tile->img && tile->bound_lru >= 0) {
            lv_image_set_src(tile->img, NULL);
        }
        tile->item_idx = -1;
        tile->bound_lru = -1;
        lv_obj_add_flag(tile->box, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    int row = item_idx / GALLERY_COLS;
    int col = item_idx % GALLERY_COLS;
    int x = col * (GALLERY_TILE_SZ + GALLERY_GAP);
    int y = GALLERY_GRID_Y + row * GALLERY_ROW_PITCH;

    lv_obj_remove_flag(tile->box, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(tile->box, x, y);

    int lru_idx = lru_find(item_idx);
    if (tile->item_idx == item_idx && tile->bound_lru == lru_idx &&
        (lru_idx >= 0 || !g_items[item_idx].failed)) {
        return;
    }

    tile->item_idx = item_idx;
    if (lru_idx >= 0) {
        tile->bound_lru = lru_idx;
        lv_image_set_src(tile->img, &g_lru[lru_idx].dsc);
        lv_obj_remove_flag(tile->img, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(tile->ph, LV_OBJ_FLAG_HIDDEN);
    } else {
        if (tile->bound_lru >= 0) {
            lv_image_set_src(tile->img, NULL);
            tile->bound_lru = -1;
        }
        lv_obj_add_flag(tile->img, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(tile->ph, LV_OBJ_FLAG_HIDDEN);
        if (g_items[item_idx].failed) {
            shelf_icon_set(tile->ph, "broken_image");
            lv_obj_set_style_image_recolor(tile->ph, lv_color_hex(SHELF_COL_ERROR), 0);
        } else {
            shelf_icon_set(tile->ph, "image");
            lv_obj_set_style_image_recolor(tile->ph, lv_color_hex(SHELF_COL_ON_SURFACE_MUTED), 0);
        }
    }
}

static int current_first_row(void)
{
    if (!g_grid) return 0;
    int32_t sy = lv_obj_get_scroll_y(g_grid);
    int32_t content_sy = (sy > GALLERY_GRID_Y) ? (sy - GALLERY_GRID_Y) : 0;
    int row = (int) (content_sy / GALLERY_ROW_PITCH);
    int total_rows = (g_count + GALLERY_COLS - 1) / GALLERY_COLS;
    int max_first = total_rows > GALLERY_POOL_ROWS ? (total_rows - GALLERY_POOL_ROWS) : 0;
    if (row > max_first) row = max_first;
    return row;
}

static void float_pill_hide_done_cb(lv_anim_t * a)
{
    lv_obj_t * pill = (lv_obj_t *) a->var;
    if (pill && lv_obj_is_valid(pill)) {
        lv_obj_add_flag(pill, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_opa(pill, LV_OPA_COVER, 0);
    }
}

static void update_float_pill(void)
{
    if (!g_grid || !g_float_pill || !g_float_pill_lbl) return;
    int32_t sy = lv_obj_get_scroll_y(g_grid);
    bool want = g_float_pill_visible ? (sy >= 140) : (sy >= 180);
    if (g_count <= GALLERY_COLS * 3) want = false;

    if (want != g_float_pill_visible) {
        g_float_pill_visible = want;
        shelf_anim_cancel(g_float_pill);
        if (want) {
            lv_obj_remove_flag(g_float_pill, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(g_float_pill);
            shelf_anim_opa(g_float_pill, LV_OPA_TRANSP, LV_OPA_COVER, 140, NULL);
        } else {
            lv_opa_t cur = lv_obj_get_style_opa(g_float_pill, 0);
            shelf_anim_opa(g_float_pill, cur, LV_OPA_TRANSP, 120, float_pill_hide_done_cb);
        }
    }

    if (want) {
        int32_t content_sy = (sy > GALLERY_GRID_Y) ? (sy - GALLERY_GRID_Y) : 0;
        int row = (int) (content_sy / GALLERY_ROW_PITCH);
        if (row != g_last_pill_row) {
            g_last_pill_row = row;
            int shown_idx = (row + 1) * GALLERY_COLS;
            if (shown_idx > g_count) shown_idx = g_count;
            if (shown_idx < 1) shown_idx = 1;
            char ptxt[32];
            snprintf(ptxt, sizeof(ptxt), "%d / %d", shown_idx, g_count);
            lv_label_set_text(g_float_pill_lbl, ptxt);
        }
    }
}

static void float_pill_click_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_ui_collapsible_scroll_to_top(&g_collapsible);
}

static void sync_visible_pool(void)
{
    if (!g_grid) return;
    int first_row = current_first_row();
    for (int r = 0; r < GALLERY_POOL_ROWS; r++) {
        int abs_row = first_row + r;
        int pool_row = abs_row % GALLERY_POOL_ROWS;
        for (int c = 0; c < GALLERY_COLS; c++) {
            int p = pool_row * GALLERY_COLS + c;
            int idx = abs_row * GALLERY_COLS + c;
            bind_pool_tile(&g_pool[p], idx < g_count ? idx : -1);
        }
    }
}

static void grid_scroll_cb(lv_event_t * e)
{
    (void) e;
    sync_visible_pool();
    update_float_pill();
}

static void tile_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int p = (int) (intptr_t) lv_event_get_user_data(e);
    if (p < 0 || p >= GALLERY_POOL_SLOTS) return;
    int idx = g_pool[p].item_idx;
    if (idx < 0 || idx >= g_count) return;
    const char * paths[GALLERY_MAX_ITEMS];
    for (int i = 0; i < g_count; i++) paths[i] = g_items[i].path;
    shelf_gallery_open_viewer(paths, g_count, idx);
}

static void gallery_rebuild(void)
{
    lru_free_all();
    g_count = 0;
    g_visited_dirs = 0;

    if (access("/card", F_OK) == 0) {
        snprintf(g_root, sizeof(g_root), "/card");
    } else {
        const char * env = getenv("SHELF_ROOT");
        snprintf(g_root, sizeof(g_root), "%s", (env && env[0]) ? env : "/");
    }
    scan_dir(g_root, 0);
    if (g_count > 1)
        qsort(g_items, (size_t) g_count, sizeof(g_items[0]), item_cmp);

    if (g_grid) {
        shelf_ui_collapsible_reset(&g_collapsible, false);
    }
    g_float_pill_visible = false;
    g_last_pill_row = -1;
    if (g_float_pill) {
        shelf_anim_cancel(g_float_pill);
        lv_obj_add_flag(g_float_pill, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_opa(g_float_pill, LV_OPA_COVER, 0);
    }

    int rows = (g_count + GALLERY_COLS - 1) / GALLERY_COLS;
    int total_h = rows > 0 ? (GALLERY_GRID_Y + rows * GALLERY_ROW_PITCH + 20) : 1;
    if (g_spacer) {
        lv_obj_set_pos(g_spacer, 0, 0);
        lv_obj_set_size(g_spacer, 1, total_h);
    }

    for (int p = 0; p < GALLERY_POOL_SLOTS; p++) {
        g_pool[p].item_idx = -1;
        g_pool[p].bound_lru = -1;
    }
    sync_visible_pool();

    if (g_empty) {
        if (g_count == 0) {
            lv_obj_remove_flag(g_empty, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(g_empty);
        } else {
            lv_obj_add_flag(g_empty, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (g_subtitle) {
        char sub[64];
        if (g_count == 0) snprintf(sub, sizeof(sub), "本地相册");
        else snprintf(sub, sizeof(sub), "%d 张照片", g_count);
        lv_label_set_text(g_subtitle, sub);
    }
    shelf_log("gallery: scanned %d images under %s", g_count, g_root);
}

static void gallery_step(void)
{
    if (!g_items || g_count <= 0) return;

    /* Prioritize currently pooled visible tiles + 1 row ahead. */
    int first_row = current_first_row();
    int start = first_row * GALLERY_COLS;
    int end = (first_row + GALLERY_POOL_ROWS) * GALLERY_COLS;
    if (end > g_count) end = g_count;

    int target = -1;
    for (int i = start; i < end; i++) {
        if (g_items[i].failed) continue;
        if (lru_find(i) >= 0) continue;
        target = i;
        break;
    }
    if (target < 0) return;

    uint16_t * px = NULL;
    int w = 0, h = 0;
    bool ok = shelf_image_decode_cover(g_items[target].path,
                                       GALLERY_TILE_SZ, GALLERY_TILE_SZ,
                                       &px, &w, &h);
    if (!ok || !px || w <= 0 || h <= 0) {
        if (px) free(px);
        g_items[target].failed = true;
    } else {
        lru_insert(target, px, w, h);
    }

    int pool_row = (target / GALLERY_COLS) % GALLERY_POOL_ROWS;
    int p = pool_row * GALLERY_COLS + (target % GALLERY_COLS);
    if (g_pool[p].item_idx == target) {
        /* Force rebind so newly decoded image or broken icon appears immediately. */
        g_pool[p].item_idx = -1;
        bind_pool_tile(&g_pool[p], target);
    }
}

static void gallery_timer_cb(lv_timer_t * t)
{
    (void) t;
    if (shelf_gallery_viewer_is_open()) return;
    gallery_step();
}

static void refresh_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    gallery_rebuild();
}

static void viewer_changed_cb(void * ud)
{
    (void) ud;
    if (g_parent && g_grid) gallery_rebuild();
}

static bool gallery_back_handler(void)
{
    return shelf_gallery_handle_back();
}

static void app_create(lv_obj_t * parent, const shelf_app_t * app)
{
    (void) app;
    init_tile_styles();
    shelf_ui_apply_page(parent, false);

    g_parent = parent;
    g_subtitle = NULL;
    g_grid = NULL;
    g_spacer = NULL;
    g_empty = NULL;
    g_float_pill = NULL;
    g_float_pill_lbl = NULL;
    g_float_pill_visible = false;
    g_last_pill_row = -1;
    memset(&g_collapsible, 0, sizeof(g_collapsible));
    g_timer = NULL;
    g_count = 0;
    free(g_items);
    g_items = (gallery_item_t *) calloc(GALLERY_MAX_ITEMS, sizeof(gallery_item_t));
    memset(g_lru, 0, sizeof(g_lru));
    for (int i = 0; i < GALLERY_LRU_CAP; i++) g_lru[i].item_idx = -1;
    memset(g_pool, 0, sizeof(g_pool));

    /* Full-bleed 480x754 scroll grid mounted behind collapsible header */
    g_grid = shelf_ui_scroll_col(parent, 0, 0, SHELF_W, SHELF_HOME_SAFE_Y);
    lv_obj_add_event_cb(g_grid, grid_scroll_cb, LV_EVENT_SCROLL, NULL);

    g_spacer = shelf_ui_box(g_grid, 0, 0, 1, 1);
    lv_obj_clear_flag(g_spacer, LV_OBJ_FLAG_CLICKABLE);

    /* Create fixed 18-tile viewport widget pool (ZERO filename labels!) */
    for (int p = 0; p < GALLERY_POOL_SLOTS; p++) {
        lv_obj_t * box = shelf_ui_box(g_grid, 0, 0, GALLERY_TILE_SZ, GALLERY_TILE_SZ);
        lv_obj_add_style(box, &g_tile_style, 0);
        lv_obj_add_style(box, &g_tile_pressed_style, LV_STATE_PRESSED);
        lv_obj_add_flag(box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(box, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_event_cb(box, tile_clicked_cb, LV_EVENT_SHORT_CLICKED,
                            (void *) (intptr_t) p);

        lv_obj_t * ph = shelf_ui_icon(box, "image", 0, 0, 28, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_clear_flag(ph, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_center(ph);

        lv_obj_t * img = lv_image_create(box);
        lv_obj_set_pos(img, 0, 0);
        lv_obj_set_size(img, GALLERY_TILE_SZ, GALLERY_TILE_SZ);
        lv_obj_clear_flag(img, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);

        g_pool[p].box = box;
        g_pool[p].img = img;
        g_pool[p].ph = ph;
        g_pool[p].item_idx = -1;
        g_pool[p].bound_lru = -1;
    }

    shelf_header_t hdr = shelf_ui_header_large(parent, "图库", "正在扫描...",
                                               "refresh", NULL, refresh_cb, NULL);
    g_subtitle = hdr.subtitle;
    /* Crisp 1px hairline inside header wrapper so it collapses cleanly with the header */
    if (hdr.box) {
        shelf_ui_divider(hdr.box, 0, GALLERY_GRID_Y - 1, SHELF_W, false);
    }

    shelf_collapsible_cfg_t ccfg = {
        .parent = parent,
        .scroll = g_grid,
        .header = hdr.box,
        .floating_bar = NULL,
        .collapse_px = GALLERY_GRID_Y,
        .pinned_apron_h = 0,
        .dark = false,
        .use_pinned_rim = false,
        .tap_top_to_scroll = false,
    };
    shelf_ui_collapsible_init(&g_collapsible, &ccfg);
    /* Gallery collapses to edge-to-edge 480x754 photography without an opaque top apron. */
    if (g_collapsible.backdrop) {
        lv_obj_delete(g_collapsible.backdrop);
        g_collapsible.backdrop = NULL;
        g_collapsible.hairline = NULL;
    }

    /* Floating Back-to-Top / Count Pill when scrolled into the photo stream */
    g_float_pill = shelf_ui_box(parent, 0, 14, LV_SIZE_CONTENT, 34);
    lv_obj_set_style_bg_color(g_float_pill, lv_color_hex(SHELF_COL_INK_PILL), 0);
    lv_obj_set_style_bg_opa(g_float_pill, 215, 0);
    lv_obj_set_style_radius(g_float_pill, SHELF_RAD_PILL, 0);
    lv_obj_set_style_border_width(g_float_pill, 1, 0);
    lv_obj_set_style_border_color(g_float_pill, lv_color_hex(SHELF_COL_OUTLINE), 0);
    lv_obj_set_style_pad_hor(g_float_pill, 14, 0);
    lv_obj_set_flex_flow(g_float_pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_float_pill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g_float_pill, 6, 0);
    lv_obj_align(g_float_pill, LV_ALIGN_TOP_MID, 0, 14);
    lv_obj_add_flag(g_float_pill, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(g_float_pill, LV_OBJ_FLAG_GESTURE_BUBBLE);
    shelf_ui_add_tactile(g_float_pill, SHELF_TACTILE_NUDGE);
    lv_obj_add_event_cb(g_float_pill, float_pill_click_cb, LV_EVENT_SHORT_CLICKED, NULL);
    shelf_ui_icon(g_float_pill, "arrow_upward", 0, 0, 16, SHELF_COL_ON_INK_PILL);
    g_float_pill_lbl = shelf_ui_label(g_float_pill, "", SHELF_FONT_CAPTION, SHELF_COL_ON_INK_PILL);

    g_empty = shelf_ui_empty_state(parent, 260, "photo_library", "暂无照片",
                                   "将 JPG / PNG / BMP 图片放入存储卡 Pictures 文件夹，\n也可以在「文件」中直接打开");
    lv_obj_add_flag(g_empty, LV_OBJ_FLAG_HIDDEN);

    shelf_gallery_set_change_cb(viewer_changed_cb, NULL);
    shelf_svc_set_back_handler(gallery_back_handler);
    gallery_rebuild();
    g_timer = lv_timer_create(gallery_timer_cb, 30, NULL);
}

static void app_tick(void)
{
}

static void app_destroy(void)
{
    shelf_svc_set_back_handler(NULL);
    shelf_gallery_set_change_cb(NULL, NULL);
    shelf_gallery_close_viewer();
    if (g_float_pill) shelf_anim_cancel(g_float_pill);
    if (g_timer) {
        lv_timer_delete(g_timer);
        g_timer = NULL;
    }
    /* Free 100% of decoded LRU thumbnail cache & item metadata for 64MB RAM budget */
    lru_free_all();
    free(g_items);
    g_items = NULL;
    memset(g_pool, 0, sizeof(g_pool));
    memset(&g_collapsible, 0, sizeof(g_collapsible));
    g_parent = NULL;
    g_subtitle = NULL;
    g_grid = NULL;
    g_spacer = NULL;
    g_empty = NULL;
    g_float_pill = NULL;
    g_float_pill_lbl = NULL;
    g_float_pill_visible = false;
    g_last_pill_row = -1;
    g_count = 0;
}

static const shelf_app_ops_t g_gallery_ops = {
    .id = "photos",
    .create = app_create,
    .tick = app_tick,
    .destroy = app_destroy,
};
SHELF_APP_REGISTER(g_gallery_ops);
