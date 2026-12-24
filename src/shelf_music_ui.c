#define _GNU_SOURCE
#include "shelf_theme.h"
#include "shelf_ui_kit.h"
#include "shelf_cover.h"
#include "misc/cache/instance/lv_image_cache.h"
#include "shelf_storage.h"
#include "shelf_music_ui.h"
#include "shelf_app_api.h"
#include "shelf_audio.h"
#include "shelf_audioc.h"
#include "shelf_bt.h"
#include "shelf_power.h"
#include "shelf_icon.h"
#include "shelf_artist.h"
#include "shelf_embedded.h"
#include "shelf_lyrics.h"
#include "shelf_music_style.h"
#include "shelf_wps.h"
#include "shelf_image.h"

#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

/* Cross-module helpers provided by shelf_ui.c */
extern void shelf_ui_register_back_handler(bool (*fn)(void));
extern void shelf_ui_open_settings_page(const char * page_id);

/* ----------------------------------------------------------- constants */

#define ROW_POOL_SIZE       10
#define SEC_POOL_SIZE       6
#define ROW_H               64
#define ROW_STEP            72
#define SEC_H               30

#define LIST_X              SHELF_MARGIN_X
#define LIST_W_FULL         SHELF_CONTENT_W
#define LIST_W_INDEX        420   /* Leaves 40px right gutter for x=444..480 A-Z strip */

#define LYRIC_SLOTS         7
#define LYRIC_CENTER        3

#define HOME_HERO_X         20
#define HOME_HERO_Y         118
#define HOME_HERO_W         440
#define HOME_HERO_H         188
#define HOME_HERO_ART_SZ    112
#define HOME_HERO_PROG_W    208
#define HOME_SCROLL_H       712   /* Clipped at bottom-nav pill midline (y=674+38) */

#define MINI_BAR_X          16
#define MINI_BAR_Y          610
#define MINI_BAR_W          448
#define MINI_BAR_H          58
#define MINI_ART_SZ         40
#define MINI_PROG_W         412

#define BROWSE_LIST_Y       188
#define BROWSE_LIST_H_FULL  476   /* y=188..664 clears bottom nav y=674 */
#define BROWSE_LIST_H_MINI  414   /* y=188..602 clears mini-player y=610 */

#define WPS_PROG_W          416

#define HOME_ITEMS          8
#define QUEUE_POOL_SIZE     10
#define QUEUE_ROW_H         60
#define QUEUE_ROW_STEP      68
#define QUEUE_MAX_ITEMS     2048

enum {
    NAV_MUSIC   = 0,
    NAV_ARTISTS = 1,
    NAV_LIBRARY = 2,
    NAV_FOLDERS = 3,
    NAV_COUNT   = 4,
};

enum {
    DRILL_NONE   = 0,
    DRILL_ARTIST = 1,
    DRILL_ALBUM  = 2,
    DRILL_FOLDER = 3,
};

/* ----------------------------------------------------------- data types */

typedef struct {
    int  y;       /* top Y in scroll container */
    int  id;      /* >=0 item index (track or group), -1 for section header */
    char letter;  /* 'A'..'Z' or '#' */
} vlist_entry_t;

typedef struct {
    lv_obj_t * row;
    lv_obj_t * eq_icon;
    lv_obj_t * title;
    lv_obj_t * sub;
    lv_obj_t * right;
    lv_obj_t * chevron;
    int        bound_id;
    int        bound_entry;
} row_slot_t;

typedef struct {
    lv_obj_t * box;
    lv_obj_t * lbl;
    lv_obj_t * line;
} sec_slot_t;

typedef struct {
    char name[192];
    int  count;
    char initial;
} group_t;

typedef struct {
    char name[SHELF_ARTIST_NAME_MAX];
    int  track;
} artist_pair_t;

typedef struct {
    lv_obj_t * row;
    lv_obj_t * eq_icon;
    lv_obj_t * num;
    lv_obj_t * title;
    lv_obj_t * artist;
    lv_obj_t * rm_btn;
    int        bound_qpos;
} queue_slot_t;

typedef struct {
    lv_obj_t * root;
    lv_obj_t * outer_ring;
    lv_obj_t * mid_ring;
    lv_obj_t * inner_disc;
    lv_obj_t * note_icon;
    lv_obj_t * glyph;
} vinyl_art_t;

/* ----------------------------------------------------------- static state */

static lv_obj_t * g_parent_page;

static shelf_audio_track_t * g_tracks;
static int                   g_track_count;
static int                   g_list_state; /* 0 unknown, 1 missing, 2 empty, 3 loaded */
static int                   g_loaded_total;
static bool                  g_was_scanning;
static int                   g_highlight = -1;
static int                   g_last_state = -1;
static char                  g_last_mode[16];
static uint64_t              g_duration_ms;

/* Cover buffers (decoded through shelf_image_decode_cover bilinear + Bayer) */
static char           g_cover_track[800];
static char           g_embed_cover_path[900];
static unsigned       g_embed_cover_seq;
static char           g_cover_path_src[900];
static bool           g_cover_pixels_mode;
static bool           g_cover_valid;
static uint16_t *     g_cover_pixels;       /* 320x320 WPS */
static lv_image_dsc_t g_cover_dsc;
static uint16_t *     g_hero_cover_pixels;  /* 112x112 Hero */
static lv_image_dsc_t g_hero_cover_dsc;
static uint16_t *     g_mini_cover_pixels;  /* 40x40 Mini-Player */
static lv_image_dsc_t g_mini_cover_dsc;

#ifdef HOST_PREVIEW
static int g_preview_style = -1;
#endif

static group_t * g_artist_groups;
static int       g_artist_group_count;

/* Lyrics state */
static char           g_lyrics_track_key[800];
static shelf_lyrics_t g_lyrics;

/* Drag-scrubbing shared state (Hero + WPS) */
static bool     g_scrub_active;
static bool     g_scrub_is_wps;
static uint64_t g_scrub_ms;

/* Light Home page */
static lv_obj_t *         g_home_page;
static lv_obj_t *         g_home_scroll;
static lv_obj_t *         g_home_appbar;
static lv_obj_t *         g_home_hero;
static lv_obj_t *         g_home_hero_cover;
static lv_obj_t *         g_home_hero_img;
static vinyl_art_t        g_home_hero_vinyl;
static lv_obj_t *         g_home_hero_badge_dot;
static lv_obj_t *         g_home_hero_badge_lbl;
static lv_obj_t *         g_home_hero_title;
static lv_obj_t *         g_home_hero_artist;
static lv_obj_t *         g_home_hero_play_icon;
static lv_obj_t *         g_home_hero_progress;
static lv_obj_t *         g_home_hero_thumb;
static lv_obj_t *         g_home_hero_time;
static lv_obj_t *         g_home_like;
static lv_obj_t *         g_home_shuffle;
static lv_obj_t *         g_home_bar_title;
static lv_obj_t *         g_home_bar_play;
static lv_obj_t *         g_artist_heading;
static lv_obj_t *         g_album_heading;
static lv_obj_t *         g_home_artists_row;
static lv_obj_t *         g_home_albums_row;
static shelf_bottom_nav_t g_bottom_nav;
static bool               g_home_appbar_shown;
static int                g_home_current = -1;
static int                g_home_playing = -1;
static int                g_home_last_shuffled = -1;
static int                g_home_last_prog_w = -1;
static uint64_t           g_home_last_time_sec = (uint64_t) -1;
static char               g_home_title_cache[256];
static char               g_home_hero_cover_key[1024];
static char               g_home_hero_cover_src[1024];

/* Live Rescan progress pill */
static lv_obj_t * g_scan_pill;
static lv_obj_t * g_scan_pill_lbl;
static int        g_scan_last_found = -1;
static bool       g_scan_pill_shown;

/* Porcelain Mini-Player bar on Browse tabs */
static lv_obj_t * g_mini_bar;
static lv_obj_t * g_mini_cover_box;
static lv_obj_t * g_mini_cover_img;
static lv_obj_t * g_mini_note_icon;
static lv_obj_t * g_mini_title;
static lv_obj_t * g_mini_artist;
static lv_obj_t * g_mini_play_icon;
static lv_obj_t * g_mini_prog_fill;
static bool       g_mini_visible;
static int        g_mini_last_track = -2;
static int        g_mini_last_playing = -1;
static int        g_mini_last_pw = -1;
static char       g_mini_title_cache[256];
static char       g_mini_cover_key[1024];
static char       g_mini_cover_src[1024];

/* Home card caches */
static char g_home_album_names[HOME_ITEMS][192];
static char g_home_album_artists[HOME_ITEMS][192];
static char g_home_artist_names[HOME_ITEMS][SHELF_ARTIST_NAME_MAX];
static int  g_home_album_count;
static int  g_home_artist_count;
static char g_recent[HOME_ITEMS][SHELF_AUDIO_PATH_LEN];
static int  g_artist_tracks[HOME_ITEMS];
static int  g_album_tracks[HOME_ITEMS];
static bool g_showing_recent;

/* Browse page (Artists / Library / Folders + Drill-down + A-Z scrubber) */
static struct {
    int               tab;
    int               drill_mode; /* DRILL_NONE / DRILL_ARTIST / DRILL_ALBUM / DRILL_FOLDER */
    int               folder;
    char              filter_artist[192];
    char              filter_album[192];
    int               count;
    int *             matches;
    vlist_entry_t *   entries;
    int               entry_count;
    int               letter_y[27];
    uint32_t          mask;
    bool              has_index;
    int               last_sy;
    lv_obj_t *        page;
    lv_obj_t *        top_hdr;
    lv_obj_t *        title;
    lv_obj_t *        rescan_btn;
    lv_obj_t *        drill_hdr;
    lv_obj_t *        drill_title;
    lv_obj_t *        drill_count;
    lv_obj_t *        search;
    lv_obj_t *        list;
    lv_obj_t *        spacer;
    lv_obj_t *        empty;
    row_slot_t        rows[ROW_POOL_SIZE];
    sec_slot_t        secs[SEC_POOL_SIZE];
    shelf_index_bar_t index_bar;
} browse;

/* Full-screen Warm Obsidian WPS */
static lv_obj_t *  g_wps_root;
static lv_obj_t *  g_wps_cover;
static lv_obj_t *  g_wps_cover_img;
static vinyl_art_t g_wps_vinyl;
static lv_obj_t *  g_wps_format_pill;
static lv_obj_t *  g_wps_format_dot;
static lv_obj_t *  g_wps_format_lbl;
static lv_obj_t *  g_wps_sleep_btn;
static lv_obj_t *  g_wps_sleep_icon;
static lv_obj_t *  g_wps_sleep_pill;
static lv_obj_t *  g_wps_sleep_pill_lbl;
static lv_obj_t *  g_wps_title;
static lv_obj_t *  g_wps_artist;
static lv_obj_t *  g_wps_lyrics_panel;
static lv_obj_t *  g_wps_lyrics_labels[LYRIC_SLOTS];
static lv_obj_t *  g_wps_lyrics_msg;
static lv_obj_t *  g_wps_play_icon;
static lv_obj_t *  g_wps_mode_icon;
static lv_obj_t *  g_wps_lyrics_icon;
static lv_obj_t *  g_wps_progress_fill;
static lv_obj_t *  g_wps_progress_knob;
static lv_obj_t *  g_wps_elapsed;
static lv_obj_t *  g_wps_total;
static lv_obj_t *  g_wps_back_btn;
static lv_obj_t *  g_wps_queue_btn;
static bool        g_wps_open;
static bool        g_wps_lyrics_mode;
static bool        g_wps_marquee_on;
static int         g_wps_layout;
static char        g_wps_last_title[256];
static char        g_wps_last_artist[256];
static char        g_wps_last_badge[96];
static int         g_wps_last_hires = -1;
static char        g_wps_last_cover_key[1024];
static int         g_wps_last_pw = -1;
static uint64_t    g_wps_last_pos_sec = (uint64_t) -1;
static uint64_t    g_wps_last_dur_sec = (uint64_t) -1;
static int         g_wps_last_playing = -1;
static char        g_wps_last_mode[16];
static int         g_wps_last_lyr_active = -3;
static int         g_wps_last_lyr_count = -1;
static int         g_wps_last_lyr_stopped = -1;
static char        g_wps_last_sleep[48];
static int         g_wps_last_sleep_on = -1;

/* Virtualized Queue Bottom Sheet */
static lv_obj_t *   g_queue_sheet;
static lv_obj_t *   g_queue_card;
static lv_obj_t *   g_queue_list;
static lv_obj_t *   g_queue_spacer;
static lv_obj_t *   g_queue_empty;
static lv_obj_t *   g_queue_count_label;
static lv_obj_t *   g_queue_clear_btn;
static lv_obj_t *   g_queue_confirm;
static queue_slot_t g_queue_pool[QUEUE_POOL_SIZE];
static int *        g_queue_items;
static int          g_queue_count;
static int          g_queue_first = -1;
static bool         g_queue_sheet_open;
static int          g_queue_last_count = -1;
static int          g_queue_last_qpos = -1;
static int          g_queue_last_state = -1;
static int          g_queue_last_track = -1;

/* Transient sheets & modals (created on demand, freed on dismiss) */
static lv_obj_t *     g_sleep_sheet;
static lv_obj_t *     g_sleep_chips[6];
static shelf_switch_t g_sleep_shutdown_sw;
static bool           g_sleep_shutdown_pref;

static lv_obj_t * g_signal_sheet;

static lv_obj_t * g_track_sheet;
static int        g_track_sheet_idx = -1;
static lv_obj_t * g_track_detail_modal;

/* Lightweight local toast */
static lv_obj_t *   g_toast_box;
static lv_obj_t *   g_toast_lbl;
static lv_timer_t * g_toast_timer;

/* Forward declarations */
static void open_wps(void);
static void close_wps(void);
static void wps_build(void);
static void wps_update(const shelf_audio_state_t * st, bool have_track);
static void wps_sync_cover(void);
static void wps_sync_marquee(void);
static void queue_build(void);
static void queue_open(void);
static void queue_close(void);
static void queue_refresh(void);
static void home_build_library_rows(void);
static void build_artist_groups(void);
static void browse_filter(void);
static void browse_render(bool force);
static void browse_select(int tab);
static void browse_open_artist(const char * artist_name);
static void browse_open_album(const char * album_name, const char * album_artist);
static void browse_update_layout_for_mini(void);
static void home_update_hero(const shelf_audio_state_t * st, bool have_track);
static void mini_update(const shelf_audio_state_t * st, bool have_track);
static void hero_sync_cover(void);
static void mini_sync_cover(void);
static void home_light_scroll_cb(lv_event_t * e);
static void build_home_page_light(lv_obj_t * parent);
static void open_wps_cb(lv_event_t * e);
static void queue_open_cb(lv_event_t * e);
static void queue_load_all_cb(lv_event_t * e);
static void queue_row_play_cb(lv_event_t * e);
static void queue_row_remove_cb(lv_event_t * e);
static void sleep_sheet_open(void);
static void sleep_sheet_close(void);
static void signal_sheet_open(void);
static void signal_sheet_close(void);
static void track_sheet_open(int lib_idx);
static void track_sheet_close(void);
static void track_detail_close(void);
static bool music_back_handler(void);

/* ----------------------------------------------------------- helpers */

static void set_font(lv_obj_t * label, lv_font_t * font)
{
    if (label && font) lv_obj_set_style_text_font(label, font, 0);
}

static void first_glyph(const char * s, char out[8])
{
    memset(out, 0, 8);
    if (!s || !s[0]) { out[0] = '?'; return; }
    unsigned char c = (unsigned char) s[0];
    int n = 1;
    if (c >= 0xF0) n = 4;
    else if (c >= 0xE0) n = 3;
    else if (c >= 0xC0) n = 2;
    int i = 0;
    while (i < n && s[i] && i < 7) { out[i] = s[i]; i++; }
}

/* Curated matte acoustic ceramic colors — solid flat tones, ZERO RGB565 banding */
static uint32_t ceramic_color(const char * name, int salt)
{
    static const uint32_t palette[] = {
        0xC84B31, 0x2A7B6F, 0x4A5D78, 0x9C6B3B, 0x7D4E57,
        0x536B5E, 0x8A5A44, 0x5D556B, 0x3E6B89, 0x6E5D4F,
    };
    unsigned h = (unsigned) salt * 131u;
    if (name) {
        for (const unsigned char * p = (const unsigned char *) name; *p; p++)
            h = h * 33u + *p;
    }
    return palette[h % (sizeof(palette) / sizeof(palette[0]))];
}

static int alpha_name_cmp(const char * a, const char * b)
{
    int sa = shelf_index_slot_for_char(shelf_pinyin_initial(a));
    int sb = shelf_index_slot_for_char(shelf_pinyin_initial(b));
    if (sa != sb) return sa - sb;
    int c = strcasecmp(a ? a : "", b ? b : "");
    if (c) return c;
    return strcmp(a ? a : "", b ? b : "");
}

/* ----------------------------------------------------------- local toast */

static void toast_timer_cb(lv_timer_t * t)
{
    (void) t;
    if (g_toast_timer) {
        lv_timer_delete(g_toast_timer);
        g_toast_timer = NULL;
    }
    if (g_toast_box && lv_obj_is_valid(g_toast_box)) {
        lv_obj_add_flag(g_toast_box, LV_OBJ_FLAG_HIDDEN);
    }
}

static void music_show_toast(const char * text)
{
    if (!g_parent_page || !text || !text[0]) return;
    if (!g_toast_box || !lv_obj_is_valid(g_toast_box)) {
        g_toast_box = shelf_ui_box(g_parent_page, 0, 52, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_clear_flag(g_toast_box, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(g_toast_box, lv_color_hex(SHELF_COL_INK_PILL), 0);
        lv_obj_set_style_bg_opa(g_toast_box, 244, 0);
        lv_obj_set_style_radius(g_toast_box, SHELF_RAD_PILL, 0);
        lv_obj_set_style_border_width(g_toast_box, 1, 0);
        lv_obj_set_style_border_color(g_toast_box, lv_color_hex(SHELF_DARK_OUTLINE), 0);
        lv_obj_set_style_pad_hor(g_toast_box, 20, 0);
        lv_obj_set_style_pad_ver(g_toast_box, 10, 0);
        g_toast_lbl = shelf_ui_label(g_toast_box, text, SHELF_FONT_BODY, SHELF_COL_ON_INK_PILL);
        lv_label_set_long_mode(g_toast_lbl, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_max_width(g_toast_lbl, 360, 0);
    } else {
        lv_label_set_text(g_toast_lbl, text);
    }
    lv_obj_remove_flag(g_toast_box, LV_OBJ_FLAG_HIDDEN);
    lv_obj_align(g_toast_box, LV_ALIGN_TOP_MID, 0, 52);
    lv_obj_move_foreground(g_toast_box);

    if (g_toast_timer) {
        lv_timer_reset(g_toast_timer);
    } else {
        g_toast_timer = lv_timer_create(toast_timer_cb, 1800, NULL);
    }
}

/* ------------------------------------------- Crisp Geometric Vector Vinyl */

static void vinyl_art_layout(vinyl_art_t * v, int w, int h)
{
    if (!v || !v->root) return;
    int s = (w < h) ? w : h;
    lv_obj_set_size(v->root, w, h);

    if (v->outer_ring) {
        int d1 = (s * 82) / 100;
        if (d1 < 24) d1 = 24;
        lv_obj_set_size(v->outer_ring, d1, d1);
        lv_obj_set_style_radius(v->outer_ring, d1 / 2, 0);
        lv_obj_center(v->outer_ring);
    }
    if (v->mid_ring) {
        int d2 = (s * 60) / 100;
        if (d2 < 16) d2 = 16;
        lv_obj_set_size(v->mid_ring, d2, d2);
        lv_obj_set_style_radius(v->mid_ring, d2 / 2, 0);
        lv_obj_center(v->mid_ring);
    }
    if (v->inner_disc) {
        int d3 = (s * 38) / 100;
        if (d3 < 12) d3 = 12;
        lv_obj_set_size(v->inner_disc, d3, d3);
        lv_obj_set_style_radius(v->inner_disc, d3 / 2, 0);
        lv_obj_center(v->inner_disc);
    }
    if (v->note_icon) {
        int isz = (s >= 220) ? 48 : (s >= 160) ? 40 : (s >= 100) ? 26 : 20;
        lv_obj_set_size(v->note_icon, isz, isz);
        lv_obj_center(v->note_icon);
    }
    if (v->glyph) {
        lv_font_t * f = (s >= 220) ? SHELF_FONT_DISPLAY :
                        (s >= 100) ? SHELF_FONT_TITLE_MD : SHELF_FONT_BODY_LG;
        set_font(v->glyph, f);
        lv_obj_center(v->glyph);
    }
}

static void vinyl_art_create(vinyl_art_t * v, lv_obj_t * parent, int size)
{
    memset(v, 0, sizeof(*v));
    v->root = shelf_ui_box(parent, 0, 0, size, size);
    lv_obj_clear_flag(v->root, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(v->root, lv_color_hex(0x22201E), 0);
    lv_obj_set_style_bg_opa(v->root, LV_OPA_COVER, 0);

    v->outer_ring = shelf_ui_box(v->root, 0, 0, size, size);
    lv_obj_clear_flag(v->outer_ring, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(v->outer_ring, lv_color_hex(0x181715), 0);
    lv_obj_set_style_bg_opa(v->outer_ring, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(v->outer_ring, 1, 0);
    lv_obj_set_style_border_color(v->outer_ring, lv_color_hex(0x3B3733), 0);

    v->mid_ring = shelf_ui_box(v->root, 0, 0, size, size);
    lv_obj_clear_flag(v->mid_ring, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(v->mid_ring, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(v->mid_ring, 1, 0);
    lv_obj_set_style_border_color(v->mid_ring, lv_color_hex(0x2C2926), 0);

    v->inner_disc = shelf_ui_box(v->root, 0, 0, size, size);
    lv_obj_clear_flag(v->inner_disc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(v->inner_disc, lv_color_hex(0x302420), 0);
    lv_obj_set_style_bg_opa(v->inner_disc, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(v->inner_disc, 1, 0);
    lv_obj_set_style_border_color(v->inner_disc, lv_color_hex(0x523B33), 0);

    /* Bundled 48x48 music_note icon avoids missing U+266A tofu in ui.ttf */
    v->note_icon = shelf_ui_icon(v->root, "music_note", 0, 0,
                                 size >= 220 ? 48 : 26, SHELF_DARK_ON_SURFACE);
    lv_obj_clear_flag(v->note_icon, LV_OBJ_FLAG_CLICKABLE);

    v->glyph = shelf_ui_label(v->root, "",
                              size >= 220 ? SHELF_FONT_DISPLAY : SHELF_FONT_TITLE_MD,
                              SHELF_DARK_ON_SURFACE);
    lv_obj_clear_flag(v->glyph, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(v->glyph, LV_OBJ_FLAG_HIDDEN);

    vinyl_art_layout(v, size, size);
}

static void vinyl_art_set_theme(vinyl_art_t * v, bool have_track, const char * title)
{
    if (!v || !v->root) return;
    if (!have_track || !title || !title[0]) {
        lv_obj_set_style_bg_color(v->root, lv_color_hex(0x22201E), 0);
        if (v->inner_disc) {
            lv_obj_set_style_bg_color(v->inner_disc, lv_color_hex(0x302420), 0);
            lv_obj_set_style_border_color(v->inner_disc, lv_color_hex(0x523B33), 0);
        }
        if (v->note_icon) {
            lv_obj_set_style_image_recolor(v->note_icon, lv_color_hex(SHELF_DARK_ON_SURFACE), 0);
            lv_obj_remove_flag(v->note_icon, LV_OBJ_FLAG_HIDDEN);
        }
        if (v->glyph) lv_obj_add_flag(v->glyph, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    uint32_t acc = ceramic_color(title, 7);
    uint32_t bg = shelf_color_mix_hex(acc, SHELF_DARK_SURFACE_LOW, 24);
    uint32_t label_bg = shelf_color_mix_hex(acc, SHELF_DARK_CANVAS, 55);
    uint32_t label_rim = shelf_color_mix_hex(acc, 0xFFFFFF, 72);
    lv_obj_set_style_bg_color(v->root, lv_color_hex(bg), 0);
    if (v->inner_disc) {
        lv_obj_set_style_bg_color(v->inner_disc, lv_color_hex(label_bg), 0);
        lv_obj_set_style_border_color(v->inner_disc, lv_color_hex(label_rim), 0);
    }
    if (v->note_icon) lv_obj_add_flag(v->note_icon, LV_OBJ_FLAG_HIDDEN);
    if (v->glyph) {
        char g[8];
        first_glyph(title, g);
        lv_label_set_text(v->glyph, g);
        lv_obj_remove_flag(v->glyph, LV_OBJ_FLAG_HIDDEN);
    }
}

/* ----------------------------------------------------------- vlist helpers */

static int vlist_find_first(const vlist_entry_t * entries, int count, int scroll_y)
{
    if (!entries || count <= 0) return 0;
    int lo = 0, hi = count - 1, ans = 0;
    while (lo <= hi) {
        int mid = lo + (hi - lo) / 2;
        if (entries[mid].y <= scroll_y) {
            ans = mid;
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    if (ans > 0 && entries[ans - 1].y + ROW_STEP > scroll_y) ans--;
    return ans;
}

static int vlist_target_y_for_slot(const int letter_y[27], int slot)
{
    if (slot < 0) slot = 0;
    if (slot > 26) slot = 26;
    if (letter_y[slot] >= 0) return letter_y[slot];
    for (int i = slot + 1; i < 27; i++) {
        if (letter_y[i] >= 0) return letter_y[i];
    }
    for (int i = slot - 1; i >= 0; i--) {
        if (letter_y[i] >= 0) return letter_y[i];
    }
    return -1;
}

static void init_sec_slot(sec_slot_t * slot, lv_obj_t * parent, int w)
{
    slot->box = shelf_ui_box(parent, 0, 0, w, SEC_H);
    lv_obj_clear_flag(slot->box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(slot->box, LV_OBJ_FLAG_HIDDEN);

    slot->lbl = shelf_ui_label(slot->box, "A", SHELF_FONT_BODY, SHELF_COL_PRIMARY);
    lv_obj_set_pos(slot->lbl, 4, 6);

    slot->line = shelf_ui_divider(slot->box, 26, 15, w - 30, false);
}

static void resize_sec_pool(sec_slot_t * pool, int w)
{
    for (int i = 0; i < SEC_POOL_SIZE; i++) {
        if (!pool[i].box) continue;
        lv_obj_set_width(pool[i].box, w);
        if (pool[i].line) lv_obj_set_width(pool[i].line, w > 34 ? w - 30 : 4);
    }
}

static void init_music_row_slot(row_slot_t * slot, lv_obj_t * parent, int w,
                                lv_event_cb_t click_cb, lv_event_cb_t long_cb,
                                void * user_data)
{
    memset(slot, 0, sizeof(*slot));
    slot->bound_id = -1;
    slot->bound_entry = -1;

    slot->row = shelf_ui_box(parent, 0, 0, w, ROW_H);
    lv_obj_add_style(slot->row, &g_shelf_styles.card_sm, 0);
    lv_obj_add_style(slot->row, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_flag(slot->row, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(slot->row, LV_OBJ_FLAG_GESTURE_BUBBLE);
    if (click_cb) lv_obj_add_event_cb(slot->row, click_cb, LV_EVENT_SHORT_CLICKED, user_data);
    if (long_cb) lv_obj_add_event_cb(slot->row, long_cb, LV_EVENT_LONG_PRESSED, user_data);

    slot->eq_icon = shelf_ui_icon(slot->row, "equalizer", 14, 21, 22, SHELF_COL_PRIMARY);
    lv_obj_add_flag(slot->eq_icon, LV_OBJ_FLAG_HIDDEN);

    slot->title = shelf_ui_label(slot->row, "", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_label_set_long_mode(slot->title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(slot->title, 18, 9);
    lv_obj_set_size(slot->title, w - 92, 24);

    slot->sub = shelf_ui_label(slot->row, "", SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_VARIANT);
    lv_label_set_long_mode(slot->sub, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(slot->sub, 18, 36);
    lv_obj_set_size(slot->sub, w - 92, 20);

    slot->right = shelf_ui_label(slot->row, "", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_style_text_align(slot->right, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(slot->right, w - 74, 24);
    lv_obj_set_size(slot->right, 58, 18);

    slot->chevron = shelf_ui_icon(slot->row, "chevron_right", w - 32, 22, 20,
                                  SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_add_flag(slot->chevron, LV_OBJ_FLAG_HIDDEN);
}

static void layout_music_row_slot(row_slot_t * slot, int w, bool show_eq,
                                  bool show_chevron, bool active)
{
    lv_obj_set_width(slot->row, w);
    lv_obj_set_style_bg_color(slot->row,
        lv_color_hex(active ? SHELF_COL_ROW_SEL_WARM : SHELF_COL_SURFACE_CARD), 0);
    lv_obj_set_style_border_color(slot->row,
        lv_color_hex(active ? SHELF_COL_PRIMARY : SHELF_COL_OUTLINE_SUBTLE), 0);

    int tx = 18;
    if (show_eq) {
        lv_obj_remove_flag(slot->eq_icon, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_image_recolor(slot->eq_icon, lv_color_hex(SHELF_COL_PRIMARY), 0);
        tx = 44;
    } else {
        lv_obj_add_flag(slot->eq_icon, LV_OBJ_FLAG_HIDDEN);
    }

    int right_reserve = show_chevron ? 42 : 76;
    int tw = w - tx - right_reserve;
    if (tw < 80) tw = 80;

    lv_obj_set_pos(slot->title, tx, 9);
    lv_obj_set_width(slot->title, tw);
    lv_obj_set_style_text_color(slot->title,
        lv_color_hex(active ? SHELF_COL_PRIMARY : SHELF_COL_ON_SURFACE), 0);

    lv_obj_set_pos(slot->sub, tx, 36);
    lv_obj_set_width(slot->sub, tw);

    if (show_chevron) {
        lv_obj_remove_flag(slot->chevron, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(slot->chevron, w - 32, 22);
        lv_obj_add_flag(slot->right, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(slot->chevron, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(slot->right, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(slot->right, w - 72, 24);
        lv_obj_set_width(slot->right, 56);
    }
}

/* ----------------------------------------------------------- track metadata */

static const char * track_album_artist(const shelf_audio_track_t * t)
{
    if (t->album_artist[0]) return t->album_artist;
    if (t->artist[0]) return t->artist;
    return "未知艺人";
}

static const char * track_album_name(const shelf_audio_track_t * t)
{
    return t->album[0] ? t->album : "未知专辑";
}

static const char * track_artist_name(const shelf_audio_track_t * t)
{
    return t->artist[0] ? t->artist : "未知艺人";
}

static int track_split_artists(const shelf_audio_track_t * t,
                               char out[][SHELF_ARTIST_NAME_MAX])
{
    const char * base = track_artist_name(t);
    unsigned seps = shelf_artist_split_artists() ? shelf_artist_separators() : 0;
    int n = seps ? shelf_artist_split_names(base, seps, out, SHELF_ARTIST_PARTS_MAX) : 0;
    if (n <= 0) {
        snprintf(out[0], SHELF_ARTIST_NAME_MAX, "%s", base);
        return 1;
    }
    return n;
}

static bool track_matches_artist(const shelf_audio_track_t * t, const char * name)
{
    char names[SHELF_ARTIST_PARTS_MAX][SHELF_ARTIST_NAME_MAX];
    int n = track_split_artists(t, names);
    for (int i = 0; i < n; i++) {
        if (strcasecmp(names[i], name) == 0) return true;
    }
    return false;
}

static int artist_pair_cmp(const void * a, const void * b)
{
    const artist_pair_t * x = (const artist_pair_t *) a;
    const artist_pair_t * y = (const artist_pair_t *) b;
    int c = alpha_name_cmp(x->name, y->name);
    if (c) return c;
    return x->track - y->track;
}

static int track_idx_alpha_cmp(const void * a, const void * b)
{
    int ia = *(const int *) a;
    int ib = *(const int *) b;
    if (!g_tracks || ia < 0 || ib < 0 || ia >= g_track_count || ib >= g_track_count)
        return ia - ib;
    int c = alpha_name_cmp(g_tracks[ia].title, g_tracks[ib].title);
    if (c) return c;
    return ia - ib;
}

static void build_artist_groups(void)
{
    free(g_artist_groups);
    g_artist_groups = NULL;
    g_artist_group_count = 0;
    if (!g_tracks || g_track_count <= 0) return;

    artist_pair_t * pairs = NULL;
    int pc = 0, cap = 0;
    for (int i = 0; i < g_track_count; i++) {
        char names[SHELF_ARTIST_PARTS_MAX][SHELF_ARTIST_NAME_MAX];
        int n = track_split_artists(&g_tracks[i], names);
        for (int k = 0; k < n; k++) {
            if (pc == cap) {
                int ncap = cap ? cap * 2 : 64;
                artist_pair_t * grown = (artist_pair_t *)
                    realloc(pairs, (size_t) ncap * sizeof(*grown));
                if (!grown) { n = 0; break; }
                pairs = grown;
                cap = ncap;
            }
            snprintf(pairs[pc].name, sizeof(pairs[pc].name), "%.*s",
                     (int) sizeof(pairs[pc].name) - 1, names[k]);
            pairs[pc].track = i;
            pc++;
        }
    }
    if (pc > 0 && pairs) {
        qsort(pairs, (size_t) pc, sizeof(pairs[0]), artist_pair_cmp);
        g_artist_groups = (group_t *) malloc((size_t) pc * sizeof(group_t));
        if (g_artist_groups) {
            int i = 0;
            while (i < pc) {
                int j = i + 1;
                while (j < pc && strcasecmp(pairs[j].name, pairs[i].name) == 0) j++;
                group_t * grp = &g_artist_groups[g_artist_group_count++];
                memset(grp, 0, sizeof(*grp));
                snprintf(grp->name, sizeof(grp->name), "%s", pairs[i].name);
                grp->count = j - i;
                grp->initial = shelf_pinyin_initial(pairs[i].name);
                i = j;
            }
        }
    }
    free(pairs);
}

static int build_vlist_entries(const int * ids, int count, bool is_group,
                               bool with_headers,
                               vlist_entry_t ** out_entries,
                               int letter_y[27], uint32_t * out_mask,
                               int * out_total_h)
{
    for (int i = 0; i < 27; i++) letter_y[i] = -1;
    *out_mask = 0;
    *out_total_h = 0;
    free(*out_entries);
    *out_entries = NULL;
    if (count <= 0) return 0;

    int cap = count + (with_headers ? 27 : 0);
    vlist_entry_t * arr = (vlist_entry_t *) malloc((size_t) cap * sizeof(vlist_entry_t));
    if (!arr) return 0;

    int n = 0;
    int y = 0;
    char cur_letter = 0;

    for (int i = 0; i < count; i++) {
        int id = ids ? ids[i] : i;
        const char * name = "";
        if (is_group) {
            if (g_artist_groups && id >= 0 && id < g_artist_group_count)
                name = g_artist_groups[id].name;
        } else {
            if (g_tracks && id >= 0 && id < g_track_count)
                name = g_tracks[id].title;
        }
        char letter = shelf_pinyin_initial(name);
        int slot = shelf_index_slot_for_char(letter);

        if (with_headers && letter != cur_letter) {
            cur_letter = letter;
            if (n > 0) y += 4;
            if (letter_y[slot] < 0) letter_y[slot] = y;
            *out_mask |= (1u << slot);
            arr[n].y = y;
            arr[n].id = -1;
            arr[n].letter = letter;
            n++;
            y += SEC_H;
        } else if (!with_headers) {
            if (letter_y[slot] < 0) letter_y[slot] = y;
            *out_mask |= (1u << slot);
        }

        arr[n].y = y;
        arr[n].id = id;
        arr[n].letter = letter;
        n++;
        y += ROW_STEP;
    }

    *out_entries = arr;
    *out_total_h = y > 8 ? y + 16 : 0;
    return n;
}

/* ----------------------------------------------------------- transport & scrub */

static void play_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_audio_command("toggle");
}

static void prev_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_audio_command("prev");
}

static void next_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_audio_command("next");
}

static const char * mode_next(const char * mode)
{
    if (strcmp(mode, "repeat_all") == 0) return "sequential";
    if (strcmp(mode, "sequential") == 0) return "repeat_one";
    if (strcmp(mode, "repeat_one") == 0) return "shuffle";
    return "repeat_all";
}

static void mode_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    const char * cur = g_last_mode[0] ? g_last_mode : "repeat_all";
    shelf_audio_command("set_mode %s", mode_next(cur));
}

static void apply_scrub_visual(bool is_wps, int x, int width, uint64_t ms)
{
    char tbuf[32];
    shelf_audio_format_time(ms, tbuf, sizeof(tbuf));

    if (is_wps) {
        int pw = (width > 0) ? (x * WPS_PROG_W / width) : 0;
        if (pw < 0) pw = 0;
        if (pw > WPS_PROG_W) pw = WPS_PROG_W;
        if (g_wps_progress_fill) lv_obj_set_width(g_wps_progress_fill, pw);
        if (g_wps_progress_knob) {
            int kx = pw - 6;
            if (kx < 0) kx = 0;
            if (kx > WPS_PROG_W - 12) kx = WPS_PROG_W - 12;
            lv_obj_set_x(g_wps_progress_knob, kx);
        }
        if (g_wps_elapsed) lv_label_set_text(g_wps_elapsed, tbuf);
        g_wps_last_pw = pw;
        g_wps_last_pos_sec = ms / 1000u;
    } else {
        int pw = (width > 0) ? (x * HOME_HERO_PROG_W / width) : 0;
        if (pw < 0) pw = 0;
        if (pw > HOME_HERO_PROG_W) pw = HOME_HERO_PROG_W;
        if (g_home_hero_progress) lv_obj_set_width(g_home_hero_progress, pw);
        if (g_home_hero_thumb) {
            int kx = pw - 5;
            if (kx < 0) kx = 0;
            if (kx > HOME_HERO_PROG_W - 10) kx = HOME_HERO_PROG_W - 10;
            lv_obj_set_x(g_home_hero_thumb, kx);
        }
        if (g_home_hero_time) lv_label_set_text(g_home_hero_time, tbuf);
        g_home_last_prog_w = pw;
        g_home_last_time_sec = ms / 1000u;
    }
}

/* Unified tap + continuous finger drag scrubber for Hero and WPS */
static void progress_scrub_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    lv_event_code_t code = lv_event_get_code(e);
    bool is_wps = (lv_event_get_user_data(e) != NULL);

    if (code == LV_EVENT_PRESS_LOST) {
        g_scrub_active = false;
        return;
    }
    if (g_duration_ms == 0 || g_last_state == SHELF_AUDIO_STOPPED) {
        g_scrub_active = false;
        return;
    }

    lv_obj_t * hit = lv_event_get_current_target(e);
    int width = lv_obj_get_width(hit);
    if (width <= 0) return;

    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) {
        lv_indev_t * indev = lv_indev_active();
        if (!indev) return;
        lv_point_t p;
        lv_indev_get_point(indev, &p);
        lv_area_t area;
        lv_obj_get_coords(hit, &area);
        int x = (int) (p.x - area.x1);
        if (x < 0) x = 0;
        if (x > width) x = width;
        uint64_t ms = g_duration_ms * (uint64_t) x / (uint64_t) width;

        g_scrub_active = true;
        g_scrub_is_wps = is_wps;
        g_scrub_ms = ms;
        apply_scrub_visual(is_wps, x, width, ms);
    } else if (code == LV_EVENT_RELEASED) {
        if (g_scrub_active && g_scrub_is_wps == is_wps) {
            uint64_t target = g_scrub_ms;
            g_scrub_active = false;
            shelf_audio_command("seek %llu", (unsigned long long) target);
        }
    }
}

static void bind_scrubber_events(lv_obj_t * hit, bool is_wps)
{
    void * ud = is_wps ? (void *) (intptr_t) 1 : NULL;
    lv_obj_add_flag(hit, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(hit, LV_OBJ_FLAG_GESTURE_BUBBLE | LV_OBJ_FLAG_SCROLL_CHAIN);
    lv_obj_add_event_cb(hit, progress_scrub_cb, LV_EVENT_PRESSED, ud);
    lv_obj_add_event_cb(hit, progress_scrub_cb, LV_EVENT_PRESSING, ud);
    lv_obj_add_event_cb(hit, progress_scrub_cb, LV_EVENT_RELEASED, ud);
    lv_obj_add_event_cb(hit, progress_scrub_cb, LV_EVENT_PRESS_LOST, ud);
}

/* ------------------------------------------------------------- lyrics */

static void lyrics_clear_loaded(void)
{
    shelf_lyrics_free(&g_lyrics);
    g_lyrics_track_key[0] = '\0';
}

static bool lrc_base_path(const char * track_path, char * out, size_t size)
{
    if (!track_path || !track_path[0]) return false;
    const char * slash = strrchr(track_path, '/');
    const char * base = slash ? slash + 1 : track_path;
    const char * dot = strrchr(base, '.');
    size_t prefix = (dot && dot != base) ? (size_t) (dot - track_path) : strlen(track_path);
    if (prefix + 1 > size) return false;
    memcpy(out, track_path, prefix);
    out[prefix] = '\0';
    return true;
}

static void lyrics_load_for(const char * track_path, const char * title)
{
    const char * key = (track_path && track_path[0]) ? track_path : "";
    if (strcmp(key, g_lyrics_track_key) == 0) return;
    shelf_lyrics_free(&g_lyrics);
    snprintf(g_lyrics_track_key, sizeof(g_lyrics_track_key), "%s", key);
    g_wps_last_lyr_active = -3;
    g_wps_last_lyr_count = -1;
    g_wps_last_lyr_stopped = -1;
    if (!key[0]) return;
    if (shelf_lyrics_load(key, title, &g_lyrics)) {
        shelf_log("music UI: lyrics %d lines from %s", g_lyrics.count, g_lyrics.source);
    }
}

/* ------------------------------------------------------------- cover */

static void describe_pixels(lv_image_dsc_t * dsc, uint16_t * pixels, int w, int h)
{
    memset(dsc, 0, sizeof(*dsc));
    dsc->header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc->header.cf = LV_COLOR_FORMAT_RGB565;
    dsc->header.w = (uint32_t) w;
    dsc->header.h = (uint32_t) h;
    dsc->header.stride = (uint32_t) (w * 2);
    dsc->data_size = (uint32_t) (w * h * 2);
    dsc->data = (const uint8_t *) pixels;
}

/* Exact 8x8 integer box downsample from 320x320 RGB565 -> 40x40 Mini-Player art */
static uint16_t * downsample_320_to_40(const uint16_t * src)
{
    if (!src) return NULL;
    uint16_t * out = (uint16_t *) malloc(MINI_ART_SZ * MINI_ART_SZ * sizeof(uint16_t));
    if (!out) return NULL;
    for (int dy = 0; dy < MINI_ART_SZ; dy++) {
        for (int dx = 0; dx < MINI_ART_SZ; dx++) {
            uint32_t rs = 0, gs = 0, bs = 0;
            for (int oy = 0; oy < 8; oy++) {
                const uint16_t * row = src + (size_t) (dy * 8 + oy) * 320u + (size_t) (dx * 8);
                for (int ox = 0; ox < 8; ox++) {
                    uint16_t p = row[ox];
                    rs += (p >> 11) & 31u;
                    gs += (p >> 5) & 63u;
                    bs += p & 31u;
                }
            }
            uint32_t r = (rs + 32u) >> 6;
            uint32_t g = (gs + 32u) >> 6;
            uint32_t b = (bs + 32u) >> 6;
            out[dy * MINI_ART_SZ + dx] = (uint16_t) ((r << 11) | (g << 5) | b);
        }
    }
    return out;
}

static void free_cover_buffers(void)
{
    if (g_cover_pixels) {
        lv_image_cache_drop(&g_cover_dsc);
        free(g_cover_pixels);
        g_cover_pixels = NULL;
    }
    if (g_hero_cover_pixels) {
        lv_image_cache_drop(&g_hero_cover_dsc);
        free(g_hero_cover_pixels);
        g_hero_cover_pixels = NULL;
    }
    if (g_mini_cover_pixels) {
        lv_image_cache_drop(&g_mini_cover_dsc);
        free(g_mini_cover_pixels);
        g_mini_cover_pixels = NULL;
    }
}

static bool decode_cover_buffers(const char * path)
{
    /* Feeds directly through shelf_image_decode_cover() (RGB888 bilinear/box + 4x4 Bayer) */
    uint16_t * sq_px = NULL;
    uint16_t * hero_px = NULL;
    if (!shelf_image_decode_cover(path, 320, 320, &sq_px, NULL, NULL) || !sq_px)
        return false;

    if (!shelf_image_decode_cover(path, HOME_HERO_ART_SZ, HOME_HERO_ART_SZ,
                                  &hero_px, NULL, NULL)) {
        hero_px = NULL;
    }
    uint16_t * mini_px = downsample_320_to_40(sq_px);

    free_cover_buffers();
    g_cover_pixels = sq_px;
    describe_pixels(&g_cover_dsc, sq_px, 320, 320);

    if (hero_px) {
        g_hero_cover_pixels = hero_px;
        describe_pixels(&g_hero_cover_dsc, hero_px, HOME_HERO_ART_SZ, HOME_HERO_ART_SZ);
    }
    if (mini_px) {
        g_mini_cover_pixels = mini_px;
        describe_pixels(&g_mini_cover_dsc, mini_px, MINI_ART_SZ, MINI_ART_SZ);
    }
    return true;
}

static void unlink_embed_cover(void)
{
    if (g_embed_cover_path[0]) {
        unlink(g_embed_cover_path);
        g_embed_cover_path[0] = '\0';
    }
}

static bool write_embed_cover(const shelf_embedded_t * emb, char * out, size_t out_size)
{
    if (!emb || !emb->cover || emb->cover_size < 8) return false;
    bool png = emb->cover[0] == 0x89 && emb->cover[1] == 'P' &&
               emb->cover[2] == 'N' && emb->cover[3] == 'G';
    bool jpg = emb->cover[0] == 0xFF && emb->cover[1] == 0xD8 &&
               emb->cover[2] == 0xFF;
    if (!png && !jpg) return false;
    unlink_embed_cover();
    g_embed_cover_seq++;
    int n = snprintf(g_embed_cover_path, sizeof(g_embed_cover_path),
                     "/tmp/shelf-cover-%u.%s", g_embed_cover_seq, png ? "png" : "jpg");
    if (n <= 0 || (size_t) n >= sizeof(g_embed_cover_path)) {
        g_embed_cover_path[0] = '\0';
        return false;
    }
    FILE * f = fopen(g_embed_cover_path, "wb");
    if (!f) {
        g_embed_cover_path[0] = '\0';
        return false;
    }
    bool ok = fwrite(emb->cover, 1, emb->cover_size, f) == emb->cover_size;
    if (ok) ok = fflush(f) == 0;
    fclose(f);
    if (!ok) {
        unlink(g_embed_cover_path);
        g_embed_cover_path[0] = '\0';
        return false;
    }
    if (snprintf(out, out_size, "%s", g_embed_cover_path) >= (int) out_size)
        return false;
    return true;
}

static bool decode_cover_path(const char * path)
{
    if (decode_cover_buffers(path)) {
        g_cover_pixels_mode = true;
        g_cover_path_src[0] = '\0';
        return true;
    }
    const char * ext = strrchr(path, '.');
    bool jpeg = ext && (strcasecmp(ext, ".jpg") == 0 ||
                        strcasecmp(ext, ".jpeg") == 0);
    if (jpeg) {
        shelf_log("music UI: cannot decode cover %s", path);
        return false;
    }
    free_cover_buffers();
    g_cover_pixels_mode = false;
    snprintf(g_cover_path_src, sizeof(g_cover_path_src), "%s", path);
    return true;
}

static bool find_disk_cover(const char * key, char * found, size_t found_size)
{
    found[0] = '\0';
    char dir[768];
    const char * slash = strrchr(key, '/');
    if (slash) {
        size_t n = (size_t) (slash - key);
        if (n >= sizeof(dir)) n = sizeof(dir) - 1;
        memcpy(dir, key, n);
        dir[n] = '\0';
    } else {
        snprintf(dir, sizeof(dir), ".");
    }
    char base[800];
    if (lrc_base_path(key, base, sizeof(base))) {
        static const char * const side_ext[] = {
            ".jpg", ".jpeg", ".png", ".JPG", ".JPEG", ".PNG"
        };
        for (size_t i = 0; i < sizeof(side_ext) / sizeof(side_ext[0]); i++) {
            char full[820];
            if (snprintf(full, sizeof(full), "%s%s", base, side_ext[i]) >= (int) sizeof(full))
                continue;
            if (access(full, R_OK) == 0) {
                snprintf(found, found_size, "%s", full);
                return true;
            }
        }
    }
    static const char * const names[] = {
        "cover.jpg", "cover.jpeg", "cover.png",
        "folder.jpg", "folder.jpeg", "folder.png",
        "album.jpg", "album.png",
        "front.jpg", "front.png",
    };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        char full[800];
        if (snprintf(full, sizeof(full), "%s/%s", dir, names[i]) >= (int) sizeof(full))
            continue;
        if (access(full, R_OK) == 0) {
            snprintf(found, found_size, "%s", full);
            return true;
        }
    }
    return false;
}

static void update_cover(const char * track_path)
{
    const char * key = (track_path && track_path[0]) ? track_path : "";
    if (strcmp(key, g_cover_track) == 0) return;
    snprintf(g_cover_track, sizeof(g_cover_track), "%s", key);
    if (!key[0]) {
        unlink_embed_cover();
        free_cover_buffers();
        g_cover_valid = false;
        wps_sync_cover();
        hero_sync_cover();
        mini_sync_cover();
        return;
    }
    char found[820] = "";
    bool ok = false;
    bool embedded = false;
    shelf_embedded_t emb;
    if (shelf_embedded_read(key, SHELF_EMBED_COVER, &emb)) {
        if (emb.cover && write_embed_cover(&emb, found, sizeof(found))) {
            ok = decode_cover_path(found);
            if (ok) embedded = true;
            else unlink_embed_cover();
        }
        shelf_embedded_free(&emb);
    }
    if (!ok) {
        unlink_embed_cover();
        if (find_disk_cover(key, found, sizeof(found)))
            ok = decode_cover_path(found);
    }
    g_cover_valid = ok;
    if (ok) {
        if (embedded) shelf_log("music UI: cover embedded %s", key);
        else shelf_log("music UI: cover %s", found);
    }
    wps_sync_cover();
    hero_sync_cover();
    mini_sync_cover();
}

static void try_load_list(void)
{
    if (!g_home_page) return;
    if (g_list_state == 2 || g_list_state == 3) return;
    if (access(SHELFD_LIST, F_OK) != 0) {
        g_list_state = 1;
        return;
    }

    shelf_audio_track_t * tracks = NULL;
    int count = 0;
    shelf_audio_read_list(&tracks, &count);
    if (count <= 0) {
        shelf_audio_free_list(tracks, count);
        shelf_audio_free_list(g_tracks, g_track_count);
        g_tracks = NULL;
        g_track_count = 0;
        g_loaded_total = 0;
        g_list_state = 2;
        build_artist_groups();
        home_build_library_rows();
        browse_filter();
        shelf_log("music UI: playlist is empty");
        return;
    }

    shelf_audio_free_list(g_tracks, g_track_count);
    g_tracks = tracks;
    g_track_count = count;
    g_loaded_total = count;
    g_list_state = 3;
    shelf_log("music UI: loaded %d tracks", count);
    build_artist_groups();
    home_build_library_rows();
    browse_filter();
}

/* ----------------------------------------------------- recents & favorites */

static bool save_recent(void)
{
    char path[768], tmp[780];
    if (!shelf_storage_app_file("music", "recent.txt", path, sizeof(path))) return false;
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE * f = fopen(tmp, "w");
    if (!f) return false;
    for (int i = 0; i < HOME_ITEMS && g_recent[i][0]; i++) fprintf(f, "%s\n", g_recent[i]);
    bool ok = !ferror(f);
    if (fclose(f) == 0 && ok && rename(tmp, path) == 0) return true;
    unlink(tmp);
    return false;
}

static void load_recent(void)
{
    memset(g_recent, 0, sizeof(g_recent));
    char path[768];
    if (!shelf_storage_app_file("music", "recent.txt", path, sizeof(path))) return;
    FILE * f = fopen(path, "r");
    if (!f) return;
    char line[SHELF_AUDIO_PATH_LEN + 2];
    for (int i = 0; i < HOME_ITEMS && fgets(line, sizeof(line), f); i++) {
        line[strcspn(line, "\r\n")] = '\0';
        if (strlen(line) >= sizeof(g_recent[i])) break;
        strcpy(g_recent[i], line);
    }
    fclose(f);
}

static bool remember_track(int id)
{
    if (!g_tracks || id < 0 || id >= g_track_count) return false;
    const char * path = g_tracks[id].path;
    if (!strcmp(path, g_recent[0])) return false;
    int i = 1;
    while (i < HOME_ITEMS - 1 && strcmp(path, g_recent[i])) i++;
    memmove(g_recent + 1, g_recent, (size_t) i * sizeof(g_recent[0]));
    snprintf(g_recent[0], sizeof(g_recent[0]), "%s", path);
    if (!save_recent()) shelf_log("music: unable to save recent tracks");
    return true;
}

static void primary_artist_name(int id, char * out)
{
    char names[SHELF_ARTIST_PARTS_MAX][SHELF_ARTIST_NAME_MAX];
    track_split_artists(&g_tracks[id], names);
    snprintf(out, SHELF_ARTIST_NAME_MAX, "%s", names[0]);
}

static bool artist_favorite(const char * artist, bool toggle)
{
    char path[768], tmp[780], line[SHELF_ARTIST_NAME_MAX + 2];
    if (!shelf_storage_app_file("music", "artists.txt", path, sizeof(path))) return false;
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE * in = fopen(path, "r");
    if (!in && errno != ENOENT) return false;
    FILE * out = toggle ? fopen(tmp, "w") : NULL;
    bool found = false;
    while (in && fgets(line, sizeof(line), in)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (!strcasecmp(line, artist)) found = true;
        else if (out) fprintf(out, "%s\n", line);
    }
    bool ok = !in || !ferror(in);
    if (in) fclose(in);
    if (out) {
        if (!found) fprintf(out, "%s\n", artist);
        ok = ok && !ferror(out);
        if (fclose(out) == 0 && ok && rename(tmp, path) == 0) return !found;
        unlink(tmp);
    }
    if (toggle) shelf_log("music: unable to save favorite artist");
    return found;
}

static void home_like_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (!g_tracks || g_home_current < 0 || g_home_current >= g_track_count ||
        !g_tracks[g_home_current].artist[0])
        return;
    char artist[SHELF_ARTIST_NAME_MAX];
    primary_artist_name(g_home_current, artist);
    bool liked = artist_favorite(artist, true);
    shelf_icon_set(g_home_like, liked ? "thumb_up_fill" : "thumb_up");
    lv_obj_set_style_image_recolor(g_home_like,
        lv_color_hex(liked ? SHELF_DARK_PRIMARY : SHELF_DARK_ON_SURFACE), 0);
    home_build_library_rows();
}

/* Lazy per-tick thumbnail decoder (bounded <= 16 cards, freed on widget DELETE) */
typedef struct {
    lv_obj_t * box;
    int        track;
    int        side;
} art_request_t;

static art_request_t art_requests[HOME_ITEMS * 2];
static int           art_count, art_next;
static lv_timer_t *  art_timer;

static void art_free_cb(lv_event_t * e)
{
    lv_image_dsc_t * dsc = lv_event_get_user_data(e);
    if (!dsc) return;
    lv_image_cache_drop(dsc);
    free((void *) dsc->data);
    free(dsc);
}

static void art_tick(lv_timer_t * timer)
{
    if (art_next >= art_count) {
        lv_timer_delete(timer);
        art_timer = NULL;
        return;
    }
    art_request_t req = art_requests[art_next++];
    if (art_next >= art_count) {
        lv_timer_delete(timer);
        art_timer = NULL;
    }
    if (!g_tracks || req.track < 0 || req.track >= g_track_count || !lv_obj_is_valid(req.box))
        return;

    const char * path = g_tracks[req.track].path;
    char file[820];
    int side = req.side, w = side, h = side;
    uint16_t * pixels = NULL;

    if (!find_disk_cover(path, file, sizeof(file)) ||
        !shelf_image_decode_cover(file, side, side, &pixels, &w, &h)) {
        shelf_embedded_t emb;
        if (!shelf_embedded_read(path, SHELF_EMBED_COVER, &emb)) return;
        w = h = side;
        if (emb.cover) pixels = (uint16_t *) malloc((size_t) side * (size_t) side * 2);
        bool ok = pixels && shelf_cover_decode_jpeg_mem(emb.cover, emb.cover_size, side, pixels);
        shelf_embedded_free(&emb);
        if (!ok) {
            free(pixels);
            return;
        }
    }

    lv_image_dsc_t * dsc = (lv_image_dsc_t *) malloc(sizeof(*dsc));
    if (!dsc) { free(pixels); return; }
    describe_pixels(dsc, pixels, w, h);

    lv_obj_set_style_clip_corner(req.box, true, 0);
    lv_obj_t * image = lv_image_create(req.box);
    lv_obj_clear_flag(image, LV_OBJ_FLAG_CLICKABLE);
    lv_image_set_src(image, dsc);
    lv_obj_set_size(image, side, side);
    lv_image_set_inner_align(image, LV_IMAGE_ALIGN_COVER);
    lv_obj_add_event_cb(image, art_free_cb, LV_EVENT_DELETE, dsc);
}

static void cancel_art(void)
{
    if (art_timer) lv_timer_delete(art_timer);
    art_timer = NULL;
    art_count = art_next = 0;
}

static void home_collect_cards(void)
{
    char path[768], name[SHELF_ARTIST_NAME_MAX + 2];
    FILE * favorites = g_track_count && shelf_storage_app_file("music", "artists.txt", path, sizeof(path))
                      ? fopen(path, "r") : NULL;
    while (favorites && g_home_artist_count < HOME_ITEMS && fgets(name, sizeof(name), favorites)) {
        name[strcspn(name, "\r\n")] = '\0';
        for (int i = 0; i < g_track_count; i++) {
            if (!track_matches_artist(&g_tracks[i], name)) continue;
            g_artist_tracks[g_home_artist_count] = i;
            snprintf(g_home_artist_names[g_home_artist_count++], SHELF_ARTIST_NAME_MAX, "%.*s",
                     SHELF_ARTIST_NAME_MAX - 1, name);
            break;
        }
    }
    if (favorites) fclose(favorites);
    if (g_artist_heading)
        lv_label_set_text(g_artist_heading, g_home_artist_count ? "喜欢的艺人" : "常听艺人");
    if (!g_home_artist_count) {
        for (int i = 0; i < g_track_count && g_home_artist_count < HOME_ITEMS; i++) {
            primary_artist_name(i, name);
            int j = 0;
            while (j < g_home_artist_count && strcasecmp(g_home_artist_names[j], name)) j++;
            if (j < g_home_artist_count) continue;
            g_artist_tracks[j] = i;
            strcpy(g_home_artist_names[g_home_artist_count++], name);
        }
    }
    for (int j = 0; j < HOME_ITEMS && g_recent[j][0]; j++) {
        for (int i = 0; i < g_track_count; i++) {
            if (strcmp(g_tracks[i].path, g_recent[j])) continue;
            g_album_tracks[g_home_album_count++] = i;
            break;
        }
    }
    g_showing_recent = g_home_album_count > 0;
    if (g_album_heading)
        lv_label_set_text(g_album_heading, g_showing_recent ? "最近播放" : "专辑");
    if (g_showing_recent) return;
    for (int i = 0; i < g_track_count && g_home_album_count < HOME_ITEMS; i++) {
        const char * al = track_album_name(&g_tracks[i]);
        const char * ar = track_album_artist(&g_tracks[i]);
        int j = 0;
        while (j < g_home_album_count && (strcasecmp(g_home_album_names[j], al) ||
               strcasecmp(g_home_album_artists[j], ar))) j++;
        if (j < g_home_album_count) continue;
        g_album_tracks[j] = i;
        snprintf(g_home_album_names[j], sizeof(g_home_album_names[j]), "%s", al);
        snprintf(g_home_album_artists[j], sizeof(g_home_album_artists[j]), "%s", ar);
        g_home_album_count++;
    }
}

static void home_album_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_home_album_count) return;
    if (g_showing_recent) {
        shelf_audio_command("play %d", g_album_tracks[idx]);
        return;
    }
    browse_open_album(g_home_album_names[idx], g_home_album_artists[idx]);
}

static void home_artist_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_home_artist_count) return;
    browse_open_artist(g_home_artist_names[idx]);
}

/* ------------------------------------------- Braun/M3 Editorial Home & Hero */

static lv_obj_t * home_light_hscroll(lv_obj_t * parent, int y, int h)
{
    lv_obj_t * row = shelf_ui_box(parent, 0, y, SHELF_W, h);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_left(row, SHELF_MARGIN_X, 0);
    lv_obj_set_style_pad_right(row, SHELF_MARGIN_X, 0);
    lv_obj_add_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_scroll_dir(row, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(row, LV_SCROLLBAR_MODE_OFF);
    return row;
}

static lv_obj_t * home_hero_icon_btn(lv_obj_t * parent, int x, int y, int w,
                                     const char * icon, lv_event_cb_t cb)
{
    lv_obj_t * b = shelf_ui_box(parent, x, y, w, 44);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(b, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_bg_color(b, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(b, 0, 0);
    lv_obj_set_style_bg_opa(b, 28, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_radius(b, 22, 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_t * ic = shelf_ui_icon(b, icon, 0, 0, 22, SHELF_DARK_ON_SURFACE);
    lv_obj_center(ic);
    return ic;
}

static void home_nav_home_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (g_home_scroll) lv_obj_scroll_to_y(g_home_scroll, 0, LV_ANIM_ON);
}

static void home_hero_shuffle_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    shelf_audio_read_state(&st);
    const char * mode = st.mode[0] ? st.mode : "repeat_all";
    shelf_audio_command("set_mode %s",
                        strcmp(mode, "shuffle") == 0 ? "repeat_all" : "shuffle");
}

static lv_obj_t * home_section_label(lv_obj_t * parent, int x, int y, const char * text)
{
    lv_obj_t * l = shelf_ui_label(parent, text, SHELF_FONT_TITLE_MD, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(l, x, y);
    return l;
}

static void hero_sync_cover(void)
{
    if (!g_home_hero_img) return;
    char key[1024];
    key[0] = '\0';
    if (g_cover_valid)
        snprintf(key, sizeof(key), "%d|%s", g_cover_pixels_mode ? 1 : 0,
                 g_cover_pixels_mode ? g_cover_track : g_cover_path_src);
    if (strcmp(key, g_home_hero_cover_key) == 0) return;

    if (key[0]) {
        if (g_cover_pixels_mode && g_hero_cover_pixels) {
            lv_image_set_src(g_home_hero_img, &g_hero_cover_dsc);
        } else if (g_cover_pixels_mode && g_cover_pixels) {
            lv_image_set_src(g_home_hero_img, &g_cover_dsc);
        } else if (g_cover_path_src[0]) {
            snprintf(g_home_hero_cover_src, sizeof(g_home_hero_cover_src),
                     "S:%s", g_cover_path_src);
            lv_image_set_src(g_home_hero_img, g_home_hero_cover_src);
        }
        lv_obj_remove_flag(g_home_hero_img, LV_OBJ_FLAG_HIDDEN);
        if (g_home_hero_vinyl.root) lv_obj_add_flag(g_home_hero_vinyl.root, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(g_home_hero_img, LV_OBJ_FLAG_HIDDEN);
        if (g_home_hero_vinyl.root) lv_obj_remove_flag(g_home_hero_vinyl.root, LV_OBJ_FLAG_HIDDEN);
    }
    snprintf(g_home_hero_cover_key, sizeof(g_home_hero_cover_key), "%s", key);
}

static void home_light_build_hero(lv_obj_t * parent)
{
    /* Editorial Braun/M3 Warm Obsidian Hero Card: 440x188, r=24, left 112x112 crisp cover */
    g_home_hero = shelf_ui_box(parent, HOME_HERO_X, HOME_HERO_Y, HOME_HERO_W, HOME_HERO_H);
    lv_obj_add_flag(g_home_hero, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(g_home_hero, SHELF_RAD_XL, 0);
    lv_obj_set_style_clip_corner(g_home_hero, true, 0);
    lv_obj_set_style_bg_color(g_home_hero, lv_color_hex(0x1E1D1B), 0);
    lv_obj_set_style_bg_opa(g_home_hero, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_home_hero, 1, 0);
    lv_obj_set_style_border_color(g_home_hero, lv_color_hex(0x34312D), 0);
    lv_obj_add_event_cb(g_home_hero, open_wps_cb, LV_EVENT_SHORT_CLICKED, NULL);

    /* Left crisp square cover container (112x112, r=16) */
    g_home_hero_cover = shelf_ui_box(g_home_hero, 16, 16, HOME_HERO_ART_SZ, HOME_HERO_ART_SZ);
    lv_obj_clear_flag(g_home_hero_cover, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(g_home_hero_cover, SHELF_RAD_MD, 0);
    lv_obj_set_style_clip_corner(g_home_hero_cover, true, 0);
    lv_obj_set_style_border_width(g_home_hero_cover, 1, 0);
    lv_obj_set_style_border_color(g_home_hero_cover, lv_color_hex(0x36332F), 0);

    vinyl_art_create(&g_home_hero_vinyl, g_home_hero_cover, HOME_HERO_ART_SZ);

    g_home_hero_img = lv_image_create(g_home_hero_cover);
    lv_obj_clear_flag(g_home_hero_img, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(g_home_hero_img, 0, 0);
    lv_obj_set_size(g_home_hero_img, HOME_HERO_ART_SZ, HOME_HERO_ART_SZ);
    lv_image_set_inner_align(g_home_hero_img, LV_IMAGE_ALIGN_COVER);
    lv_obj_add_flag(g_home_hero_img, LV_OBJ_FLAG_HIDDEN);

    /* Right metadata: status badge + title + artist */
    lv_obj_t * live_pill = shelf_ui_box(g_home_hero, 142, 16, LV_SIZE_CONTENT, 22);
    lv_obj_clear_flag(live_pill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(live_pill, lv_color_hex(0x2A2825), 0);
    lv_obj_set_style_bg_opa(live_pill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(live_pill, SHELF_RAD_PILL, 0);
    lv_obj_set_style_pad_hor(live_pill, 9, 0);
    lv_obj_set_style_pad_ver(live_pill, 3, 0);
    lv_obj_set_flex_flow(live_pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(live_pill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(live_pill, 6, 0);

    g_home_hero_badge_dot = shelf_ui_box(live_pill, 0, 0, 6, 6);
    lv_obj_set_style_radius(g_home_hero_badge_dot, 3, 0);
    lv_obj_set_style_bg_color(g_home_hero_badge_dot, lv_color_hex(SHELF_DARK_ON_MUTED), 0);
    lv_obj_set_style_bg_opa(g_home_hero_badge_dot, LV_OPA_COVER, 0);
    g_home_hero_badge_lbl = shelf_ui_label(live_pill, "待机", SHELF_FONT_CAPTION, SHELF_DARK_ON_VARIANT);

    g_home_hero_title = shelf_ui_label(g_home_hero, "暂无播放", SHELF_FONT_BODY_LG, SHELF_DARK_ON_SURFACE);
    lv_label_set_long_mode(g_home_hero_title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(g_home_hero_title, 142, 46);
    lv_obj_set_size(g_home_hero_title, 208, 26);

    g_home_hero_artist = shelf_ui_label(g_home_hero, "从曲库选择音乐", SHELF_FONT_BODY, SHELF_DARK_ON_VARIANT);
    lv_label_set_long_mode(g_home_hero_artist, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(g_home_hero_artist, 142, 74);
    lv_obj_set_size(g_home_hero_artist, 208, 20);

    /* Acoustic Terracotta Play/Pause pill CTA (64x52 >= 44px) */
    lv_obj_t * play = shelf_ui_box(g_home_hero, 360, 40, 64, 52);
    lv_obj_add_flag(play, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(play, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_bg_color(play, lv_color_hex(SHELF_COL_PRIMARY), 0);
    lv_obj_set_style_bg_opa(play, LV_OPA_COVER, 0);
    lv_obj_add_style(play, &g_shelf_styles.pressed_primary, LV_STATE_PRESSED);
    lv_obj_set_style_radius(play, 18, 0);
    lv_obj_add_event_cb(play, play_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_home_hero_play_icon = shelf_ui_icon(play, "play_arrow_fill", 19, 13, 26, SHELF_COL_ON_PRIMARY);

    /* Clean straight 4px Terracotta drag-scrubber + compact live elapsed timestamp */
    lv_obj_t * hit = shelf_ui_box(g_home_hero, 142, 98, HOME_HERO_PROG_W, 32);
    bind_scrubber_events(hit, false);

    lv_obj_t * track = shelf_ui_box(hit, 0, 14, HOME_HERO_PROG_W, 4);
    lv_obj_clear_flag(track, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(track, lv_color_hex(SHELF_DARK_SURFACE_HIGH), 0);
    lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(track, 2, 0);

    g_home_hero_progress = shelf_ui_box(track, 0, 0, 0, 4);
    lv_obj_clear_flag(g_home_hero_progress, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_home_hero_progress, lv_color_hex(SHELF_DARK_PRIMARY), 0);
    lv_obj_set_style_bg_opa(g_home_hero_progress, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_home_hero_progress, 2, 0);

    g_home_hero_thumb = shelf_ui_box(hit, 0, 11, 10, 10);
    lv_obj_clear_flag(g_home_hero_thumb, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_home_hero_thumb, lv_color_hex(SHELF_DARK_ON_SURFACE), 0);
    lv_obj_set_style_bg_opa(g_home_hero_thumb, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_home_hero_thumb, 5, 0);

    g_home_hero_time = shelf_ui_label(g_home_hero, "--:--", SHELF_FONT_CAPTION, SHELF_DARK_ON_VARIANT);
    lv_obj_set_style_text_align(g_home_hero_time, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(g_home_hero_time, 356, 107);
    lv_obj_set_size(g_home_hero_time, 68, 16);

    /* Subtle hairline separator above bottom transport bar */
    shelf_ui_divider(g_home_hero, 16, 134, 408, true);

    /* Bottom transport bar: 5 balanced controls (all >= 48x44 hit targets) */
    g_home_shuffle = home_hero_icon_btn(g_home_hero, 16, 139, 48, "shuffle", home_hero_shuffle_cb);
    g_home_like    = home_hero_icon_btn(g_home_hero, 92, 139, 48, "thumb_up", home_like_cb);
    home_hero_icon_btn(g_home_hero, 180, 139, 52, "skip_previous_fill", prev_clicked_cb);
    home_hero_icon_btn(g_home_hero, 256, 139, 52, "skip_next_fill", next_clicked_cb);
    home_hero_icon_btn(g_home_hero, 376, 139, 48, "queue_music", queue_open_cb);
}

static void home_light_build_appbar(lv_obj_t * parent)
{
    /* Collapsing Porcelain floating header bar (r=32, #FFFFFF + 1px #E5E1D9) */
    g_home_appbar = shelf_ui_box(parent, 20, -72, 440, 64);
    lv_obj_add_style(g_home_appbar, &g_shelf_styles.card, 0);
    lv_obj_set_style_radius(g_home_appbar, 32, 0);
    lv_obj_add_flag(g_home_appbar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_home_appbar, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_home_appbar, open_wps_cb, LV_EVENT_SHORT_CLICKED, NULL);

    shelf_ui_button(g_home_appbar, 8, 8, 48, 48, SHELF_BTN_ICON_TONAL,
                    "expand_less", NULL, home_nav_home_cb, NULL);

    /* Use LONG_MODE_DOTS so Home never incurs background scroll redraws */
    g_home_bar_title = shelf_ui_label(g_home_appbar, "音乐", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_label_set_long_mode(g_home_bar_title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(g_home_bar_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_size(g_home_bar_title, 304, 24);
    lv_obj_center(g_home_bar_title);

    lv_obj_t * trail = shelf_ui_box(g_home_appbar, 384, 8, 48, 48);
    lv_obj_add_flag(trail, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(trail, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(trail, &g_shelf_styles.btn_filled, 0);
    lv_obj_add_style(trail, &g_shelf_styles.pressed_primary, LV_STATE_PRESSED);
    lv_obj_add_event_cb(trail, play_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_home_bar_play = shelf_ui_icon(trail, "play_arrow_fill", 12, 12, 24, SHELF_COL_ON_PRIMARY);
}

/* ------------------------------------------- Compact Porcelain Mini-Player */

static void mini_sync_cover(void)
{
    if (!g_mini_cover_img) return;
    char key[1024];
    key[0] = '\0';
    if (g_cover_valid)
        snprintf(key, sizeof(key), "%d|%s", g_cover_pixels_mode ? 1 : 0,
                 g_cover_pixels_mode ? g_cover_track : g_cover_path_src);
    if (strcmp(key, g_mini_cover_key) == 0) return;

    if (key[0]) {
        if (g_cover_pixels_mode && g_mini_cover_pixels) {
            lv_image_set_src(g_mini_cover_img, &g_mini_cover_dsc);
        } else if (g_cover_pixels_mode && g_hero_cover_pixels) {
            lv_image_set_src(g_mini_cover_img, &g_hero_cover_dsc);
        } else if (g_cover_path_src[0]) {
            snprintf(g_mini_cover_src, sizeof(g_mini_cover_src), "S:%s", g_cover_path_src);
            lv_image_set_src(g_mini_cover_img, g_mini_cover_src);
        }
        lv_obj_remove_flag(g_mini_cover_img, LV_OBJ_FLAG_HIDDEN);
        if (g_mini_note_icon) lv_obj_add_flag(g_mini_note_icon, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(g_mini_cover_img, LV_OBJ_FLAG_HIDDEN);
        if (g_mini_note_icon) lv_obj_remove_flag(g_mini_note_icon, LV_OBJ_FLAG_HIDDEN);
    }
    snprintf(g_mini_cover_key, sizeof(g_mini_cover_key), "%s", key);
}

static void mini_build(lv_obj_t * parent)
{
    g_mini_bar = shelf_ui_box(parent, MINI_BAR_X, MINI_BAR_Y, MINI_BAR_W, MINI_BAR_H);
    lv_obj_add_style(g_mini_bar, &g_shelf_styles.card_md, 0);
    lv_obj_add_style(g_mini_bar, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_set_style_clip_corner(g_mini_bar, true, 0);
    lv_obj_add_flag(g_mini_bar, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(g_mini_bar, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_mini_bar, open_wps_cb, LV_EVENT_SHORT_CLICKED, NULL);

    g_mini_cover_box = shelf_ui_box(g_mini_bar, 10, 9, MINI_ART_SZ, MINI_ART_SZ);
    lv_obj_clear_flag(g_mini_cover_box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(g_mini_cover_box, 10, 0);
    lv_obj_set_style_clip_corner(g_mini_cover_box, true, 0);
    lv_obj_set_style_bg_color(g_mini_cover_box, lv_color_hex(SHELF_COL_PRIMARY_CONTAINER), 0);
    lv_obj_set_style_bg_opa(g_mini_cover_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_mini_cover_box, 1, 0);
    lv_obj_set_style_border_color(g_mini_cover_box, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);

    g_mini_note_icon = shelf_ui_icon(g_mini_cover_box, "music_note", 9, 9, 20, SHELF_COL_PRIMARY);

    g_mini_cover_img = lv_image_create(g_mini_cover_box);
    lv_obj_clear_flag(g_mini_cover_img, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(g_mini_cover_img, 0, 0);
    lv_obj_set_size(g_mini_cover_img, MINI_ART_SZ, MINI_ART_SZ);
    lv_image_set_inner_align(g_mini_cover_img, LV_IMAGE_ALIGN_COVER);
    lv_obj_add_flag(g_mini_cover_img, LV_OBJ_FLAG_HIDDEN);

    g_mini_title = shelf_ui_label(g_mini_bar, "", SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
    lv_label_set_long_mode(g_mini_title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(g_mini_title, 60, 10);
    lv_obj_set_size(g_mini_title, 322, 20);

    g_mini_artist = shelf_ui_label(g_mini_bar, "", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_VARIANT);
    lv_label_set_long_mode(g_mini_artist, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(g_mini_artist, 60, 32);
    lv_obj_set_size(g_mini_artist, 322, 16);

    lv_obj_t * play = shelf_ui_box(g_mini_bar, MINI_BAR_W - 54, 7, 44, 44);
    lv_obj_add_flag(play, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(play, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(play, &g_shelf_styles.btn_filled, 0);
    lv_obj_add_style(play, &g_shelf_styles.pressed_primary, LV_STATE_PRESSED);
    lv_obj_add_event_cb(play, play_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_mini_play_icon = shelf_ui_icon(play, "play_arrow_fill", 10, 10, 24, SHELF_COL_ON_PRIMARY);

    lv_obj_t * ptrack = shelf_ui_box(g_mini_bar, 18, MINI_BAR_H - 3, MINI_PROG_W, 2);
    lv_obj_clear_flag(ptrack, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(ptrack, lv_color_hex(SHELF_COL_SURFACE_HIGH), 0);
    lv_obj_set_style_bg_opa(ptrack, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(ptrack, 1, 0);

    g_mini_prog_fill = shelf_ui_box(ptrack, 0, 0, 0, 2);
    lv_obj_clear_flag(g_mini_prog_fill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_mini_prog_fill, lv_color_hex(SHELF_COL_PRIMARY), 0);
    lv_obj_set_style_bg_opa(g_mini_prog_fill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_mini_prog_fill, 1, 0);
}

static void browse_update_layout_for_mini(void)
{
    if (!browse.list) return;
    int want_h = g_mini_visible ? BROWSE_LIST_H_MINI : BROWSE_LIST_H_FULL;
    if (lv_obj_get_height(browse.list) != want_h) {
        lv_obj_set_height(browse.list, want_h);
        browse.last_sy = -1;
        browse_render(true);
    }
}

static void mini_update(const shelf_audio_state_t * st, bool have_track)
{
    if (!g_mini_bar) return;
    bool show = (browse.tab != NAV_MUSIC) && have_track && st &&
                (st->state != SHELF_AUDIO_STOPPED);
    if (show != g_mini_visible) {
        g_mini_visible = show;
        if (show) {
            lv_obj_remove_flag(g_mini_bar, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(g_mini_bar);
        } else {
            lv_obj_add_flag(g_mini_bar, LV_OBJ_FLAG_HIDDEN);
        }
        browse_update_layout_for_mini();
    }
    if (!show) return;

    int id = st->track;
    int playing = (st->state == SHELF_AUDIO_PLAYING) ? 1 : 0;
    const char * title = st->title[0] ? st->title : "未知曲目";
    if (id != g_mini_last_track || strcmp(title, g_mini_title_cache) != 0) {
        g_mini_last_track = id;
        snprintf(g_mini_title_cache, sizeof(g_mini_title_cache), "%s", title);
        lv_label_set_text(g_mini_title, title);
        const char * artist = "未知艺人";
        if (g_tracks && id >= 0 && id < g_track_count)
            artist = track_artist_name(&g_tracks[id]);
        lv_label_set_text(g_mini_artist, artist);
    }
    if (playing != g_mini_last_playing) {
        g_mini_last_playing = playing;
        shelf_icon_set(g_mini_play_icon, playing ? "pause_fill" : "play_arrow_fill");
    }
    mini_sync_cover();

    int pw = 0;
    if (st->duration_ms > 0) {
        uint64_t pos = st->position_ms > st->duration_ms ? st->duration_ms : st->position_ms;
        pw = (int) ((uint64_t) MINI_PROG_W * pos / st->duration_ms);
    }
    if (pw != g_mini_last_pw) {
        g_mini_last_pw = pw;
        lv_obj_set_width(g_mini_prog_fill, pw);
    }
}

/* ------------------------------------------- Browse Tabs + A-Z Fast-Scrubber */

static const char * const nav_names[NAV_COUNT] = {"音乐", "艺人", "曲库", "文件夹"};

static size_t folder_len(int id)
{
    const char * path = g_tracks[id].path;
    const char * slash = strrchr(path, '/');
    return slash ? (size_t) (slash - path) : 0;
}

static int folder_cmp(const void * a, const void * b)
{
    int i = *(const int *) a, j = *(const int *) b;
    size_t x = folder_len(i), y = folder_len(j);
    int cmp = memcmp(g_tracks[i].path, g_tracks[j].path, x < y ? x : y);
    return cmp ? cmp : (int) x - (int) y;
}

static void folder_path(int id, char path[SHELF_AUDIO_PATH_LEN])
{
    size_t n = folder_len(id);
    if (!n) { strcpy(path, "/"); return; }
    memcpy(path, g_tracks[id].path, n);
    path[n] = '\0';
}

static bool browse_groups(void)
{
    return (browse.tab == NAV_ARTISTS && browse.drill_mode == DRILL_NONE) ||
           (browse.tab == NAV_FOLDERS && browse.drill_mode == DRILL_NONE);
}

static bool browse_is_drilled(void)
{
    return browse.drill_mode != DRILL_NONE;
}

static void browse_index_cb(char letter, int slot, void * ud)
{
    (void) letter;
    (void) ud;
    if (!browse.list) return;
    int target_y = vlist_target_y_for_slot(browse.letter_y, slot);
    if (target_y < 0) return;
    lv_obj_scroll_to_y(browse.list, target_y, LV_ANIM_OFF);
    browse_render(true);
}

static void browse_render(bool force)
{
    if (!browse.list) return;
    if (browse.entry_count <= 0 || !browse.entries) {
        for (int i = 0; i < ROW_POOL_SIZE; i++) {
            if (browse.rows[i].row) lv_obj_add_flag(browse.rows[i].row, LV_OBJ_FLAG_HIDDEN);
            browse.rows[i].bound_id = -1;
            browse.rows[i].bound_entry = -1;
        }
        for (int i = 0; i < SEC_POOL_SIZE; i++) {
            if (browse.secs[i].box) lv_obj_add_flag(browse.secs[i].box, LV_OBJ_FLAG_HIDDEN);
        }
        browse.last_sy = -1;
        return;
    }

    int sy = (int) lv_obj_get_scroll_y(browse.list);
    if (sy < 0) sy = 0;
    if (!force && abs(sy - browse.last_sy) < 8) return;
    browse.last_sy = sy;

    int vh = lv_obj_get_height(browse.list);
    if (vh <= 0) vh = BROWSE_LIST_H_FULL;
    int start = vlist_find_first(browse.entries, browse.entry_count, sy);
    int max_y = sy + vh + ROW_STEP;

    if (browse.has_index && start < browse.entry_count) {
        shelf_ui_index_bar_set_current(&browse.index_bar, browse.entries[start].letter);
    }

    int list_w = browse.has_index ? LIST_W_INDEX : LIST_W_FULL;
    bool is_grp = browse_groups();
    int ri = 0, si = 0;

    for (int idx = start; idx < browse.entry_count; idx++) {
        const vlist_entry_t * ent = &browse.entries[idx];
        if (ent->y > max_y) break;

        if (ent->id < 0) {
            if (si < SEC_POOL_SIZE && browse.secs[si].box) {
                char buf[2] = { ent->letter, '\0' };
                lv_obj_remove_flag(browse.secs[si].box, LV_OBJ_FLAG_HIDDEN);
                lv_obj_set_y(browse.secs[si].box, ent->y);
                lv_label_set_text(browse.secs[si].lbl, buf);
                si++;
            }
            continue;
        }

        if (ri >= ROW_POOL_SIZE) continue;
        row_slot_t * slot = &browse.rows[ri++];
        if (!slot->row) continue;

        lv_obj_remove_flag(slot->row, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_y(slot->row, ent->y);

        int id = ent->id;
        bool hl = !is_grp && id == g_highlight;
        layout_music_row_slot(slot, list_w, hl, is_grp, hl);

        if (force || slot->bound_id != id || slot->bound_entry != idx) {
            slot->bound_id = id;
            slot->bound_entry = idx;
            const char * title = "";
            const char * subtitle = "";
            char info[SHELF_AUDIO_PATH_LEN], duration[24] = "";

            if (is_grp && browse.tab == NAV_ARTISTS) {
                title = g_artist_groups[id].name;
                snprintf(info, sizeof(info), "%d 首曲目", g_artist_groups[id].count);
                subtitle = info;
            } else if (is_grp) {
                folder_path(id, info);
                const char * slash = strrchr(info, '/');
                title = slash && slash[1] ? slash + 1 : info;
                subtitle = info;
            } else {
                const shelf_audio_track_t * track = &g_tracks[id];
                title = track->title;
                subtitle = track_artist_name(track);
                if (track->duration_ms)
                    shelf_audio_format_time(track->duration_ms, duration, sizeof(duration));
            }
            lv_label_set_text(slot->title, title);
            lv_label_set_text(slot->sub, subtitle);
            lv_label_set_text(slot->right, duration);
        }
    }

    for (; ri < ROW_POOL_SIZE; ri++) {
        if (browse.rows[ri].row) lv_obj_add_flag(browse.rows[ri].row, LV_OBJ_FLAG_HIDDEN);
        browse.rows[ri].bound_id = -1;
        browse.rows[ri].bound_entry = -1;
    }
    for (; si < SEC_POOL_SIZE; si++) {
        if (browse.secs[si].box) lv_obj_add_flag(browse.secs[si].box, LV_OBJ_FLAG_HIDDEN);
    }
}

static void browse_update_headers(void)
{
    if (!browse.top_hdr || !browse.drill_hdr) return;
    if (browse_is_drilled()) {
        lv_obj_add_flag(browse.top_hdr, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(browse.drill_hdr, LV_OBJ_FLAG_HIDDEN);
        char cbuf[32];
        snprintf(cbuf, sizeof(cbuf), "%d 首曲目", browse.count);
        lv_label_set_text(browse.drill_count, cbuf);
    } else {
        lv_obj_remove_flag(browse.top_hdr, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(browse.drill_hdr, LV_OBJ_FLAG_HIDDEN);
    }
}

static void browse_filter(void)
{
    if (browse.tab == NAV_MUSIC || !browse.search) return;
    const char * q = lv_textarea_get_text(browse.search);
    bool artists = (browse.tab == NAV_ARTISTS && browse.drill_mode == DRILL_NONE);
    int n = artists ? g_artist_group_count : g_track_count;

    free(browse.matches);
    browse.matches = n ? (int *) malloc((size_t) n * sizeof(int)) : NULL;
    browse.count = 0;

    for (int i = 0; browse.matches && i < n; i++) {
        if (artists) {
            if (*q && !strcasestr(g_artist_groups[i].name, q)) continue;
            browse.matches[browse.count++] = i;
        } else if (browse_groups()) {
            char path[SHELF_AUDIO_PATH_LEN];
            folder_path(i, path);
            if (*q && !strcasestr(path, q)) continue;
            browse.matches[browse.count++] = i;
        } else {
            const shelf_audio_track_t * t = &g_tracks[i];
            if (browse.drill_mode == DRILL_ARTIST) {
                if (!track_matches_artist(t, browse.filter_artist)) continue;
            } else if (browse.drill_mode == DRILL_ALBUM) {
                if (strcasecmp(track_album_name(t), browse.filter_album) != 0 ||
                    strcasecmp(track_album_artist(t), browse.filter_artist) != 0)
                    continue;
            } else if (browse.drill_mode == DRILL_FOLDER && browse.folder >= 0) {
                if (folder_cmp(&i, &browse.folder)) continue;
            }
            if (*q && !strcasestr(t->title, q) && !strcasestr(t->artist, q) &&
                !strcasestr(t->album, q)) continue;
            browse.matches[browse.count++] = i;
        }
    }

    if (browse.tab == NAV_FOLDERS && browse_groups() && browse.count > 0) {
        qsort(browse.matches, (size_t) browse.count, sizeof(int), folder_cmp);
        int unique = 1;
        for (int i = 1; i < browse.count; i++) {
            if (folder_cmp(&browse.matches[i], &browse.matches[unique - 1]))
                browse.matches[unique++] = browse.matches[i];
        }
        browse.count = unique;
    } else if (!browse_groups() && browse.count > 1 &&
               browse.tab == NAV_LIBRARY && browse.drill_mode == DRILL_NONE) {
        qsort(browse.matches, (size_t) browse.count, sizeof(int), track_idx_alpha_cmp);
    }

    /* Enable A-Z / Pinyin fast-scrubber on top-level Artists and Library */
    bool alpha_view = (browse.tab == NAV_ARTISTS && browse.drill_mode == DRILL_NONE) ||
                      (browse.tab == NAV_LIBRARY && browse.drill_mode == DRILL_NONE);
    bool show_alpha = alpha_view && !*q && browse.count > 0;
    int total_h = 0;
    browse.entry_count = build_vlist_entries(browse.matches, browse.count,
                                             artists, show_alpha,
                                             &browse.entries, browse.letter_y,
                                             &browse.mask, &total_h);
    browse.has_index = show_alpha;

    int list_w = browse.has_index ? LIST_W_INDEX : LIST_W_FULL;
    lv_obj_set_width(browse.list, list_w);
    lv_obj_set_height(browse.spacer, total_h);
    resize_sec_pool(browse.secs, list_w);

    shelf_ui_index_bar_set_mask(&browse.index_bar, browse.mask);
    shelf_ui_index_bar_set_visible(&browse.index_bar, browse.has_index);
    if (browse.has_index && browse.entry_count > 0) {
        shelf_ui_index_bar_set_current(&browse.index_bar, browse.entries[0].letter);
    }

    browse_update_headers();
    lv_label_set_text(browse.empty, browse.count ? "" :
                      n && !browse.matches ? "内存不足" : *q ? "没有匹配的结果" : "暂无音乐");
    browse.last_sy = -1;
    for (int i = 0; i < ROW_POOL_SIZE; i++) {
        browse.rows[i].bound_id = -1;
        browse.rows[i].bound_entry = -1;
    }
    lv_obj_scroll_to_y(browse.list, 0, LV_ANIM_OFF);
    browse_render(true);
}

static void browse_search_cb(lv_event_t * e)
{
    (void) e;
    browse_filter();
}

static void browse_scroll_cb(lv_event_t * e)
{
    (void) e;
    browse_render(false);
}

static void browse_select(int tab)
{
    shelf_ime_hide();
    browse.tab = tab;
    browse.drill_mode = DRILL_NONE;
    browse.folder = -1;
    browse.filter_artist[0] = '\0';
    browse.filter_album[0] = '\0';
    shelf_ui_bottom_nav_set_active(&g_bottom_nav, tab);

    if (tab == NAV_MUSIC) {
        lv_obj_add_flag(browse.page, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(g_home_scroll, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(g_home_appbar, LV_OBJ_FLAG_HIDDEN);
        if (g_mini_bar) lv_obj_add_flag(g_mini_bar, LV_OBJ_FLAG_HIDDEN);
        g_mini_visible = false;
        shelf_ui_index_bar_set_visible(&browse.index_bar, false);
        free(browse.matches);
        browse.matches = NULL;
        free(browse.entries);
        browse.entries = NULL;
        browse.count = 0;
        browse.entry_count = 0;
        return;
    }

    lv_obj_add_flag(g_home_scroll, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(g_home_appbar, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(browse.page, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(browse.title, nav_names[tab]);
    lv_textarea_set_placeholder_text(browse.search,
        tab == NAV_ARTISTS ? "搜索艺人" :
        tab == NAV_FOLDERS ? "搜索文件夹" : "搜索歌曲、艺人或专辑");

    if (*lv_textarea_get_text(browse.search)) lv_textarea_set_text(browse.search, "");
    else browse_filter();

    /* Immediately sync mini-player bar visibility */
    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    bool have = shelf_audio_read_state(&st);
    mini_update(&st, have && st.state != SHELF_AUDIO_STOPPED && st.track >= 0);
}

static void browse_open_artist(const char * artist_name)
{
    if (!artist_name || !artist_name[0]) return;
    browse_select(NAV_ARTISTS);
    browse.drill_mode = DRILL_ARTIST;
    snprintf(browse.filter_artist, sizeof(browse.filter_artist), "%s", artist_name);
    lv_label_set_text(browse.drill_title, browse.filter_artist);
    lv_textarea_set_placeholder_text(browse.search, "搜索歌曲");
    browse_filter();
}

static void browse_open_album(const char * album_name, const char * album_artist)
{
    if (!album_name || !album_name[0]) return;
    browse_select(NAV_LIBRARY);
    browse.drill_mode = DRILL_ALBUM;
    snprintf(browse.filter_album, sizeof(browse.filter_album), "%s", album_name);
    snprintf(browse.filter_artist, sizeof(browse.filter_artist), "%s",
             album_artist ? album_artist : "");
    lv_label_set_text(browse.drill_title, browse.filter_album);
    lv_textarea_set_placeholder_text(browse.search, "搜索专辑歌曲");
    browse_filter();
}

static void browse_nav_cb(lv_event_t * e)
{
    int tab = (int) (intptr_t) lv_event_get_user_data(e);
    if (tab < 0 || tab >= NAV_COUNT) return;
    if (tab == NAV_MUSIC && browse.tab == tab) home_nav_home_cb(e);
    else browse_select(tab);
}

static void browse_drill_back_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    browse_select(browse.tab);
}

static void browse_play_all_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (browse_groups() || !browse.matches || browse.count <= 0) return;
    shelf_ime_hide();
    if (shelf_audio_write_queue(browse.matches, browse.count) == 0)
        shelf_audio_command("queue_load");
    shelf_audio_command("play %d", browse.matches[0]);
}

static void rescan_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_ime_hide();
    if (shelf_audio_rescan() == 0) {
        music_show_toast("正在重新扫描曲库…");
    } else {
        music_show_toast("音乐服务未响应");
    }
}

static void browse_click_cb(lv_event_t * e)
{
    row_slot_t * slot = (row_slot_t *) lv_event_get_user_data(e);
    if (!slot || slot->bound_id < 0) return;
    int id = slot->bound_id;
    shelf_ime_hide();

    if (!browse_groups()) {
        if (browse.matches && browse.count > 0 &&
            shelf_audio_write_queue(browse.matches, browse.count) == 0) {
            shelf_audio_command("queue_load");
        }
        shelf_audio_command("play %d", id);
        return;
    }

    if (browse.tab == NAV_ARTISTS) {
        if (id >= g_artist_group_count) return;
        browse.drill_mode = DRILL_ARTIST;
        snprintf(browse.filter_artist, sizeof(browse.filter_artist), "%s",
                 g_artist_groups[id].name);
        lv_label_set_text(browse.drill_title, browse.filter_artist);
    } else {
        browse.drill_mode = DRILL_FOLDER;
        browse.folder = id;
        char path[SHELF_AUDIO_PATH_LEN];
        folder_path(id, path);
        const char * slash = strrchr(path, '/');
        lv_label_set_text(browse.drill_title, slash && slash[1] ? slash + 1 : path);
    }

    lv_textarea_set_placeholder_text(browse.search, "搜索歌曲");
    if (*lv_textarea_get_text(browse.search)) lv_textarea_set_text(browse.search, "");
    else browse_filter();
}

static void browse_long_press_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    row_slot_t * slot = (row_slot_t *) lv_event_get_user_data(e);
    if (!slot || slot->bound_id < 0) return;
    if (browse_groups()) return;
    int id = slot->bound_id;
    if (!g_tracks || id < 0 || id >= g_track_count) return;
    shelf_ime_hide();
    track_sheet_open(id);
}

static void browse_build(lv_obj_t * parent)
{
    browse.page = shelf_ui_box(parent, 0, 0, SHELF_W, 672);
    lv_obj_add_flag(browse.page, LV_OBJ_FLAG_HIDDEN);

    /* Top-level browse header: Display title + 48x48 Rescan ("refresh") icon button */
    browse.top_hdr = shelf_ui_box(browse.page, 0, 0, SHELF_W, 118);
    browse.title = shelf_ui_label(browse.top_hdr, "", SHELF_FONT_DISPLAY, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(browse.title, SHELF_MARGIN_X, SHELF_HDR_LARGE_TITLE_Y);
    lv_obj_set_size(browse.title, 360, 58);
    lv_label_set_long_mode(browse.title, LV_LABEL_LONG_MODE_DOTS);

    browse.rescan_btn = shelf_ui_button(browse.top_hdr,
                                        SHELF_W - SHELF_MARGIN_X - SHELF_TOUCH_MIN,
                                        SHELF_HDR_LARGE_TITLE_Y + 4,
                                        SHELF_TOUCH_MIN, SHELF_TOUCH_MIN,
                                        SHELF_BTN_ICON_CIRCLE, "refresh", NULL,
                                        rescan_clicked_cb, NULL);

    /* Drill-down header: Back circle + Title + Count subtitle + "全部播放" Terracotta pill */
    browse.drill_hdr = shelf_ui_box(browse.page, 0, 0, SHELF_W, 118);
    lv_obj_add_flag(browse.drill_hdr, LV_OBJ_FLAG_HIDDEN);
    shelf_ui_button(browse.drill_hdr, SHELF_MARGIN_X, 40, SHELF_TOUCH_MIN, SHELF_TOUCH_MIN,
                    SHELF_BTN_ICON_CIRCLE, "arrow_back", NULL, browse_drill_back_cb, NULL);

    browse.drill_title = shelf_ui_label(browse.drill_hdr, "", SHELF_FONT_TITLE_MD, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(browse.drill_title, 80, 40);
    lv_obj_set_size(browse.drill_title, 246, 30);
    lv_label_set_long_mode(browse.drill_title, LV_LABEL_LONG_MODE_DOTS);

    browse.drill_count = shelf_ui_label(browse.drill_hdr, "", SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_set_pos(browse.drill_count, 80, 74);
    lv_obj_set_size(browse.drill_count, 246, 20);

    shelf_ui_button(browse.drill_hdr, 336, 42, 124, 44, SHELF_BTN_FILLED,
                    "play_arrow_fill", "全部播放", browse_play_all_cb, NULL);

    /* Unified 52px search bar (with built-in [x] clear button from Phase A) */
    browse.search = shelf_ui_search_create(browse.page, 124, "搜索", 64, browse_search_cb);

    /* Empty state label */
    browse.empty = shelf_ui_label(browse.page, "", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(browse.empty, SHELF_MARGIN_X, 320);
    lv_obj_set_width(browse.empty, SHELF_CONTENT_W);
    lv_obj_set_style_text_align(browse.empty, LV_TEXT_ALIGN_CENTER, 0);

    /* Virtualized scrollable list (dynamically resizes when Mini-Player shows) */
    browse.list = shelf_ui_scroll_col(browse.page, LIST_X, BROWSE_LIST_Y,
                                      LIST_W_FULL, BROWSE_LIST_H_FULL);
    browse.spacer = shelf_ui_box(browse.list, 0, 0, 1, 0);
    lv_obj_clear_flag(browse.spacer, LV_OBJ_FLAG_CLICKABLE);

    for (int i = 0; i < SEC_POOL_SIZE; i++) {
        init_sec_slot(&browse.secs[i], browse.list, LIST_W_FULL);
    }
    for (int i = 0; i < ROW_POOL_SIZE; i++) {
        init_music_row_slot(&browse.rows[i], browse.list, LIST_W_FULL,
                            browse_click_cb, browse_long_press_cb, &browse.rows[i]);
    }
    lv_obj_add_event_cb(browse.list, browse_scroll_cb, LV_EVENT_SCROLL, NULL);

    /* Right-edge A-Z / # Pinyin Fast-Scrubber (h=408 stays above Mini-Player y=610) */
    shelf_ui_index_bar_create(&browse.index_bar, browse.page, 190, 408, browse_index_cb, NULL);
    shelf_ui_index_bar_set_visible(&browse.index_bar, false);
}

static void build_scan_pill(lv_obj_t * parent)
{
    g_scan_pill = shelf_ui_box(parent, 0, 14, LV_SIZE_CONTENT, 28);
    lv_obj_clear_flag(g_scan_pill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_scan_pill, lv_color_hex(SHELF_COL_PRIMARY_CONTAINER), 0);
    lv_obj_set_style_bg_opa(g_scan_pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_scan_pill, 1, 0);
    lv_obj_set_style_border_color(g_scan_pill, lv_color_hex(SHELF_COL_PRIMARY), 0);
    lv_obj_set_style_radius(g_scan_pill, SHELF_RAD_PILL, 0);
    lv_obj_set_style_pad_hor(g_scan_pill, 12, 0);
    lv_obj_set_style_pad_ver(g_scan_pill, 4, 0);
    lv_obj_set_flex_flow(g_scan_pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_scan_pill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g_scan_pill, 6, 0);

    shelf_ui_icon(g_scan_pill, "refresh", 0, 0, 14, SHELF_COL_PRIMARY);
    g_scan_pill_lbl = shelf_ui_label(g_scan_pill, "扫描曲库…",
                                     SHELF_FONT_CAPTION, SHELF_COL_ON_PRIMARY_CONTAINER);
    lv_obj_align(g_scan_pill, LV_ALIGN_TOP_MID, 0, 14);
    lv_obj_add_flag(g_scan_pill, LV_OBJ_FLAG_HIDDEN);
}

static void build_home_page_light(lv_obj_t * parent)
{
    g_home_page = shelf_ui_page_create(parent, false);
    lv_obj_clear_flag(g_home_page, LV_OBJ_FLAG_CLICKABLE);

    /* Clipped strictly at bottom-nav midline (h=712) so tiles NEVER bleed into pill corners */
    g_home_scroll = shelf_ui_scroll_col(g_home_page, 0, 0, SHELF_W, HOME_SCROLL_H);
    lv_obj_add_event_cb(g_home_scroll, home_light_scroll_cb, LV_EVENT_SCROLL, NULL);

    /* Clean Display Header (no redundant "正在播放" heading or legacy library button) */
    lv_obj_t * title = shelf_ui_label(g_home_scroll, "音乐", SHELF_FONT_DISPLAY, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(title, SHELF_MARGIN_X, 48);

    home_light_build_hero(g_home_scroll);

    /* Full-width horizontal Artist scroller (x=0, w=480, pad_hor=20) */
    g_artist_heading = home_section_label(g_home_scroll, SHELF_MARGIN_X, 330, "常听艺人");
    g_home_artists_row = home_light_hscroll(g_home_scroll, 370, 156);

    /* Full-width horizontal Recent/Album scroller (x=0, w=480, pad_hor=20) */
    g_album_heading = home_section_label(g_home_scroll, SHELF_MARGIN_X, 542, "专辑");
    g_home_albums_row = home_light_hscroll(g_home_scroll, 582, 188);

    /* Generous bottom breathing spacer so last row scrolls cleanly above floating nav */
    lv_obj_t * spacer = shelf_ui_box(g_home_scroll, 0, 776, 1, 180);
    lv_obj_clear_flag(spacer, LV_OBJ_FLAG_CLICKABLE);

    /* Opaque #F8F7F4 floor apron (y=712..800) behind bottom nav: zero corner bleed */
    lv_obj_t * apron = shelf_ui_box(g_home_page, 0, 712, SHELF_W, 88);
    lv_obj_set_style_bg_color(apron, lv_color_hex(SHELF_COL_CANVAS), 0);
    lv_obj_set_style_bg_opa(apron, LV_OPA_COVER, 0);
    lv_obj_clear_flag(apron, LV_OBJ_FLAG_CLICKABLE);

    load_recent();
    browse_build(g_home_page);
    mini_build(g_home_page);

    /* Floating Porcelain Bottom Nav at y=674..750 (clears y=756..800 home strip) */
    static const char * const nav_icons[NAV_COUNT] = {
        "music_note", "groups", "list", "folder"
    };
    shelf_ui_bottom_nav_create(&g_bottom_nav, g_home_page,
                               nav_icons, nav_names, NAV_COUNT, NAV_MUSIC, browse_nav_cb);

    home_light_build_appbar(g_home_page);
    build_scan_pill(g_home_page);

    g_home_appbar_shown = false;
    g_home_hero_cover_key[0] = '\0';
    g_mini_cover_key[0] = '\0';
    lv_obj_scroll_to_y(g_home_scroll, 0, LV_ANIM_OFF);
    home_build_library_rows();
}

static void home_build_library_rows(void)
{
    if (!g_home_artists_row || !g_home_albums_row) return;
    cancel_art();
    lv_obj_clean(g_home_artists_row);
    lv_obj_clean(g_home_albums_row);
    g_home_album_count = 0;
    g_home_artist_count = 0;

    home_collect_cards();

    if (g_home_artist_count == 0) {
        lv_obj_t * l = shelf_ui_label(g_home_artists_row, "暂无艺人",
                                      SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(l, 0, 44);
    }
    for (int i = 0; i < g_home_artist_count; i++) {
        lv_obj_t * card = shelf_ui_box(g_home_artists_row, i * 132, 0, 116, 152);
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(card, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_set_style_opa(card, 195, LV_STATE_PRESSED);
        lv_obj_add_event_cb(card, home_artist_cb, LV_EVENT_SHORT_CLICKED,
                            (void *) (intptr_t) i);

        uint32_t col = ceramic_color(g_home_artist_names[i], 3);
        lv_obj_t * av = shelf_ui_box(card, 0, 0, 116, 116);
        lv_obj_clear_flag(av, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_radius(av, 58, 0);
        lv_obj_set_style_clip_corner(av, true, 0);
        lv_obj_set_style_bg_color(av, lv_color_hex(col), 0);
        lv_obj_set_style_bg_opa(av, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(av, 1, 0);
        lv_obj_set_style_border_color(av, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);

        if (art_count < HOME_ITEMS * 2)
            art_requests[art_count++] = (art_request_t) {av, g_artist_tracks[i], 116};

        char g[8];
        first_glyph(g_home_artist_names[i], g);
        lv_obj_t * glyph = shelf_ui_label(av, g, SHELF_FONT_METRIC, SHELF_COL_ON_PRIMARY);
        lv_obj_center(glyph);

        lv_obj_t * name = shelf_ui_label(card, g_home_artist_names[i],
                                         SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
        lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(name, 0, 124);
        lv_obj_set_size(name, 116, 22);
    }

    if (g_home_album_count == 0) {
        lv_obj_t * l = shelf_ui_label(g_home_albums_row, "暂无专辑",
                                      SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(l, 0, 44);
    }
    for (int i = 0; i < g_home_album_count; i++) {
        lv_obj_t * card = shelf_ui_box(g_home_albums_row, i * 162, 0, 148, 184);
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(card, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_set_style_opa(card, 195, LV_STATE_PRESSED);
        lv_obj_add_event_cb(card, home_album_cb, LV_EVENT_SHORT_CLICKED,
                            (void *) (intptr_t) i);

        const char * caption = g_showing_recent
            ? g_tracks[g_album_tracks[i]].title : g_home_album_names[i];
        uint32_t col = ceramic_color(caption, 1);

        lv_obj_t * cover = shelf_ui_box(card, 0, 0, 148, 148);
        lv_obj_clear_flag(cover, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_radius(cover, SHELF_RAD_MD, 0);
        lv_obj_set_style_clip_corner(cover, true, 0);
        lv_obj_set_style_bg_color(cover, lv_color_hex(col), 0);
        lv_obj_set_style_bg_opa(cover, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(cover, 1, 0);
        lv_obj_set_style_border_color(cover, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);

        if (art_count < HOME_ITEMS * 2)
            art_requests[art_count++] = (art_request_t) {cover, g_album_tracks[i], 148};

        char g[8];
        first_glyph(caption, g);
        lv_obj_t * glyph = shelf_ui_label(cover, g, SHELF_FONT_METRIC, SHELF_COL_ON_PRIMARY);
        lv_obj_center(glyph);

        lv_obj_t * title = shelf_ui_label(card, caption, SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
        lv_label_set_long_mode(title, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_pos(title, 2, 156);
        lv_obj_set_size(title, 144, 22);
    }

    if (art_count) art_timer = lv_timer_create(art_tick, 50, NULL);
    lv_obj_scroll_to_x(g_home_artists_row, 0, LV_ANIM_OFF);
    lv_obj_scroll_to_x(g_home_albums_row, 0, LV_ANIM_OFF);
}

static void home_update_hero(const shelf_audio_state_t * st, bool have_track)
{
    if (!g_home_hero || !g_home_hero_title || !g_home_hero_artist) return;
    const char * title = "暂无播放";
    const char * artist = "从曲库选择音乐";
    if (have_track && st) {
        title = st->title[0] ? st->title : "未知曲目";
        if (st->track >= 0 && st->track < g_track_count && g_tracks) {
            artist = track_artist_name(&g_tracks[st->track]);
        } else {
            artist = "未知艺人";
        }
    }
    int id = have_track && st ? st->track : -1;
    bool playing = id >= 0 && st->state == SHELF_AUDIO_PLAYING;

    if (id != g_home_current || playing != g_home_playing ||
        strcmp(title, g_home_title_cache) != 0) {
        snprintf(g_home_title_cache, sizeof(g_home_title_cache), "%s", title);
        g_home_current = id;
        g_home_playing = playing;
        lv_label_set_text(g_home_hero_title, title);
        lv_label_set_text(g_home_hero_artist, artist);
        shelf_icon_set(g_home_hero_play_icon, playing ? "pause_fill" : "play_arrow_fill");
        shelf_icon_set(g_home_bar_play, playing ? "pause_fill" : "play_arrow_fill");
        vinyl_art_set_theme(&g_home_hero_vinyl, have_track, title);

        if (g_home_hero_badge_dot && g_home_hero_badge_lbl) {
            lv_obj_set_style_bg_color(g_home_hero_badge_dot,
                lv_color_hex(playing ? SHELF_DARK_PRIMARY :
                             (id >= 0 ? SHELF_COL_WARNING : SHELF_DARK_ON_MUTED)), 0);
            lv_label_set_text(g_home_hero_badge_lbl,
                              playing ? "正在播放" : (id >= 0 ? "已暂停" : "待机"));
        }
        if (playing) lv_label_set_text_fmt(g_home_bar_title, "%s · %s", title, artist);
        else lv_label_set_text(g_home_bar_title, "音乐");

        bool liked = false;
        if (id >= 0 && g_tracks && id < g_track_count && g_tracks[id].artist[0]) {
            char name[SHELF_ARTIST_NAME_MAX];
            primary_artist_name(id, name);
            liked = artist_favorite(name, false);
        }
        if (playing && remember_track(id)) home_build_library_rows();
        shelf_icon_set(g_home_like, liked ? "thumb_up_fill" : "thumb_up");
        lv_obj_set_style_image_recolor(g_home_like,
            lv_color_hex(liked ? SHELF_DARK_PRIMARY : SHELF_DARK_ON_SURFACE), 0);
        lv_obj_set_style_opa(g_home_like,
            (id < 0 || !g_tracks || id >= g_track_count || !g_tracks[id].artist[0])
            ? LV_OPA_50 : LV_OPA_COVER, 0);
    }

    int shuffled = (st && strcmp(st->mode, "shuffle") == 0) ? 1 : 0;
    if (g_home_shuffle && shuffled != g_home_last_shuffled) {
        g_home_last_shuffled = shuffled;
        lv_obj_set_style_image_recolor(g_home_shuffle,
            lv_color_hex(shuffled ? SHELF_DARK_PRIMARY : SHELF_DARK_ON_SURFACE), 0);
        lv_obj_set_style_bg_opa(lv_obj_get_parent(g_home_shuffle), shuffled ? 36 : 0, 0);
    }

    hero_sync_cover();

    if (!(g_scrub_active && !g_scrub_is_wps) && g_home_hero_progress) {
        uint64_t dur = (have_track && st && st->state != SHELF_AUDIO_STOPPED) ? st->duration_ms : 0;
        uint64_t pos = (dur > 0) ? (st->position_ms > dur ? dur : st->position_ms) : 0;
        int w = dur ? (int) ((pos * (uint64_t) HOME_HERO_PROG_W) / dur) : 0;
        if (w < 0) w = 0;
        if (w > HOME_HERO_PROG_W) w = HOME_HERO_PROG_W;
        if (w != g_home_last_prog_w) {
            g_home_last_prog_w = w;
            lv_obj_set_width(g_home_hero_progress, w);
            if (g_home_hero_thumb) {
                int kx = w - 5;
                if (kx < 0) kx = 0;
                if (kx > HOME_HERO_PROG_W - 10) kx = HOME_HERO_PROG_W - 10;
                lv_obj_set_x(g_home_hero_thumb, kx);
            }
        }
        uint64_t psec = dur ? (pos / 1000u) : (uint64_t) -2;
        if (psec != g_home_last_time_sec && g_home_hero_time) {
            g_home_last_time_sec = psec;
            if (dur == 0) {
                lv_label_set_text(g_home_hero_time, "--:--");
            } else {
                char tb[32];
                shelf_audio_format_time(pos, tb, sizeof(tb));
                lv_label_set_text(g_home_hero_time, tb);
            }
        }
    }
}

static void home_appbar_set(bool show)
{
    if (!g_home_appbar || g_home_appbar_shown == show) return;
    g_home_appbar_shown = show;
    shelf_anim_move_y(g_home_appbar, show ? 16 : -72, SHELF_ANIM_SHEET_MS, NULL);
    shelf_log("music UI: home appbar %s", show ? "show" : "hide");
}

static void home_light_scroll_cb(lv_event_t * e)
{
    if (lv_event_get_code(e) != LV_EVENT_SCROLL) return;
    if (!g_home_scroll || !g_home_appbar) return;
    int sy = (int) lv_obj_get_scroll_y(g_home_scroll);
    if (sy < 0) sy = 0;
    if (!g_home_appbar_shown && sy >= 110) home_appbar_set(true);
    else if (g_home_appbar_shown && sy <= 55) home_appbar_set(false);
}

static void open_wps_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    open_wps();
}

/* ------------------------------------------- Audio Signal Path Telemetry */

static void format_sample_rate(unsigned int rate, char * out, size_t sz)
{
    if (rate == 0) {
        out[0] = '\0';
        return;
    }
    if (rate % 1000u == 0) {
        snprintf(out, sz, "%ukHz", rate / 1000u);
    } else {
        unsigned int khz = rate / 1000u;
        unsigned int dec = (rate % 1000u) / 100u;
        snprintf(out, sz, "%u.%ukHz", khz, dec);
    }
}

static void wps_build_telemetry_badge(const shelf_audio_track_t * t,
                                      const shelf_audioc_state_t * ac,
                                      const shelf_bt_state_t * bt,
                                      bool have_track,
                                      char * out, size_t sz, bool * out_hires)
{
    *out_hires = false;
    if (!have_track) {
        snprintf(out, sz, "未播放 · 音频链路");
        return;
    }

    char fmt[16] = "AUDIO";
    if (t && t->format[0]) {
        size_t i = 0;
        for (; t->format[i] && i < sizeof(fmt) - 1; i++)
            fmt[i] = (char) toupper((unsigned char) t->format[i]);
        fmt[i] = '\0';
    }

    char rate_s[24] = "";
    if (ac && ac->rate > 0) {
        format_sample_rate(ac->rate, rate_s, sizeof(rate_s));
        if (ac->rate >= 88200u) *out_hires = true;
    }

    const char * tail = "直通";
    if (bt && bt->transmit_active) {
        tail = "蓝牙";
    } else if (ac && strcmp(ac->output, "bluetooth") == 0) {
        tail = "蓝牙";
    } else if (ac && strcmp(ac->output, "usb_dac") == 0) {
        tail = "USB DAC";
    } else if (ac && ac->dsp_active) {
        if (strcmp(ac->tone_mode_name, "peq") == 0) tail = "PEQ";
        else if (strcmp(ac->tone_mode_name, "mseb") == 0) tail = "MSEB";
        else if (strcmp(ac->tone_mode_name, "graphic") == 0) tail = "GEQ";
        else tail = "DSP";
    } else {
        tail = "直通";
    }

    if (rate_s[0]) {
        snprintf(out, sz, "%s · %s · %s", fmt, rate_s, tail);
    } else {
        snprintf(out, sz, "%s · %s", fmt, tail);
    }
}

static void signal_sheet_close(void)
{
    if (g_signal_sheet) {
        if (lv_obj_is_valid(g_signal_sheet)) lv_obj_delete(g_signal_sheet);
        g_signal_sheet = NULL;
    }
}

static void signal_sheet_close_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    signal_sheet_close();
}

static void signal_goto_eq_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    signal_sheet_close();
    shelf_ui_open_settings_page("eq");
}

static void signal_goto_audio_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    signal_sheet_close();
    shelf_ui_open_settings_page("audio");
}

static void signal_add_node(lv_obj_t * card, int y, const char * icon,
                            uint32_t badge_bg, uint32_t badge_fg,
                            const char * title, const char * tag,
                            uint32_t tag_bg, uint32_t tag_fg,
                            const char * detail)
{
    lv_obj_t * box = shelf_ui_box(card, SHELF_MARGIN_X, y, SHELF_CONTENT_W, 78);
    lv_obj_set_style_bg_color(box, lv_color_hex(0x23211E), 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(box, SHELF_RAD_MD, 0);
    lv_obj_set_style_border_width(box, 1, 0);
    lv_obj_set_style_border_color(box, lv_color_hex(SHELF_DARK_OUTLINE), 0);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t * ic_bg = shelf_ui_box(box, 14, 17, 44, 44);
    lv_obj_set_style_bg_color(ic_bg, lv_color_hex(badge_bg), 0);
    lv_obj_set_style_bg_opa(ic_bg, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(ic_bg, 22, 0);
    lv_obj_clear_flag(ic_bg, LV_OBJ_FLAG_CLICKABLE);
    shelf_ui_icon(ic_bg, icon, 11, 11, 22, badge_fg);

    lv_obj_t * tl = shelf_ui_label(box, title, SHELF_FONT_BODY_LG, SHELF_DARK_ON_SURFACE);
    lv_obj_set_pos(tl, 70, 14);

    if (tag && tag[0]) {
        lv_obj_t * pill = shelf_ui_badge(box, tag, tag_bg, tag_fg);
        lv_obj_align(pill, LV_ALIGN_TOP_RIGHT, -14, 14);
    }

    lv_obj_t * dl = shelf_ui_label(box, detail, SHELF_FONT_BODY, SHELF_DARK_ON_VARIANT);
    lv_label_set_long_mode(dl, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(dl, 70, 44);
    lv_obj_set_size(dl, 356, 20);
}

static void signal_sheet_open(void)
{
    if (!g_parent_page) return;
    signal_sheet_close();

    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    bool have_st = shelf_audio_read_state(&st);
    bool have_track = have_st && st.state != SHELF_AUDIO_STOPPED && st.track >= 0;
    const shelf_audio_track_t * t = (have_track && g_tracks && st.track < g_track_count)
                                    ? &g_tracks[st.track] : NULL;

    shelf_audioc_state_t ac;
    memset(&ac, 0, sizeof(ac));
    bool have_ac = shelf_audioc_read_state(&ac);

    shelf_bt_state_t bt;
    memset(&bt, 0, sizeof(bt));
    shelf_bt_get_state(&bt);

    lv_obj_t * card = NULL;
    g_signal_sheet = shelf_ui_bottom_sheet(g_parent_page, 480, true,
                                           "音频链路", "实时数字信号处理路径",
                                           signal_sheet_close_cb, &card);
    if (!g_signal_sheet || !card) return;
    lv_obj_move_foreground(g_signal_sheet);

    /* Node 1: Source */
    char src_detail[160];
    const char * src_tag = "待机";
    uint32_t src_tag_bg = 0x2D2A26;
    uint32_t src_tag_fg = SHELF_DARK_ON_VARIANT;
    if (have_track) {
        char fmt[16] = "AUDIO";
        if (t && t->format[0]) {
            size_t i = 0;
            for (; t->format[i] && i < sizeof(fmt) - 1; i++)
                fmt[i] = (char) toupper((unsigned char) t->format[i]);
            fmt[i] = '\0';
        }
        char rate_s[24] = "44.1kHz";
        if (have_ac && ac.rate > 0) format_sample_rate(ac.rate, rate_s, sizeof(rate_s));

        const char * rg = "关闭";
        if (strcmp(st.rgain, "track") == 0) rg = "单曲";
        else if (strcmp(st.rgain, "album") == 0) rg = "专辑";

        snprintf(src_detail, sizeof(src_detail), "%s · %s · 回放增益 %s", fmt, rate_s, rg);

        if (have_ac && ac.rate >= 88200u) {
            src_tag = "Hi-Res";
            src_tag_bg = SHELF_DARK_PRIMARY_CONTAINER;
            src_tag_fg = SHELF_DARK_PRIMARY;
        } else if (strcmp(fmt, "FLAC") == 0 || strcmp(fmt, "WAV") == 0 ||
                   strcmp(fmt, "ALAC") == 0 || strcmp(fmt, "AIFF") == 0 ||
                   strcmp(fmt, "DSD") == 0) {
            src_tag = "无损";
            src_tag_bg = 0x1E332F;
            src_tag_fg = 0x5CC9B5;
        } else {
            src_tag = "本地";
        }
    } else {
        snprintf(src_detail, sizeof(src_detail), "当前未播放曲目");
    }

    signal_add_node(card, 98, "music_note",
                    have_track ? SHELF_DARK_PRIMARY_CONTAINER : 0x2B2825,
                    have_track ? SHELF_DARK_PRIMARY : SHELF_DARK_ON_VARIANT,
                    "音源", src_tag, src_tag_bg, src_tag_fg, src_detail);

    /* Signal connector 1 -> 2 */
    lv_obj_t * conn1 = shelf_ui_box(card, 55, 178, 2, 16);
    lv_obj_set_style_bg_color(conn1, lv_color_hex(have_track ? SHELF_DARK_PRIMARY : SHELF_DARK_OUTLINE), 0);
    lv_obj_set_style_bg_opa(conn1, LV_OPA_COVER, 0);

    /* Node 2: DSP */
    bool dsp_on = have_ac && ac.dsp_active;
    const char * tone_s = "直通 Bypass";
    if (have_ac) {
        if (strcmp(ac.tone_mode_name, "graphic") == 0) tone_s = "图形均衡 GEQ";
        else if (strcmp(ac.tone_mode_name, "peq") == 0) tone_s = "参数均衡 PEQ";
        else if (strcmp(ac.tone_mode_name, "mseb") == 0) tone_s = "MSEB 调音";
        else if (ac.eq_enabled) tone_s = "图形均衡 GEQ";
        else if (ac.peq_enabled) tone_s = "参数均衡 PEQ";
        else if (ac.mseb_enabled) tone_s = "MSEB 调音";
    }
    char fx_buf[96] = "";
    if (have_ac) {
        if (ac.crossfeed_enabled) strncat(fx_buf, "交叉馈送 ", sizeof(fx_buf) - strlen(fx_buf) - 1);
        if (ac.width_enabled && ac.width_pct != 100) strncat(fx_buf, "声场 ", sizeof(fx_buf) - strlen(fx_buf) - 1);
        if (ac.bass_enabled && ac.bass_level > 0) strncat(fx_buf, "低频 ", sizeof(fx_buf) - strlen(fx_buf) - 1);
        if (ac.haas_enabled && ac.haas_level > 0) strncat(fx_buf, "环绕 ", sizeof(fx_buf) - strlen(fx_buf) - 1);
        if (ac.anti_enabled && ac.anti_level > 0) strncat(fx_buf, "耐听 ", sizeof(fx_buf) - strlen(fx_buf) - 1);
    }
    char dsp_detail[160];
    if (fx_buf[0]) {
        /* trim trailing space */
        size_t fl = strlen(fx_buf);
        if (fl > 0 && fx_buf[fl - 1] == ' ') fx_buf[fl - 1] = '\0';
        snprintf(dsp_detail, sizeof(dsp_detail), "%s · %s", tone_s, fx_buf);
    } else {
        snprintf(dsp_detail, sizeof(dsp_detail), "%s · 无附加音效", tone_s);
    }

    signal_add_node(card, 196, "graphic_eq",
                    dsp_on ? SHELF_DARK_PRIMARY_CONTAINER : 0x1E332F,
                    dsp_on ? SHELF_DARK_PRIMARY : 0x5CC9B5,
                    "DSP", dsp_on ? "处理中" : "直通",
                    dsp_on ? SHELF_DARK_PRIMARY_CONTAINER : 0x1E332F,
                    dsp_on ? SHELF_DARK_PRIMARY : 0x5CC9B5,
                    dsp_detail);

    /* Signal connector 2 -> 3 */
    lv_obj_t * conn2 = shelf_ui_box(card, 55, 276, 2, 16);
    lv_obj_set_style_bg_color(conn2, lv_color_hex(have_track ? SHELF_DARK_PRIMARY : SHELF_DARK_OUTLINE), 0);
    lv_obj_set_style_bg_opa(conn2, LV_OPA_COVER, 0);

    /* Node 3: Output */
    const char * out_icon = "headphones";
    char out_detail[160];
    if (bt.transmit_active || (have_ac && strcmp(ac.output, "bluetooth") == 0)) {
        out_icon = "bluetooth_connected";
        snprintf(out_detail, sizeof(out_detail), "蓝牙音频 · %s",
                 bt.conn_name[0] ? bt.conn_name : "已连接设备");
    } else if (have_ac && strcmp(ac.output, "usb_dac") == 0) {
        out_icon = "usb";
        snprintf(out_detail, sizeof(out_detail), "USB DAC · %s",
                 ac.usb_dac_name[0] ? ac.usb_dac_name : "外接解码器");
    } else if (have_ac && ac.headphone_plugged == 1) {
        out_icon = "headphones";
        snprintf(out_detail, sizeof(out_detail), "内置 DAC · 3.5mm 耳机输出");
    } else {
        out_icon = "speaker";
        snprintf(out_detail, sizeof(out_detail), "内置 DAC · 本机音频输出");
    }

    char vol_tag[32];
    if (have_ac && ac.muted) snprintf(vol_tag, sizeof(vol_tag), "静音");
    else if (have_ac) snprintf(vol_tag, sizeof(vol_tag), "音量 %d%%", ac.volume);
    else snprintf(vol_tag, sizeof(vol_tag), "就绪");

    signal_add_node(card, 294, out_icon,
                    0x2B2825, SHELF_DARK_ON_SURFACE,
                    "输出", vol_tag, 0x2D2A26, SHELF_DARK_ON_SURFACE, out_detail);

    /* Two 1-tap shortcut pills: 音效设置 & 音频输出 */
    lv_obj_t * btn_eq = shelf_ui_button(card, 20, 394, 212, 48, SHELF_BTN_ICON_DARK,
                                        "graphic_eq", "音效设置", signal_goto_eq_cb, NULL);
    lv_obj_set_style_radius(btn_eq, SHELF_RAD_PILL, 0);

    lv_obj_t * btn_out = shelf_ui_button(card, 248, 394, 212, 48, SHELF_BTN_ICON_DARK,
                                         "headphones", "音频输出", signal_goto_audio_cb, NULL);
    lv_obj_set_style_radius(btn_out, SHELF_RAD_PILL, 0);
}

static void wps_signal_btn_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    signal_sheet_open();
}

/* ------------------------------------------- WPS Sleep Timer Bottom Sheet */

static const int k_sleep_presets[6] = { 0, -1, 15, 30, 45, 60 };
static const char * const k_sleep_labels[6] = {
    "关闭", "播完本曲", "15分", "30分", "45分", "60分"
};

static void sleep_style_dark_chip(lv_obj_t * chip, bool selected)
{
    if (!chip) return;
    lv_obj_set_style_bg_color(chip,
        lv_color_hex(selected ? SHELF_DARK_PRIMARY_CONTAINER : SHELF_DARK_SURFACE), 0);
    lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(chip, 1, 0);
    lv_obj_set_style_border_color(chip,
        lv_color_hex(selected ? SHELF_DARK_PRIMARY : SHELF_DARK_OUTLINE), 0);
    lv_obj_set_style_radius(chip, 14, 0);
    lv_obj_t * lbl = lv_obj_get_child(chip, 0);
    if (lbl && lv_obj_check_type(lbl, &lv_label_class)) {
        lv_obj_set_style_text_color(lbl,
            lv_color_hex(selected ? SHELF_DARK_PRIMARY : SHELF_DARK_ON_SURFACE), 0);
    }
}

static void sleep_sheet_close(void)
{
    if (g_sleep_sheet) {
        if (lv_obj_is_valid(g_sleep_sheet)) lv_obj_delete(g_sleep_sheet);
        g_sleep_sheet = NULL;
    }
    for (int i = 0; i < 6; i++) g_sleep_chips[i] = NULL;
    memset(&g_sleep_shutdown_sw, 0, sizeof(g_sleep_shutdown_sw));
}

static void sleep_sheet_close_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    sleep_sheet_close();
}

static void sleep_chip_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= 6) return;

    int val = k_sleep_presets[idx];
    bool sd = g_sleep_shutdown_pref;

    if (val == 0) {
        shelf_audio_sleep_off();
        music_show_toast("已关闭睡眠定时");
    } else if (val < 0) {
        shelf_audio_sleep_track(sd);
        music_show_toast(sd ? "播完本曲后自动关机" : "播完本曲后停止播放");
    } else {
        shelf_audio_sleep_timer(val, sd);
        char msg[64];
        snprintf(msg, sizeof(msg), "%d 分钟后%s", val, sd ? "自动关机" : "暂停播放");
        music_show_toast(msg);
    }
    sleep_sheet_close();
    shelf_music_ui_update();
}

static void sleep_shutdown_toggle_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    g_sleep_shutdown_pref = !g_sleep_shutdown_pref;
    shelf_ui_switch_set(&g_sleep_shutdown_sw, g_sleep_shutdown_pref, true);

    /* If a sleep timer is already running, re-apply with updated shutdown flag */
    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    if (shelf_audio_read_state(&st)) {
        if (strcmp(st.sleep_mode, "track") == 0) {
            shelf_audio_sleep_track(g_sleep_shutdown_pref);
        } else if (strcmp(st.sleep_mode, "timer") == 0 && st.sleep_rem > 0) {
            int mins = (st.sleep_rem + 59) / 60;
            if (mins < 1) mins = 1;
            shelf_audio_sleep_timer(mins, g_sleep_shutdown_pref);
        }
    }
}

static void sleep_sheet_open(void)
{
    if (!g_parent_page) return;
    sleep_sheet_close();

    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    bool have = shelf_audio_read_state(&st);
    int cur_sel = 0;
    if (have) {
        if (strcmp(st.sleep_mode, "track") == 0) {
            cur_sel = 1;
            g_sleep_shutdown_pref = st.sleep_shutdown;
        } else if (strcmp(st.sleep_mode, "timer") == 0 && st.sleep_rem > 0) {
            int mins = (st.sleep_rem + 59) / 60;
            if (mins <= 15) cur_sel = 2;
            else if (mins <= 30) cur_sel = 3;
            else if (mins <= 45) cur_sel = 4;
            else cur_sel = 5;
            g_sleep_shutdown_pref = st.sleep_shutdown;
        }
    }

    lv_obj_t * card = NULL;
    g_sleep_sheet = shelf_ui_bottom_sheet(g_parent_page, 340, true,
                                          "睡眠定时", "到点平滑淡出并停止播放",
                                          sleep_sheet_close_cb, &card);
    if (!g_sleep_sheet || !card) return;
    lv_obj_move_foreground(g_sleep_sheet);

    for (int i = 0; i < 6; i++) {
        int col = i % 3;
        int row = i / 3;
        int cx = 20 + col * 152;
        int cy = 102 + row * 58;
        lv_obj_t * chip = shelf_ui_box(card, cx, cy, 136, 46);
        lv_obj_add_flag(chip, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(chip, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_style(chip, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
        lv_obj_add_event_cb(chip, sleep_chip_cb, LV_EVENT_SHORT_CLICKED,
                            (void *) (intptr_t) i);

        lv_obj_t * lbl = shelf_ui_label(chip, k_sleep_labels[i], SHELF_FONT_BODY,
                                        SHELF_DARK_ON_SURFACE);
        lv_obj_center(lbl);
        sleep_style_dark_chip(chip, i == cur_sel);
        g_sleep_chips[i] = chip;
    }

    shelf_ui_divider(card, SHELF_MARGIN_X, 224, SHELF_CONTENT_W, true);

    lv_obj_t * sd_title = shelf_ui_label(card, "停播后自动关机",
                                         SHELF_FONT_BODY_LG, SHELF_DARK_ON_SURFACE);
    lv_obj_set_pos(sd_title, SHELF_MARGIN_X, 242);

    lv_obj_t * sd_sub = shelf_ui_label(card, "睡眠定时结束后关闭播放器电源",
                                       SHELF_FONT_BODY, SHELF_DARK_ON_VARIANT);
    lv_obj_set_pos(sd_sub, SHELF_MARGIN_X, 270);

    shelf_ui_switch_create(&g_sleep_shutdown_sw, card,
                           SHELF_W - SHELF_MARGIN_X - 56, 244,
                           g_sleep_shutdown_pref, SHELF_DARK_PRIMARY,
                           sleep_shutdown_toggle_cb, NULL);
}

static void wps_sleep_btn_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    sleep_sheet_open();
}

/* ------------------------------------------- Track Long-Press Action Sheet */

static void track_detail_close(void)
{
    if (g_track_detail_modal) {
        if (lv_obj_is_valid(g_track_detail_modal)) lv_obj_delete(g_track_detail_modal);
        g_track_detail_modal = NULL;
    }
}

static void track_detail_close_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    track_detail_close();
}

static void track_detail_card_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
}

static void track_detail_open(int lib_idx)
{
    if (!g_parent_page || !g_tracks || lib_idx < 0 || lib_idx >= g_track_count) return;
    track_detail_close();

    const shelf_audio_track_t * t = &g_tracks[lib_idx];

    g_track_detail_modal = shelf_ui_box(g_parent_page, 0, 0, SHELF_W, SHELF_H);
    lv_obj_add_style(g_track_detail_modal, &g_shelf_styles.scrim, 0);
    lv_obj_add_flag(g_track_detail_modal, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_track_detail_modal, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_track_detail_modal, track_detail_close_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_move_foreground(g_track_detail_modal);

    const int cw = 416;
    const int ch = 396;
    lv_obj_t * card = shelf_ui_card_create(g_track_detail_modal,
                                           (SHELF_W - cw) / 2, (SHELF_H - ch) / 2, cw, ch);
    lv_obj_set_style_radius(card, SHELF_RAD_XXL, 0);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(card, track_detail_card_cb, LV_EVENT_SHORT_CLICKED, NULL);

    lv_obj_t * hdr = shelf_ui_label(card, "曲目详情", SHELF_FONT_TITLE_MD, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(hdr, 24, 22);
    shelf_ui_divider(card, 24, 58, cw - 48, false);

    char fmt_dur[64];
    char dur_s[24] = "--:--";
    if (t->duration_ms > 0) shelf_audio_format_time(t->duration_ms, dur_s, sizeof(dur_s));
    char fmt[16] = "AUDIO";
    if (t->format[0]) {
        size_t i = 0;
        for (; t->format[i] && i < sizeof(fmt) - 1; i++)
            fmt[i] = (char) toupper((unsigned char) t->format[i]);
        fmt[i] = '\0';
    }
    snprintf(fmt_dur, sizeof(fmt_dur), "%s · %s", fmt, dur_s);

    /* Show clean relative path by stripping common root prefixes */
    const char * rel = t->path;
    const char * root = shelf_root();
    if (root && root[0] && strncmp(rel, root, strlen(root)) == 0) {
        rel += strlen(root);
        if (*rel == '/') rel++;
    } else if (strncmp(rel, "/mnt/sd/", 8) == 0) {
        rel += 8;
    }

    const char * keys[5] = { "曲名", "艺人", "专辑", "规格", "路径" };
    const char * vals[5] = {
        t->title[0] ? t->title : "未知曲目",
        track_artist_name(t),
        track_album_name(t),
        fmt_dur,
        rel[0] ? rel : t->path
    };

    int y = 72;
    for (int i = 0; i < 5; i++) {
        lv_obj_t * kl = shelf_ui_label(card, keys[i], SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(kl, 24, y);
        lv_obj_set_width(kl, 48);

        lv_obj_t * vl = shelf_ui_label(card, vals[i], SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
        lv_obj_set_pos(vl, 78, y - 1);
        lv_obj_set_width(vl, cw - 102);
        if (i == 4) {
            lv_label_set_long_mode(vl, LV_LABEL_LONG_MODE_WRAP);
            lv_obj_set_style_max_height(vl, 76, 0);
        } else {
            lv_label_set_long_mode(vl, LV_LABEL_LONG_MODE_DOTS);
        }
        y += (i == 4) ? 80 : 42;
    }

    shelf_ui_button(card, 24, ch - 68, cw - 48, 48, SHELF_BTN_SECONDARY,
                    NULL, "关闭", track_detail_close_cb, NULL);
}

static void track_sheet_close(void)
{
    if (g_track_sheet) {
        if (lv_obj_is_valid(g_track_sheet)) lv_obj_delete(g_track_sheet);
        g_track_sheet = NULL;
    }
    g_track_sheet_idx = -1;
}

static void track_sheet_close_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    track_sheet_close();
}

static void track_action_next_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = g_track_sheet_idx;
    track_sheet_close();
    if (idx < 0) return;
    if (shelf_audio_queue_insert_next(idx) == 0) {
        music_show_toast("已添加到下一首播放");
    } else {
        music_show_toast("操作失败");
    }
}

static void track_action_append_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = g_track_sheet_idx;
    track_sheet_close();
    if (idx < 0) return;
    if (shelf_audio_queue_append(idx) == 0) {
        music_show_toast("已加入播放队尾");
    } else {
        music_show_toast("操作失败");
    }
}

static void track_action_detail_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = g_track_sheet_idx;
    track_sheet_close();
    if (idx >= 0) track_detail_open(idx);
}

static void track_sheet_open(int lib_idx)
{
    if (!g_parent_page || !g_tracks || lib_idx < 0 || lib_idx >= g_track_count) return;
    track_sheet_close();

    g_track_sheet_idx = lib_idx;
    const shelf_audio_track_t * t = &g_tracks[lib_idx];
    char sub[256];
    snprintf(sub, sizeof(sub), "%s · %s", track_artist_name(t), track_album_name(t));

    lv_obj_t * card = NULL;
    g_track_sheet = shelf_ui_bottom_sheet(g_parent_page, 316, false,
                                          t->title[0] ? t->title : "未知曲目",
                                          sub, track_sheet_close_cb, &card);
    if (!g_track_sheet || !card) return;
    lv_obj_move_foreground(g_track_sheet);

    lv_obj_t * grp = shelf_ui_card_group(card, 98, 192);
    shelf_ui_list_row(grp, 0, 64, false,
                      "play_arrow_fill", SHELF_COL_PRIMARY_CONTAINER, SHELF_COL_PRIMARY,
                      "下一首播放", "插播到当前曲目之后", NULL, false,
                      track_action_next_cb, NULL);
    shelf_ui_list_row(grp, 64, 64, false,
                      "queue_music", SHELF_COL_SECONDARY_CONTAINER, SHELF_COL_SECONDARY,
                      "加入队尾", "追加到当前播放队列末尾", NULL, false,
                      track_action_append_cb, NULL);
    shelf_ui_list_row(grp, 128, 64, true,
                      "info", SHELF_COL_SURFACE_LOW, SHELF_COL_ON_SURFACE_VARIANT,
                      "曲目详情", "查看格式、时长与文件路径", NULL, true,
                      track_action_detail_cb, NULL);
}

/* ------------------------------------------- Full-Screen Warm Obsidian WPS */

typedef struct {
    int sx, sy, sw, sh;
    int ex, ey, ew, eh;
} wps_rect_anim_t;

static wps_rect_anim_t g_wps_rect;
static int             g_wps_press_y;
static bool            g_wps_dragging;
static int             g_wps_drag_dy;
static int             g_wps_last_drag_abs;

static void wps_cover_resize_inner(int w, int h)
{
    if (g_wps_cover_img) {
        lv_obj_set_pos(g_wps_cover_img, 0, 0);
        lv_obj_set_size(g_wps_cover_img, w, h);
        lv_image_set_scale(g_wps_cover_img, 256);
        lv_image_set_inner_align(g_wps_cover_img, LV_IMAGE_ALIGN_COVER);
    }
    vinyl_art_layout(&g_wps_vinyl, w, h);
}

static void wps_cover_anim_exec(void * var, int32_t v)
{
    lv_obj_t * obj = (lv_obj_t *) var;
    int x = g_wps_rect.sx + (g_wps_rect.ex - g_wps_rect.sx) * v / 1000;
    int y = g_wps_rect.sy + (g_wps_rect.ey - g_wps_rect.sy) * v / 1000;
    int w = g_wps_rect.sw + (g_wps_rect.ew - g_wps_rect.sw) * v / 1000;
    int h = g_wps_rect.sh + (g_wps_rect.eh - g_wps_rect.sh) * v / 1000;
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    wps_cover_resize_inner(w, h);
}

static void wps_cover_target(bool lyrics, int * x, int * y, int * w, int * h)
{
    if (lyrics) {
        *x = 368; *y = 92; *w = 84; *h = 84;
        return;
    }
    if (g_wps_layout == 1) {
        *x = 70; *y = 96; *w = 340; *h = 340;
    } else if (g_wps_layout == 2) {
        *x = 140; *y = 128; *w = 200; *h = 200;
    } else {
        *x = 90; *y = 104; *w = 300; *h = 300;
    }
}

static void wps_cover_move(int x, int y, int w, int h, bool animate)
{
    if (!g_wps_cover) return;
    lv_anim_delete(g_wps_cover, wps_cover_anim_exec);
    g_wps_rect.sx = lv_obj_get_x(g_wps_cover);
    g_wps_rect.sy = lv_obj_get_y(g_wps_cover);
    g_wps_rect.sw = lv_obj_get_width(g_wps_cover);
    g_wps_rect.sh = lv_obj_get_height(g_wps_cover);
    g_wps_rect.ex = x; g_wps_rect.ey = y;
    g_wps_rect.ew = w; g_wps_rect.eh = h;
    if (!animate) {
        lv_obj_set_pos(g_wps_cover, x, y);
        lv_obj_set_size(g_wps_cover, w, h);
        wps_cover_resize_inner(w, h);
        return;
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, g_wps_cover);
    lv_anim_set_values(&a, 0, 1000);
    lv_anim_set_duration(&a, SHELF_ANIM_SHEET_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, wps_cover_anim_exec);
    lv_anim_start(&a);
}

static void wps_sync_cover(void)
{
    if (!g_wps_cover_img) return;
    if (g_cover_valid && g_cover_track[0]) {
        if (g_cover_pixels_mode) {
            lv_image_set_src(g_wps_cover_img, &g_cover_dsc);
            wps_cover_resize_inner(lv_obj_get_width(g_wps_cover), lv_obj_get_height(g_wps_cover));
        } else if (g_cover_path_src[0]) {
            char src[920];
            snprintf(src, sizeof(src), "S:%s", g_cover_path_src);
            lv_image_set_src(g_wps_cover_img, src);
            wps_cover_resize_inner(lv_obj_get_width(g_wps_cover), lv_obj_get_height(g_wps_cover));
        }
        lv_obj_clear_flag(g_wps_cover_img, LV_OBJ_FLAG_HIDDEN);
        if (g_wps_vinyl.root) lv_obj_add_flag(g_wps_vinyl.root, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(g_wps_cover_img, LV_OBJ_FLAG_HIDDEN);
        if (g_wps_vinyl.root) lv_obj_remove_flag(g_wps_vinyl.root, LV_OBJ_FLAG_HIDDEN);
    }
}

static void wps_sync_marquee(void)
{
    if (!g_wps_title || !g_wps_artist) return;
    bool want = g_wps_open && shelf_power_screen_is_on();
    if (want == g_wps_marquee_on) return;
    g_wps_marquee_on = want;
    if (want) {
        uint32_t spd = lv_anim_speed_clamped(25, 300, 12000);
        lv_obj_set_style_anim_duration(g_wps_title, spd, LV_PART_MAIN);
        lv_label_set_long_mode(g_wps_title, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
        lv_obj_set_style_anim_duration(g_wps_artist, spd, LV_PART_MAIN);
        lv_label_set_long_mode(g_wps_artist, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
    } else {
        lv_label_set_long_mode(g_wps_title, LV_LABEL_LONG_MODE_DOTS);
        lv_label_set_long_mode(g_wps_artist, LV_LABEL_LONG_MODE_DOTS);
    }
}

static void wps_apply_layout(bool animate)
{
    if (!g_wps_root) return;
    lv_obj_set_style_bg_color(g_wps_root, lv_color_hex(SHELF_DARK_CANVAS), 0);

    int x, y, w, h;
    wps_cover_target(g_wps_lyrics_mode, &x, &y, &w, &h);
    wps_cover_move(x, y, w, h, animate);

    if (g_wps_lyrics_mode) {
        lv_obj_set_pos(g_wps_title, 24, 102);
        lv_obj_set_size(g_wps_title, 326, 28);
        lv_obj_set_style_text_align(g_wps_title, LV_TEXT_ALIGN_LEFT, 0);
        set_font(g_wps_title, SHELF_FONT_BODY_LG);

        lv_obj_set_pos(g_wps_artist, 24, 134);
        lv_obj_set_size(g_wps_artist, 326, 20);
        lv_obj_set_style_text_align(g_wps_artist, LV_TEXT_ALIGN_LEFT, 0);

        if (g_wps_format_pill) lv_obj_add_flag(g_wps_format_pill, LV_OBJ_FLAG_HIDDEN);
    } else {
        int ty = (g_wps_layout == 1) ? 452 : (g_wps_layout == 2 ? 356 : 426);
        lv_obj_set_pos(g_wps_title, 28, ty);
        lv_obj_set_size(g_wps_title, 424, 38);
        lv_obj_set_style_text_align(g_wps_title, LV_TEXT_ALIGN_CENTER, 0);
        set_font(g_wps_title, SHELF_FONT_TITLE_LG);

        lv_obj_set_pos(g_wps_artist, 28, ty + 42);
        lv_obj_set_size(g_wps_artist, 424, 22);
        lv_obj_set_style_text_align(g_wps_artist, LV_TEXT_ALIGN_CENTER, 0);

        if (g_wps_format_pill) {
            lv_obj_remove_flag(g_wps_format_pill, LV_OBJ_FLAG_HIDDEN);
            lv_obj_align(g_wps_format_pill, LV_ALIGN_TOP_MID, 0, ty + 72);
        }
    }

    if (g_wps_lyrics_icon) {
        lv_obj_set_style_image_recolor(g_wps_lyrics_icon,
            lv_color_hex(g_wps_lyrics_mode ? SHELF_DARK_PRIMARY : SHELF_DARK_ON_VARIANT), 0);
    }
}

static void wps_lyrics_hide_done(lv_anim_t * a)
{
    (void) a;
    if (!g_wps_lyrics_mode && g_wps_lyrics_panel)
        lv_obj_add_flag(g_wps_lyrics_panel, LV_OBJ_FLAG_HIDDEN);
}

static void wps_set_lyrics_mode(bool lyrics, bool animate)
{
    if (!g_wps_root) return;
    g_wps_lyrics_mode = lyrics;
    if (g_wps_lyrics_panel) {
        if (lyrics) {
            lv_obj_remove_flag(g_wps_lyrics_panel, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(g_wps_cover);
            if (animate)
                shelf_anim_opa(g_wps_lyrics_panel, LV_OPA_TRANSP, LV_OPA_COVER,
                               SHELF_ANIM_TAB_MS, NULL);
            else
                lv_obj_set_style_opa(g_wps_lyrics_panel, LV_OPA_COVER, 0);
        } else {
            if (animate)
                shelf_anim_opa(g_wps_lyrics_panel, LV_OPA_COVER, LV_OPA_TRANSP,
                               SHELF_ANIM_MICRO_MS, wps_lyrics_hide_done);
            else {
                lv_obj_set_style_opa(g_wps_lyrics_panel, LV_OPA_COVER, 0);
                lv_obj_add_flag(g_wps_lyrics_panel, LV_OBJ_FLAG_HIDDEN);
            }
        }
    }
    wps_apply_layout(animate);
    if (g_wps_cover_img && !g_cover_valid)
        lv_obj_add_flag(g_wps_cover_img, LV_OBJ_FLAG_HIDDEN);
}

static void wps_cover_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (g_wps_last_drag_abs > 24) return;
    wps_set_lyrics_mode(!g_wps_lyrics_mode, true);
}

static void wps_lyrics_btn_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    wps_set_lyrics_mode(!g_wps_lyrics_mode, true);
}

static void wps_gesture_cb(lv_event_t * e)
{
    lv_indev_t * indev = lv_event_get_indev(e);
    if (!indev) return;
    lv_dir_t dir = lv_indev_get_gesture_dir(indev);
    if (dir == LV_DIR_LEFT) {
        shelf_audio_command("next");
    } else if (dir == LV_DIR_RIGHT) {
        shelf_audio_command("prev");
    } else if (dir == LV_DIR_BOTTOM && !g_wps_lyrics_mode) {
        g_wps_dragging = false;
        g_wps_drag_dy = 0;
        close_wps();
    }
}

static void wps_press_cb(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        lv_indev_t * indev = lv_indev_active();
        if (!indev) return;
        lv_point_t p;
        lv_indev_get_point(indev, &p);
        g_wps_press_y = (int) p.y;
        g_wps_dragging = true;
        g_wps_drag_dy = 0;
        g_wps_last_drag_abs = 0;
        return;
    }
    if (!g_wps_dragging) return;
    if (code == LV_EVENT_PRESSING) {
        lv_indev_t * indev = lv_indev_active();
        if (!indev) return;
        lv_point_t p;
        lv_indev_get_point(indev, &p);
        int dy = (int) p.y - g_wps_press_y;
        g_wps_drag_dy = dy;
        int tx, ty, tw, th;
        if (!g_wps_lyrics_mode && dy < 0) {
            lv_obj_set_y(g_wps_root, 0);
            wps_cover_target(false, &tx, &ty, &tw, &th);
            int off = dy / 4;
            if (off < -42) off = -42;
            lv_obj_set_y(g_wps_cover, ty + off);
            if (g_wps_lyrics_panel && -dy > 30) {
                lv_obj_remove_flag(g_wps_lyrics_panel, LV_OBJ_FLAG_HIDDEN);
                lv_obj_set_style_opa(g_wps_lyrics_panel,
                    (lv_opa_t) (-dy * 2 > 220 ? 220 : -dy * 2), 0);
            }
        } else if (!g_wps_lyrics_mode && dy > 16) {
            /* Pull-down preview to dismiss WPS */
            int off = dy / 2;
            if (off > 160) off = 160;
            lv_obj_set_y(g_wps_root, off);
        } else if (g_wps_lyrics_mode && dy > 0) {
            wps_cover_target(true, &tx, &ty, &tw, &th);
            int off = dy / 5;
            if (off > 26) off = 26;
            lv_obj_set_pos(g_wps_cover, tx + off, ty);
        }
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        int dy = g_wps_drag_dy;
        g_wps_last_drag_abs = dy < 0 ? -dy : dy;
        g_wps_dragging = false;
        g_wps_drag_dy = 0;
        if (!g_wps_lyrics_mode && dy > 76) {
            close_wps();
        } else if (!g_wps_lyrics_mode && dy < -64) {
            lv_obj_set_y(g_wps_root, 0);
            wps_set_lyrics_mode(true, true);
        } else if (g_wps_lyrics_mode && dy > 64) {
            wps_set_lyrics_mode(false, true);
        } else {
            if (lv_obj_get_y(g_wps_root) != 0)
                shelf_anim_move_y(g_wps_root, 0, SHELF_ANIM_MICRO_MS, NULL);
            int x, y, w, h;
            wps_cover_target(g_wps_lyrics_mode, &x, &y, &w, &h);
            wps_cover_move(x, y, w, h, true);
            if (!g_wps_lyrics_mode && g_wps_lyrics_panel) {
                lv_obj_set_style_opa(g_wps_lyrics_panel, LV_OPA_COVER, 0);
                lv_obj_add_flag(g_wps_lyrics_panel, LV_OBJ_FLAG_HIDDEN);
            }
        }
    }
}

static void wps_close_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    close_wps();
}

static void wps_build(void)
{
    if (g_wps_root) return;
    g_wps_root = shelf_ui_page_create(g_parent_page, true);
    lv_obj_add_flag(g_wps_root, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_wps_root, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_wps_root, wps_press_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_wps_root, wps_press_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(g_wps_root, wps_press_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(g_wps_root, wps_press_cb, LV_EVENT_PRESS_LOST, NULL);
    lv_obj_add_event_cb(g_wps_root, wps_gesture_cb, LV_EVENT_GESTURE, NULL);

    /* Top bar: Back (44,52) | Centered "正在播放" | Sleep Timer | Queue (436,52) */
    g_wps_back_btn = shelf_ui_button(g_wps_root, 20, 28, 48, 48,
                                     SHELF_BTN_ICON_DARK, "expand_more", NULL,
                                     wps_close_cb, NULL);

    lv_obj_t * heading = shelf_ui_label(g_wps_root, "正在播放", SHELF_FONT_BODY,
                                        SHELF_DARK_ON_VARIANT);
    lv_obj_set_pos(heading, 140, 42);
    lv_obj_set_width(heading, 200);
    lv_obj_set_style_text_align(heading, LV_TEXT_ALIGN_CENTER, 0);

    g_wps_sleep_btn = shelf_ui_box(g_wps_root, 356, 28, 48, 48);
    lv_obj_add_flag(g_wps_sleep_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_wps_sleep_btn, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(g_wps_sleep_btn, &g_shelf_styles.btn_icon_dark, 0);
    lv_obj_add_style(g_wps_sleep_btn, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
    lv_obj_add_event_cb(g_wps_sleep_btn, wps_sleep_btn_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_wps_sleep_icon = shelf_ui_icon(g_wps_sleep_btn, "timer", 12, 12, 22, SHELF_DARK_ON_SURFACE);

    /* Preserves exact (436, 52) center for main_preview.c music-wps-queue */
    g_wps_queue_btn = shelf_ui_button(g_wps_root, 412, 28, 48, 48,
                                      SHELF_BTN_ICON_DARK, "queue_music", NULL,
                                      queue_open_cb, NULL);

    /* Album Cover: r=20 + crisp 1px #2E2C29 rim + geometric vector vinyl fallback */
    g_wps_cover = shelf_ui_box(g_wps_root, 90, 104, 300, 300);
    lv_obj_add_flag(g_wps_cover, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_wps_cover, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_radius(g_wps_cover, SHELF_RAD_LG, 0);
    lv_obj_set_style_clip_corner(g_wps_cover, true, 0);
    lv_obj_set_style_border_width(g_wps_cover, 1, 0);
    lv_obj_set_style_border_color(g_wps_cover, lv_color_hex(0x2E2C29), 0);
    lv_obj_add_event_cb(g_wps_cover, wps_cover_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_add_event_cb(g_wps_cover, wps_press_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_wps_cover, wps_press_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(g_wps_cover, wps_press_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(g_wps_cover, wps_press_cb, LV_EVENT_PRESS_LOST, NULL);
    lv_obj_add_event_cb(g_wps_cover, wps_gesture_cb, LV_EVENT_GESTURE, NULL);

    vinyl_art_create(&g_wps_vinyl, g_wps_cover, 300);

    g_wps_cover_img = lv_image_create(g_wps_cover);
    lv_obj_set_pos(g_wps_cover_img, 0, 0);
    lv_obj_set_size(g_wps_cover_img, 300, 300);
    lv_obj_clear_flag(g_wps_cover_img, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(g_wps_cover_img, LV_OBJ_FLAG_HIDDEN);

    g_wps_title = shelf_ui_label(g_wps_root, "未播放", SHELF_FONT_TITLE_LG, SHELF_DARK_ON_SURFACE);
    lv_label_set_long_mode(g_wps_title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(g_wps_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(g_wps_title, 28, 426);
    lv_obj_set_size(g_wps_title, 424, 38);

    g_wps_artist = shelf_ui_label(g_wps_root, "Shelf 音乐", SHELF_FONT_BODY, SHELF_DARK_ON_VARIANT);
    lv_label_set_long_mode(g_wps_artist, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(g_wps_artist, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(g_wps_artist, 28, 468);
    lv_obj_set_size(g_wps_artist, 424, 22);

    /* Tappable Live Dynamic Telemetry Pill (>=44px hit pad via ext_click_area) */
    g_wps_format_pill = shelf_ui_box(g_wps_root, 0, 498, LV_SIZE_CONTENT, 26);
    lv_obj_add_flag(g_wps_format_pill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_wps_format_pill, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_ext_click_area(g_wps_format_pill, 10);
    lv_obj_set_style_bg_color(g_wps_format_pill, lv_color_hex(SHELF_DARK_SURFACE_LOW), 0);
    lv_obj_set_style_bg_opa(g_wps_format_pill, LV_OPA_COVER, 0);
    lv_obj_add_style(g_wps_format_pill, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
    lv_obj_set_style_border_width(g_wps_format_pill, 1, 0);
    lv_obj_set_style_border_color(g_wps_format_pill, lv_color_hex(0x36332F), 0);
    lv_obj_set_style_radius(g_wps_format_pill, SHELF_RAD_PILL, 0);
    lv_obj_set_style_pad_hor(g_wps_format_pill, 12, 0);
    lv_obj_set_style_pad_ver(g_wps_format_pill, 4, 0);
    lv_obj_set_flex_flow(g_wps_format_pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_wps_format_pill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g_wps_format_pill, 6, 0);
    lv_obj_add_event_cb(g_wps_format_pill, wps_signal_btn_cb, LV_EVENT_SHORT_CLICKED, NULL);

    g_wps_format_dot = shelf_ui_box(g_wps_format_pill, 0, 0, 6, 6);
    lv_obj_clear_flag(g_wps_format_dot, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(g_wps_format_dot, 3, 0);
    lv_obj_set_style_bg_color(g_wps_format_dot, lv_color_hex(SHELF_DARK_PRIMARY), 0);
    lv_obj_set_style_bg_opa(g_wps_format_dot, LV_OPA_COVER, 0);
    lv_obj_add_flag(g_wps_format_dot, LV_OBJ_FLAG_HIDDEN);

    g_wps_format_lbl = shelf_ui_label(g_wps_format_pill, "未播放 · 音频链路",
                                      SHELF_FONT_CAPTION, SHELF_DARK_ON_VARIANT);
    lv_obj_clear_flag(g_wps_format_lbl, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(g_wps_format_pill, LV_ALIGN_TOP_MID, 0, 498);

    /* Synced Lyrics Panel — solid #1D1B19 surface, 1px #2E2C29 rim */
    g_wps_lyrics_panel = shelf_ui_box(g_wps_root, 20, 192, 440, 344);
    lv_obj_add_style(g_wps_lyrics_panel, &g_shelf_styles.card_dark, 0);
    lv_obj_add_flag(g_wps_lyrics_panel, LV_OBJ_FLAG_HIDDEN);
    for (int i = 0; i < LYRIC_SLOTS; i++) {
        lv_obj_t * lbl = shelf_ui_label(g_wps_lyrics_panel, "", SHELF_FONT_BODY,
                                        SHELF_DARK_ON_MUTED);
        lv_label_set_long_mode(lbl, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(lbl, 16, 12 + i * 46);
        lv_obj_set_size(lbl, 408, 34);
        lv_obj_add_flag(lbl, LV_OBJ_FLAG_HIDDEN);
        g_wps_lyrics_labels[i] = lbl;
    }
    g_wps_lyrics_msg = shelf_ui_label(g_wps_lyrics_panel, "暂无歌词",
                                      SHELF_FONT_BODY, SHELF_DARK_ON_VARIANT);
    lv_obj_set_style_text_align(g_wps_lyrics_msg, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(g_wps_lyrics_msg, 24, 138);
    lv_obj_set_size(g_wps_lyrics_msg, 392, 68);

    /* Drag-Seekable Terracotta Progress Scrubber (hit zone 416x40) */
    lv_obj_t * phit = shelf_ui_box(g_wps_root, 32, 548, WPS_PROG_W, 40);
    bind_scrubber_events(phit, true);

    lv_obj_t * ptrack = shelf_ui_box(phit, 0, 18, WPS_PROG_W, 4);
    lv_obj_clear_flag(ptrack, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(ptrack, lv_color_hex(SHELF_DARK_SURFACE_HIGH), 0);
    lv_obj_set_style_bg_opa(ptrack, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(ptrack, 2, 0);

    g_wps_progress_fill = shelf_ui_box(ptrack, 0, 0, 0, 4);
    lv_obj_clear_flag(g_wps_progress_fill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_wps_progress_fill, lv_color_hex(SHELF_COL_PRIMARY), 0);
    lv_obj_set_style_bg_opa(g_wps_progress_fill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_wps_progress_fill, 2, 0);

    g_wps_progress_knob = shelf_ui_box(phit, 0, 14, 12, 12);
    lv_obj_clear_flag(g_wps_progress_knob, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_wps_progress_knob, lv_color_hex(SHELF_DARK_ON_SURFACE), 0);
    lv_obj_set_style_bg_opa(g_wps_progress_knob, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_wps_progress_knob, 6, 0);

    g_wps_elapsed = shelf_ui_label(g_wps_root, "--:--", SHELF_FONT_CAPTION, SHELF_DARK_ON_VARIANT);
    lv_obj_set_pos(g_wps_elapsed, 32, 592);

    g_wps_total = shelf_ui_label(g_wps_root, "--:--", SHELF_FONT_CAPTION, SHELF_DARK_ON_VARIANT);
    lv_obj_set_style_text_align(g_wps_total, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(g_wps_total, 368, 592);
    lv_obj_set_size(g_wps_total, 80, 18);

    /* Transport Cluster: Mode(48) | Prev(60) | Ivory Play(76) | Next(60) | Lyrics(48) */
    lv_obj_t * mode_btn = shelf_ui_box(g_wps_root, 24, 640, 48, 48);
    lv_obj_add_flag(mode_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(mode_btn, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_radius(mode_btn, 24, 0);
    lv_obj_add_style(mode_btn, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
    lv_obj_add_event_cb(mode_btn, mode_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_wps_mode_icon = shelf_ui_icon(mode_btn, "repeat", 13, 13, 22, SHELF_DARK_ON_VARIANT);

    lv_obj_t * prev = shelf_ui_box(g_wps_root, 102, 634, 60, 60);
    lv_obj_add_flag(prev, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(prev, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(prev, &g_shelf_styles.btn_icon_dark, 0);
    lv_obj_add_style(prev, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
    lv_obj_set_style_radius(prev, 30, 0);
    lv_obj_add_event_cb(prev, prev_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    shelf_ui_icon(prev, "skip_previous_fill", 16, 16, 28, SHELF_DARK_ON_SURFACE);

    lv_obj_t * play = shelf_ui_box(g_wps_root, 202, 626, 76, 76);
    lv_obj_add_flag(play, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(play, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_bg_color(play, lv_color_hex(0xF5F3EE), 0);
    lv_obj_set_style_bg_opa(play, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(play, lv_color_hex(0xD8D4CC), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_radius(play, 38, 0);
    lv_obj_add_event_cb(play, play_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_wps_play_icon = shelf_ui_icon(play, "play_arrow_fill", 20, 20, 36, SHELF_DARK_CANVAS);

    lv_obj_t * next = shelf_ui_box(g_wps_root, 318, 634, 60, 60);
    lv_obj_add_flag(next, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(next, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(next, &g_shelf_styles.btn_icon_dark, 0);
    lv_obj_add_style(next, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
    lv_obj_set_style_radius(next, 30, 0);
    lv_obj_add_event_cb(next, next_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    shelf_ui_icon(next, "skip_next_fill", 16, 16, 28, SHELF_DARK_ON_SURFACE);

    lv_obj_t * lyr_btn = shelf_ui_box(g_wps_root, 408, 640, 48, 48);
    lv_obj_add_flag(lyr_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(lyr_btn, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_radius(lyr_btn, 24, 0);
    lv_obj_add_style(lyr_btn, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
    lv_obj_add_event_cb(lyr_btn, wps_lyrics_btn_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_wps_lyrics_icon = shelf_ui_icon(lyr_btn, "lyrics", 13, 13, 22, SHELF_DARK_ON_VARIANT);

    /* Subtle active sleep-timer countdown pill below transport row (y=716) */
    g_wps_sleep_pill = shelf_ui_box(g_wps_root, 0, 716, LV_SIZE_CONTENT, 26);
    lv_obj_add_flag(g_wps_sleep_pill, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(g_wps_sleep_pill, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_ext_click_area(g_wps_sleep_pill, 10);
    lv_obj_set_style_bg_color(g_wps_sleep_pill, lv_color_hex(SHELF_DARK_PRIMARY_CONTAINER), 0);
    lv_obj_set_style_bg_opa(g_wps_sleep_pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_wps_sleep_pill, 1, 0);
    lv_obj_set_style_border_color(g_wps_sleep_pill, lv_color_hex(SHELF_DARK_PRIMARY), 0);
    lv_obj_set_style_radius(g_wps_sleep_pill, SHELF_RAD_PILL, 0);
    lv_obj_set_style_pad_hor(g_wps_sleep_pill, 12, 0);
    lv_obj_set_style_pad_ver(g_wps_sleep_pill, 4, 0);
    lv_obj_set_flex_flow(g_wps_sleep_pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_wps_sleep_pill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g_wps_sleep_pill, 6, 0);
    lv_obj_add_event_cb(g_wps_sleep_pill, wps_sleep_btn_cb, LV_EVENT_SHORT_CLICKED, NULL);

    shelf_ui_icon(g_wps_sleep_pill, "timer", 0, 0, 14, SHELF_DARK_PRIMARY);
    g_wps_sleep_pill_lbl = shelf_ui_label(g_wps_sleep_pill, "",
                                          SHELF_FONT_CAPTION, SHELF_DARK_PRIMARY);
    lv_obj_align(g_wps_sleep_pill, LV_ALIGN_TOP_MID, 0, 716);

    lv_obj_add_flag(g_wps_root, LV_OBJ_FLAG_HIDDEN);
    wps_apply_layout(false);
}

static void wps_reset_caches(void)
{
    g_wps_last_title[0] = '\0';
    g_wps_last_artist[0] = '\0';
    g_wps_last_badge[0] = '\0';
    g_wps_last_hires = -1;
    g_wps_last_cover_key[0] = '\0';
    g_wps_last_pw = -1;
    g_wps_last_pos_sec = (uint64_t) -1;
    g_wps_last_dur_sec = (uint64_t) -1;
    g_wps_last_playing = -1;
    g_wps_last_mode[0] = '\0';
    g_wps_last_lyr_active = -3;
    g_wps_last_lyr_count = -1;
    g_wps_last_lyr_stopped = -1;
    g_wps_last_sleep[0] = '\0';
    g_wps_last_sleep_on = -1;
}

static void wps_render_lyrics(const shelf_audio_state_t * st, bool have_track)
{
    if (!g_wps_lyrics_panel || !g_wps_lyrics_mode) return;
    int stopped = (!have_track || st->state == SHELF_AUDIO_STOPPED) ? 1 : 0;
    if (stopped || g_lyrics.count == 0) {
        if (g_wps_last_lyr_stopped == stopped && g_wps_last_lyr_count == 0) return;
        g_wps_last_lyr_stopped = stopped;
        g_wps_last_lyr_count = 0;
        g_wps_last_lyr_active = -3;
        for (int i = 0; i < LYRIC_SLOTS; i++) {
            if (g_wps_lyrics_labels[i])
                lv_obj_add_flag(g_wps_lyrics_labels[i], LV_OBJ_FLAG_HIDDEN);
        }
        if (g_wps_lyrics_msg) {
            lv_label_set_text(g_wps_lyrics_msg,
                              stopped ? "暂无播放歌曲" : "暂无歌词\n把同名 .lrc 放到歌曲目录");
            lv_obj_clear_flag(g_wps_lyrics_msg, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }

    int active = g_lyrics.synced ? shelf_lyrics_line_at(&g_lyrics, st->position_ms) : -1;
    if (g_wps_last_lyr_stopped == 0 && g_wps_last_lyr_count == g_lyrics.count &&
        g_wps_last_lyr_active == active) {
        return;
    }
    g_wps_last_lyr_stopped = 0;
    g_wps_last_lyr_count = g_lyrics.count;
    g_wps_last_lyr_active = active;

    if (g_wps_lyrics_msg) lv_obj_add_flag(g_wps_lyrics_msg, LV_OBJ_FLAG_HIDDEN);

    int start = g_lyrics.count > LYRIC_SLOTS ? (active >= 0 ? active - LYRIC_CENTER : 0) : 0;
    if (start < 0) start = 0;
    int max_start = g_lyrics.count - LYRIC_SLOTS;
    if (max_start < 0) max_start = 0;
    if (start > max_start) start = max_start;

    for (int i = 0; i < LYRIC_SLOTS; i++) {
        lv_obj_t * lbl = g_wps_lyrics_labels[i];
        if (!lbl) continue;
        int idx = start + i;
        if (idx < 0 || idx >= g_lyrics.count) {
            lv_obj_add_flag(lbl, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(lbl, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(lbl, g_lyrics.lines[idx].text);
        bool cur = (idx == active);
        set_font(lbl, cur ? SHELF_FONT_TITLE_MD : SHELF_FONT_BODY);
        lv_obj_set_style_text_color(lbl,
            lv_color_hex(cur ? SHELF_DARK_ON_SURFACE : SHELF_DARK_ON_MUTED), 0);
        lv_obj_set_style_text_opa(lbl, cur ? LV_OPA_COVER : 190, 0);
    }
}

static void wps_update(const shelf_audio_state_t * st, bool have_track)
{
    if (!g_wps_root) return;
    wps_sync_marquee();

    const char * title = (have_track && st->title[0]) ? st->title : "未播放";
    if (strcmp(g_wps_last_title, title) != 0) {
        snprintf(g_wps_last_title, sizeof(g_wps_last_title), "%s", title);
        lv_label_set_text(g_wps_title, title);
        /* Preserves "♪" when !have_track instead of rendering a giant "未" */
        vinyl_art_set_theme(&g_wps_vinyl, have_track, title);
    }

    const shelf_audio_track_t * track_meta = NULL;
    char artist[256] = "Shelf 音乐";
    if (have_track && st->track >= 0 && st->track < g_track_count && g_tracks) {
        track_meta = &g_tracks[st->track];
        snprintf(artist, sizeof(artist), "%s · %s",
                 track_artist_name(track_meta),
                 track_album_name(track_meta));
    }
    if (strcmp(g_wps_last_artist, artist) != 0) {
        snprintf(g_wps_last_artist, sizeof(g_wps_last_artist), "%s", artist);
        lv_label_set_text(g_wps_artist, artist);
    }

    /* Live dynamic telemetry badge */
    shelf_audioc_state_t ac;
    memset(&ac, 0, sizeof(ac));
    bool have_ac = shelf_audioc_read_state(&ac);
    shelf_bt_state_t bt;
    memset(&bt, 0, sizeof(bt));
    shelf_bt_get_state(&bt);

    char badge[96];
    bool is_hires = false;
    wps_build_telemetry_badge(track_meta, have_ac ? &ac : NULL, &bt, have_track,
                              badge, sizeof(badge), &is_hires);
    if (g_wps_format_lbl && (strcmp(g_wps_last_badge, badge) != 0 ||
                             g_wps_last_hires != (int) is_hires)) {
        snprintf(g_wps_last_badge, sizeof(g_wps_last_badge), "%s", badge);
        g_wps_last_hires = (int) is_hires;
        lv_label_set_text(g_wps_format_lbl, badge);
        if (g_wps_format_dot) {
            if (is_hires) lv_obj_remove_flag(g_wps_format_dot, LV_OBJ_FLAG_HIDDEN);
            else lv_obj_add_flag(g_wps_format_dot, LV_OBJ_FLAG_HIDDEN);
        }
        if (g_wps_format_pill && !g_wps_lyrics_mode) {
            int ty = (g_wps_layout == 1) ? 452 : (g_wps_layout == 2 ? 356 : 426);
            lv_obj_align(g_wps_format_pill, LV_ALIGN_TOP_MID, 0, ty + 72);
        }
    }

    /* Sleep timer countdown pill & button highlight */
    bool sleep_on = (strcmp(st->sleep_mode, "track") == 0) ||
                    (strcmp(st->sleep_mode, "timer") == 0 && st->sleep_rem > 0);
    char sleep_txt[48] = "";
    if (strcmp(st->sleep_mode, "track") == 0) {
        snprintf(sleep_txt, sizeof(sleep_txt), "播完本曲%s", st->sleep_shutdown ? " · 关机" : "");
    } else if (strcmp(st->sleep_mode, "timer") == 0 && st->sleep_rem > 0) {
        int mm = st->sleep_rem / 60;
        int ss = st->sleep_rem % 60;
        snprintf(sleep_txt, sizeof(sleep_txt), "%02d:%02d%s", mm, ss,
                 st->sleep_shutdown ? " · 关机" : "");
    }
    if ((int) sleep_on != g_wps_last_sleep_on || strcmp(sleep_txt, g_wps_last_sleep) != 0) {
        g_wps_last_sleep_on = (int) sleep_on;
        snprintf(g_wps_last_sleep, sizeof(g_wps_last_sleep), "%s", sleep_txt);
        if (g_wps_sleep_icon) {
            lv_obj_set_style_image_recolor(g_wps_sleep_icon,
                lv_color_hex(sleep_on ? SHELF_DARK_PRIMARY : SHELF_DARK_ON_SURFACE), 0);
        }
        if (g_wps_sleep_pill && g_wps_sleep_pill_lbl) {
            if (sleep_on) {
                lv_label_set_text(g_wps_sleep_pill_lbl, sleep_txt);
                lv_obj_remove_flag(g_wps_sleep_pill, LV_OBJ_FLAG_HIDDEN);
                lv_obj_align(g_wps_sleep_pill, LV_ALIGN_TOP_MID, 0, 716);
            } else {
                lv_obj_add_flag(g_wps_sleep_pill, LV_OBJ_FLAG_HIDDEN);
            }
        }
    }

    char ckey[1024];
    if (g_cover_valid && g_cover_track[0]) {
        snprintf(ckey, sizeof(ckey), "%d|%s", g_cover_pixels_mode ? 1 : 0,
                 g_cover_pixels_mode ? g_cover_track : g_cover_path_src);
    } else {
        ckey[0] = '\0';
    }
    if (strcmp(ckey, g_wps_last_cover_key) != 0) {
        snprintf(g_wps_last_cover_key, sizeof(g_wps_last_cover_key), "%s", ckey);
        wps_sync_cover();
    }

    if (!(g_scrub_active && g_scrub_is_wps)) {
        uint64_t dur = st->duration_ms;
        uint64_t pos = st->position_ms;
        if (!have_track || st->state == SHELF_AUDIO_STOPPED || dur == 0) {
            if (g_wps_last_pw != 0) {
                g_wps_last_pw = 0;
                lv_obj_set_width(g_wps_progress_fill, 0);
                if (g_wps_progress_knob) lv_obj_set_x(g_wps_progress_knob, 0);
            }
            if (g_wps_last_pos_sec != (uint64_t) -2) {
                g_wps_last_pos_sec = (uint64_t) -2;
                lv_label_set_text(g_wps_elapsed, "--:--");
            }
            if (g_wps_last_dur_sec != (uint64_t) -2) {
                g_wps_last_dur_sec = (uint64_t) -2;
                lv_label_set_text(g_wps_total, "--:--");
            }
        } else {
            if (pos > dur) pos = dur;
            int pw = (int) ((uint64_t) WPS_PROG_W * pos / dur);
            if (pw != g_wps_last_pw) {
                g_wps_last_pw = pw;
                lv_obj_set_width(g_wps_progress_fill, pw);
                if (g_wps_progress_knob) {
                    int kx = pw - 6;
                    if (kx < 0) kx = 0;
                    if (kx > WPS_PROG_W - 12) kx = WPS_PROG_W - 12;
                    lv_obj_set_x(g_wps_progress_knob, kx);
                }
            }
            uint64_t psec = pos / 1000u;
            uint64_t dsec = dur / 1000u;
            if (psec != g_wps_last_pos_sec) {
                g_wps_last_pos_sec = psec;
                char b[32];
                shelf_audio_format_time(pos, b, sizeof(b));
                lv_label_set_text(g_wps_elapsed, b);
            }
            if (dsec != g_wps_last_dur_sec) {
                g_wps_last_dur_sec = dsec;
                char b[32];
                shelf_audio_format_time(dur, b, sizeof(b));
                lv_label_set_text(g_wps_total, b);
            }
        }
    }

    int playing = (st->state == SHELF_AUDIO_PLAYING) ? 1 : 0;
    if (g_wps_play_icon && playing != g_wps_last_playing) {
        g_wps_last_playing = playing;
        shelf_icon_set(g_wps_play_icon, playing ? "pause_fill" : "play_arrow_fill");
    }

    if (g_wps_mode_icon) {
        const char * m = st->mode[0] ? st->mode : "repeat_all";
        if (strcmp(g_wps_last_mode, m) != 0) {
            snprintf(g_wps_last_mode, sizeof(g_wps_last_mode), "%s", m);
            bool active_mode = (strcmp(m, "shuffle") == 0 || strcmp(m, "repeat_one") == 0);
            shelf_icon_set(g_wps_mode_icon,
                           strcmp(m, "shuffle") == 0 ? "shuffle" :
                           strcmp(m, "repeat_one") == 0 ? "repeat_one" : "repeat");
            lv_obj_set_style_image_recolor(g_wps_mode_icon,
                lv_color_hex(active_mode ? SHELF_DARK_PRIMARY : SHELF_DARK_ON_VARIANT), 0);
        }
    }

    wps_render_lyrics(st, have_track);
}

static void wps_close_anim_done(lv_anim_t * a)
{
    (void) a;
    if (!g_wps_open && g_wps_root)
        lv_obj_add_flag(g_wps_root, LV_OBJ_FLAG_HIDDEN);
}

static void open_wps(void)
{
    if (!g_wps_root) wps_build();
    if (!g_wps_root) return;
    g_wps_open = true;
    g_wps_lyrics_mode = false;
    g_wps_layout = shelf_wps_get();
    wps_reset_caches();
    lv_obj_remove_flag(g_wps_root, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_wps_root);
    if (g_queue_sheet) lv_obj_move_foreground(g_queue_sheet);
    wps_set_lyrics_mode(false, false);

    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    bool have = shelf_audio_read_state(&st);
    wps_update(&st, have && st.state != SHELF_AUDIO_STOPPED && st.track >= 0);

    shelf_anim_sheet_enter(g_wps_root, 140, 0);
    shelf_log("music UI: WPS open layout=%s", shelf_wps_key(g_wps_layout));
}

static void close_wps(void)
{
    if (!g_wps_root) return;
    g_wps_open = false;
    wps_sync_marquee();
    sleep_sheet_close();
    signal_sheet_close();
    shelf_anim_move_y(g_wps_root, SHELF_H, 180, wps_close_anim_done);
    shelf_log("music UI: WPS close");
}

/* ------------------------------------------- Warm Obsidian Queue Sheet */

static void queue_render_visible(bool force)
{
    if (!g_queue_list) return;
    if (g_queue_count <= 0 || !g_queue_items) {
        for (int i = 0; i < QUEUE_POOL_SIZE; i++) {
            if (g_queue_pool[i].row) lv_obj_add_flag(g_queue_pool[i].row, LV_OBJ_FLAG_HIDDEN);
            g_queue_pool[i].bound_qpos = -1;
        }
        g_queue_first = -1;
        return;
    }

    int sy = (int) lv_obj_get_scroll_y(g_queue_list);
    if (sy < 0) sy = 0;
    int first = sy / QUEUE_ROW_STEP;
    if (first > g_queue_count - 1) first = g_queue_count - 1;
    if (first < 0) first = 0;
    if (!force && first == g_queue_first) return;
    g_queue_first = first;

    for (int i = 0; i < QUEUE_POOL_SIZE; i++) {
        queue_slot_t * slot = &g_queue_pool[i];
        int qpos = first + i;
        if (!slot->row || qpos >= g_queue_count) {
            if (slot->row) lv_obj_add_flag(slot->row, LV_OBJ_FLAG_HIDDEN);
            slot->bound_qpos = -1;
            continue;
        }
        int idx = g_queue_items[qpos];
        if (!g_tracks || idx < 0 || idx >= g_track_count) {
            lv_obj_add_flag(slot->row, LV_OBJ_FLAG_HIDDEN);
            slot->bound_qpos = -1;
            continue;
        }

        const shelf_audio_track_t * t = &g_tracks[idx];
        bool cur = (g_queue_last_state != SHELF_AUDIO_STOPPED && qpos == g_queue_last_qpos);

        lv_obj_remove_flag(slot->row, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_y(slot->row, qpos * QUEUE_ROW_STEP);
        lv_obj_set_style_bg_color(slot->row,
            lv_color_hex(cur ? SHELF_DARK_PRIMARY_CONTAINER : SHELF_DARK_SURFACE), 0);
        lv_obj_set_style_border_width(slot->row, 1, 0);
        lv_obj_set_style_border_color(slot->row,
            lv_color_hex(cur ? SHELF_DARK_PRIMARY : 0x2E2C29), 0);

        if (cur) {
            lv_obj_remove_flag(slot->eq_icon, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(slot->num, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(slot->eq_icon, LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(slot->num, LV_OBJ_FLAG_HIDDEN);
        }

        if (force || slot->bound_qpos != qpos) {
            slot->bound_qpos = qpos;
            char nb[16];
            snprintf(nb, sizeof(nb), "%d", qpos + 1);
            lv_label_set_text(slot->num, nb);
            lv_label_set_text(slot->title, t->title[0] ? t->title : "未知曲目");
            lv_label_set_text(slot->artist, track_artist_name(t));
        }
        lv_obj_set_style_text_color(slot->title,
            lv_color_hex(cur ? SHELF_DARK_PRIMARY : SHELF_DARK_ON_SURFACE), 0);
    }
}

static void queue_scroll_cb(lv_event_t * e)
{
    (void) e;
    queue_render_visible(false);
}

static void queue_refresh(void)
{
    if (!g_queue_list) return;
    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    bool have = shelf_audio_read_state(&st);

    int * buf = (int *) malloc(QUEUE_MAX_ITEMS * sizeof(int));
    int count = 0;
    if (buf && have && st.queue > 0) {
        shelf_audio_read_queue(buf, QUEUE_MAX_ITEMS, &count);
    }
    if (count > QUEUE_MAX_ITEMS) count = QUEUE_MAX_ITEMS;
    if (count < 0) count = 0;

    free(g_queue_items);
    if (count > 0 && buf) {
        g_queue_items = (int *) realloc(buf, (size_t) count * sizeof(int));
        if (!g_queue_items) g_queue_items = buf;
    } else {
        free(buf);
        g_queue_items = NULL;
        count = 0;
    }
    g_queue_count = count;

    if (g_queue_count_label) {
        char lbl[48];
        snprintf(lbl, sizeof(lbl), "%d 首 · 当前播放列表", count);
        lv_label_set_text(g_queue_count_label, lbl);
    }

    /* Disable demoted [清空] pill when queue is empty */
    if (g_queue_clear_btn) {
        shelf_ui_set_disabled(g_queue_clear_btn, count == 0);
    }

    g_queue_last_count = have ? st.queue : 0;
    g_queue_last_qpos = have ? st.qpos : -1;
    g_queue_last_state = have ? st.state : -1;
    g_queue_last_track = have ? st.track : -1;

    if (g_queue_empty) {
        if (count == 0) lv_obj_remove_flag(g_queue_empty, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_queue_empty, LV_OBJ_FLAG_HIDDEN);
    }

    if (g_queue_spacer) {
        lv_obj_set_height(g_queue_spacer, count > 0 ? count * QUEUE_ROW_STEP + 20 : 0);
    }
    for (int i = 0; i < QUEUE_POOL_SIZE; i++) g_queue_pool[i].bound_qpos = -1;
    g_queue_first = -1;
    queue_render_visible(true);
}

static void queue_close(void)
{
    if (g_queue_confirm) {
        if (lv_obj_is_valid(g_queue_confirm)) lv_obj_delete(g_queue_confirm);
        g_queue_confirm = NULL;
    }
    if (g_queue_sheet) lv_obj_add_flag(g_queue_sheet, LV_OBJ_FLAG_HIDDEN);
    g_queue_sheet_open = false;
}

static void queue_backdrop_cb(lv_event_t * e)
{
    (void) e;
    queue_close();
}

static void queue_card_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
}

static void queue_close_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    queue_close();
}

static void queue_open_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    queue_open();
}

static void queue_row_play_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    queue_slot_t * slot = (queue_slot_t *) lv_event_get_user_data(e);
    if (!slot || slot->bound_qpos < 0) return;
    shelf_audio_command("queue_play %d", slot->bound_qpos);
}

static void queue_row_remove_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    queue_slot_t * slot = (queue_slot_t *) lv_event_get_user_data(e);
    if (!slot || slot->bound_qpos < 0) return;
    shelf_audio_command("queue_remove %d", slot->bound_qpos);
}

static void queue_load_all_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_audio_state_t st;
    if (!shelf_audio_read_state(&st) || st.total <= 0) return;
    int total = st.total > QUEUE_MAX_ITEMS ? QUEUE_MAX_ITEMS : st.total;
    int * idx = (int *) malloc((size_t) total * sizeof(int));
    if (!idx) return;
    for (int i = 0; i < total; i++) idx[i] = i;
    if (shelf_audio_write_queue(idx, total) == 0) {
        shelf_audio_command("queue_load");
        if (st.state == SHELF_AUDIO_STOPPED) shelf_audio_command("play");
        else shelf_audio_command("play %d", st.track);
    }
    free(idx);
}

static void queue_clear_confirm_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_audio_command("queue_clear");
    if (g_queue_confirm) {
        lv_obj_delete(g_queue_confirm);
        g_queue_confirm = NULL;
    }
}

static void queue_confirm_cancel_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (g_queue_confirm) {
        lv_obj_delete(g_queue_confirm);
        g_queue_confirm = NULL;
    }
}

static void queue_clear_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (!g_queue_sheet || g_queue_count <= 0) return;
    if (g_queue_confirm) {
        lv_obj_delete(g_queue_confirm);
        g_queue_confirm = NULL;
    }
    g_queue_confirm = shelf_ui_confirm_dialog(
        g_queue_sheet, "清空播放队列？", "将停止播放并清空当前队列",
        "清空", true, queue_clear_confirm_cb, queue_confirm_cancel_cb, NULL);
}

static void queue_build(void)
{
    if (g_queue_sheet) return;
    g_queue_sheet = shelf_ui_box(g_parent_page, 0, 0, SHELF_W, SHELF_H);
    lv_obj_add_style(g_queue_sheet, &g_shelf_styles.scrim, 0);
    lv_obj_add_flag(g_queue_sheet, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_queue_sheet, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_queue_sheet, queue_backdrop_cb, LV_EVENT_SHORT_CLICKED, NULL);

    /* Refined #1E1D1B Warm Obsidian Bottom Sheet */
    g_queue_card = shelf_ui_box(g_queue_sheet, 0, 160, SHELF_W, 668);
    lv_obj_add_style(g_queue_card, &g_shelf_styles.card_dark, 0);
    lv_obj_set_style_bg_color(g_queue_card, lv_color_hex(0x1E1D1B), 0);
    lv_obj_set_style_radius(g_queue_card, SHELF_RAD_XXL, 0);
    lv_obj_add_flag(g_queue_card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_queue_card, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_queue_card, queue_card_cb, LV_EVENT_SHORT_CLICKED, NULL);

    lv_obj_t * grab = shelf_ui_box(g_queue_card, (SHELF_W - 44) / 2, 10, 44, 4);
    lv_obj_set_style_bg_color(grab, lv_color_hex(SHELF_DARK_OUTLINE), 0);
    lv_obj_set_style_bg_opa(grab, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(grab, 2, 0);

    lv_obj_t * title = shelf_ui_label(g_queue_card, "当前播放队列",
                                      SHELF_FONT_TITLE_MD, SHELF_DARK_ON_SURFACE);
    lv_obj_set_pos(title, 20, 24);

    g_queue_count_label = shelf_ui_label(g_queue_card, "0 首 · 当前播放列表",
                                         SHELF_FONT_BODY, SHELF_DARK_ON_VARIANT);
    lv_obj_set_pos(g_queue_count_label, 20, 56);

    /* P0-7: Demoted restrained secondary pill with subtle muted error ink */
    g_queue_clear_btn = shelf_ui_button(g_queue_card, 300, 24, 104, 44, SHELF_BTN_SECONDARY,
                                        "delete_sweep", "清空", queue_clear_cb, NULL);
    lv_obj_set_style_bg_color(g_queue_clear_btn, lv_color_hex(SHELF_DARK_SURFACE), 0);
    lv_obj_set_style_border_width(g_queue_clear_btn, 1, 0);
    lv_obj_set_style_border_color(g_queue_clear_btn, lv_color_hex(SHELF_DARK_OUTLINE), 0);
    lv_obj_add_style(g_queue_clear_btn, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
    uint32_t clr_cnt = lv_obj_get_child_count(g_queue_clear_btn);
    for (uint32_t i = 0; i < clr_cnt; i++) {
        lv_obj_t * ch = lv_obj_get_child(g_queue_clear_btn, (int32_t) i);
        if (lv_obj_check_type(ch, &lv_image_class)) {
            lv_obj_set_style_image_recolor(ch, lv_color_hex(0xD88276), 0);
        } else if (lv_obj_check_type(ch, &lv_label_class)) {
            lv_obj_set_style_text_color(ch, lv_color_hex(0xD88276), 0);
        }
    }

    shelf_ui_button(g_queue_card, 412, 24, 48, 44, SHELF_BTN_ICON_DARK,
                    "expand_more", NULL, queue_close_cb, NULL);

    shelf_ui_divider(g_queue_card, 20, 82, 440, true);

    g_queue_list = shelf_ui_scroll_col(g_queue_card, 20, 92, 440, 536);
    lv_obj_add_event_cb(g_queue_list, queue_scroll_cb, LV_EVENT_SCROLL, NULL);

    g_queue_spacer = shelf_ui_box(g_queue_list, 0, 0, 1, 0);
    lv_obj_clear_flag(g_queue_spacer, LV_OBJ_FLAG_CLICKABLE);

    for (int i = 0; i < QUEUE_POOL_SIZE; i++) {
        queue_slot_t * slot = &g_queue_pool[i];
        memset(slot, 0, sizeof(*slot));
        slot->bound_qpos = -1;

        slot->row = shelf_ui_box(g_queue_list, 0, 0, 440, QUEUE_ROW_H);
        lv_obj_add_flag(slot->row, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(slot->row, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_set_style_bg_opa(slot->row, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(slot->row, SHELF_RAD_MD, 0);
        lv_obj_add_style(slot->row, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
        lv_obj_add_event_cb(slot->row, queue_row_play_cb, LV_EVENT_SHORT_CLICKED, slot);

        slot->eq_icon = shelf_ui_icon(slot->row, "equalizer", 14, 19, 22, SHELF_DARK_PRIMARY);
        lv_obj_add_flag(slot->eq_icon, LV_OBJ_FLAG_HIDDEN);

        slot->num = shelf_ui_label(slot->row, "", SHELF_FONT_CAPTION, SHELF_DARK_ON_MUTED);
        lv_obj_set_pos(slot->num, 14, 21);
        lv_obj_set_width(slot->num, 28);

        slot->title = shelf_ui_label(slot->row, "", SHELF_FONT_BODY_LG, SHELF_DARK_ON_SURFACE);
        lv_label_set_long_mode(slot->title, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_pos(slot->title, 46, 8);
        lv_obj_set_size(slot->title, 334, 24);

        slot->artist = shelf_ui_label(slot->row, "", SHELF_FONT_CAPTION, SHELF_DARK_ON_VARIANT);
        lv_label_set_long_mode(slot->artist, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_pos(slot->artist, 46, 35);
        lv_obj_set_size(slot->artist, 334, 18);

        slot->rm_btn = shelf_ui_box(slot->row, 386, 6, 48, 48);
        lv_obj_add_flag(slot->rm_btn, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(slot->rm_btn, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_set_style_radius(slot->rm_btn, 24, 0);
        lv_obj_add_style(slot->rm_btn, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
        lv_obj_add_event_cb(slot->rm_btn, queue_row_remove_cb, LV_EVENT_SHORT_CLICKED, slot);
        shelf_ui_icon(slot->rm_btn, "close", 13, 13, 22, SHELF_DARK_ON_VARIANT);
    }

    g_queue_empty = shelf_ui_box(g_queue_card, 20, 180, 440, 200);
    lv_obj_add_flag(g_queue_empty, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t * emsg = shelf_ui_label(g_queue_empty,
        "当前没有播放队列\n从曲库 / 艺人列表点歌后会生成当前队列",
        SHELF_FONT_BODY, SHELF_DARK_ON_VARIANT);
    lv_obj_set_style_text_align(emsg, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(emsg, 0, 20);
    lv_obj_set_size(emsg, 440, 56);
    shelf_ui_button(g_queue_empty, 90, 100, 260, 48, SHELF_BTN_FILLED,
                    "play_arrow_fill", "使用全部歌曲作为队列", queue_load_all_cb, NULL);

    lv_obj_add_flag(g_queue_sheet, LV_OBJ_FLAG_HIDDEN);
}

static void queue_open(void)
{
    if (!g_queue_sheet) queue_build();
    if (!g_queue_sheet) return;
    g_queue_sheet_open = true;
    lv_obj_remove_flag(g_queue_sheet, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_queue_sheet);
    if (g_queue_confirm) {
        lv_obj_delete(g_queue_confirm);
        g_queue_confirm = NULL;
    }
    if (g_queue_card) shelf_anim_sheet_enter(g_queue_card, SHELF_H, 160);
    queue_refresh();
    shelf_log("music UI: queue open");
}

/* ------------------------------------------- Step-Back Navigation Handler */

static bool music_back_handler(void)
{
    if (g_track_detail_modal) {
        track_detail_close();
        return true;
    }
    if (g_track_sheet) {
        track_sheet_close();
        return true;
    }
    if (g_sleep_sheet) {
        sleep_sheet_close();
        return true;
    }
    if (g_signal_sheet) {
        signal_sheet_close();
        return true;
    }
    if (g_queue_confirm) {
        lv_obj_delete(g_queue_confirm);
        g_queue_confirm = NULL;
        return true;
    }
    if (g_queue_sheet_open) {
        queue_close();
        return true;
    }
    if (g_wps_open) {
        close_wps();
        return true;
    }
    if (browse.tab != NAV_MUSIC && browse_is_drilled()) {
        browse_select(browse.tab);
        return true;
    }
    if (browse.tab != NAV_MUSIC) {
        browse_select(NAV_MUSIC);
        return true;
    }
    return false;
}

/* ------------------------------------------------------------- lifecycle */

void shelf_music_ui_build(lv_obj_t * parent, const shelf_app_t * app)
{
    (void) app;
    shelf_artist_config_load();
    shelf_music_ui_reset();

    g_parent_page = parent;
    build_home_page_light(parent);
    wps_build();
    queue_build();

    shelf_ui_register_back_handler(music_back_handler);

    try_load_list();
    shelf_music_ui_update();
}

void shelf_music_ui_reset(void)
{
    shelf_ui_register_back_handler(NULL);

    if (g_toast_timer) {
        lv_timer_delete(g_toast_timer);
        g_toast_timer = NULL;
    }
    g_toast_box = NULL;
    g_toast_lbl = NULL;

    shelf_audio_free_list(g_tracks, g_track_count);
    g_tracks = NULL;
    g_track_count = 0;

    free(g_artist_groups);
    g_artist_groups = NULL;
    g_artist_group_count = 0;

    free_cover_buffers();

    g_list_state = 0;
    g_loaded_total = 0;
    g_was_scanning = false;
    g_highlight = -1;
    g_last_state = -1;
    g_last_mode[0] = '\0';
    g_duration_ms = 0;
    g_cover_track[0] = '\0';
    g_cover_valid = false;
    g_cover_pixels_mode = false;
    g_cover_path_src[0] = '\0';
    g_parent_page = NULL;

    g_scrub_active = false;
    g_scrub_is_wps = false;
    g_scrub_ms = 0;

    cancel_art();
    free(browse.matches);
    free(browse.entries);
    memset(&browse, 0, sizeof(browse));
    browse.folder = -1;
    browse.last_sy = -1;

    g_home_current = -1;
    g_home_playing = -1;
    g_home_last_shuffled = -1;
    g_home_last_prog_w = -1;
    g_home_last_time_sec = (uint64_t) -1;
    g_home_title_cache[0] = '\0';
    g_home_page = NULL;
    g_home_scroll = NULL;
    g_home_appbar = NULL;
    g_home_hero = NULL;
    g_home_hero_cover = NULL;
    g_home_hero_img = NULL;
    memset(&g_home_hero_vinyl, 0, sizeof(g_home_hero_vinyl));
    g_home_hero_badge_dot = NULL;
    g_home_hero_badge_lbl = NULL;
    g_home_hero_title = NULL;
    g_home_hero_artist = NULL;
    g_home_hero_play_icon = NULL;
    g_home_hero_progress = NULL;
    g_home_hero_thumb = NULL;
    g_home_hero_time = NULL;
    g_home_like = NULL;
    g_home_shuffle = NULL;
    g_home_bar_title = NULL;
    g_home_bar_play = NULL;
    g_artist_heading = NULL;
    g_album_heading = NULL;
    g_home_artists_row = NULL;
    g_home_albums_row = NULL;
    memset(&g_bottom_nav, 0, sizeof(g_bottom_nav));
    g_home_appbar_shown = false;
    g_home_hero_cover_key[0] = '\0';
    g_home_hero_cover_src[0] = '\0';

    g_scan_pill = NULL;
    g_scan_pill_lbl = NULL;
    g_scan_last_found = -1;
    g_scan_pill_shown = false;

    g_mini_bar = NULL;
    g_mini_cover_box = NULL;
    g_mini_cover_img = NULL;
    g_mini_note_icon = NULL;
    g_mini_title = NULL;
    g_mini_artist = NULL;
    g_mini_play_icon = NULL;
    g_mini_prog_fill = NULL;
    g_mini_visible = false;
    g_mini_last_track = -2;
    g_mini_last_playing = -1;
    g_mini_last_pw = -1;
    g_mini_title_cache[0] = '\0';
    g_mini_cover_key[0] = '\0';
    g_mini_cover_src[0] = '\0';

    g_wps_root = NULL;
    g_wps_cover = NULL;
    g_wps_cover_img = NULL;
    memset(&g_wps_vinyl, 0, sizeof(g_wps_vinyl));
    g_wps_format_pill = NULL;
    g_wps_format_dot = NULL;
    g_wps_format_lbl = NULL;
    g_wps_sleep_btn = NULL;
    g_wps_sleep_icon = NULL;
    g_wps_sleep_pill = NULL;
    g_wps_sleep_pill_lbl = NULL;
    g_wps_title = NULL;
    g_wps_artist = NULL;
    g_wps_lyrics_panel = NULL;
    for (int i = 0; i < LYRIC_SLOTS; i++) g_wps_lyrics_labels[i] = NULL;
    g_wps_lyrics_msg = NULL;
    g_wps_play_icon = NULL;
    g_wps_mode_icon = NULL;
    g_wps_lyrics_icon = NULL;
    g_wps_progress_fill = NULL;
    g_wps_progress_knob = NULL;
    g_wps_elapsed = NULL;
    g_wps_total = NULL;
    g_wps_back_btn = NULL;
    g_wps_queue_btn = NULL;
    g_wps_open = false;
    g_wps_lyrics_mode = false;
    g_wps_marquee_on = false;
    g_wps_dragging = false;
    g_wps_drag_dy = 0;
    g_wps_last_drag_abs = 0;
    wps_reset_caches();

    g_queue_sheet = NULL;
    g_queue_card = NULL;
    g_queue_list = NULL;
    g_queue_spacer = NULL;
    g_queue_empty = NULL;
    g_queue_count_label = NULL;
    g_queue_clear_btn = NULL;
    g_queue_confirm = NULL;
    memset(g_queue_pool, 0, sizeof(g_queue_pool));
    free(g_queue_items);
    g_queue_items = NULL;
    g_queue_count = 0;
    g_queue_first = -1;
    g_queue_sheet_open = false;
    g_queue_last_count = -1;
    g_queue_last_qpos = -1;
    g_queue_last_state = -1;
    g_queue_last_track = -1;

    g_sleep_sheet = NULL;
    for (int i = 0; i < 6; i++) g_sleep_chips[i] = NULL;
    memset(&g_sleep_shutdown_sw, 0, sizeof(g_sleep_shutdown_sw));

    g_signal_sheet = NULL;
    g_track_sheet = NULL;
    g_track_sheet_idx = -1;
    g_track_detail_modal = NULL;

    unlink_embed_cover();
    lyrics_clear_loaded();
}

static void update_scan_pill(const shelf_audio_state_t * st)
{
    if (!g_scan_pill || !g_scan_pill_lbl) return;
    bool scanning = st && st->scanning;
    if (scanning) {
        int found = st->scan_found > 0 ? st->scan_found : st->total;
        if (!g_scan_pill_shown || found != g_scan_last_found) {
            g_scan_last_found = found;
            g_scan_pill_shown = true;
            char buf[64];
            if (found > 0) snprintf(buf, sizeof(buf), "扫描曲库 · 已索引 %d 首", found);
            else snprintf(buf, sizeof(buf), "扫描曲库中…");
            lv_label_set_text(g_scan_pill_lbl, buf);
            lv_obj_remove_flag(g_scan_pill, LV_OBJ_FLAG_HIDDEN);
            lv_obj_align(g_scan_pill, LV_ALIGN_TOP_MID, 0, 14);
            lv_obj_move_foreground(g_scan_pill);
        }
    } else if (g_scan_pill_shown) {
        g_scan_pill_shown = false;
        g_scan_last_found = -1;
        lv_obj_add_flag(g_scan_pill, LV_OBJ_FLAG_HIDDEN);
    }
}

void shelf_music_ui_update(void)
{
    if (!g_home_page) return;

    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    bool have = shelf_audio_read_state(&st);

    if (have) {
        update_scan_pill(&st);
        /* Reload track list automatically after live rescan completes */
        if (g_was_scanning && !st.scanning) {
            g_list_state = 0;
            try_load_list();
            char msg[64];
            snprintf(msg, sizeof(msg), "曲库已更新 · 共 %d 首", g_track_count);
            music_show_toast(msg);
        } else if (!st.scanning && st.total > 0 && st.total != g_loaded_total &&
                   g_list_state == 3) {
            g_list_state = 0;
            try_load_list();
        }
        g_was_scanning = st.scanning;
    } else {
        update_scan_pill(NULL);
    }

    try_load_list();

    if (!have) {
        g_duration_ms = 0;
        g_last_state = SHELF_AUDIO_STOPPED;
        update_cover(NULL);
        home_update_hero(NULL, false);
        mini_update(NULL, false);
        return;
    }

    g_duration_ms = st.duration_ms;
    g_last_state = st.state;
    if (st.mode[0] && strcmp(st.mode, g_last_mode) != 0) {
        snprintf(g_last_mode, sizeof(g_last_mode), "%s", st.mode);
    }

    const char * cur_path = NULL;
    if (st.state != SHELF_AUDIO_STOPPED && st.track >= 0 &&
        st.track < g_track_count && g_tracks)
        cur_path = g_tracks[st.track].path;
    if (cur_path) lyrics_load_for(cur_path, st.title);
    update_cover(cur_path);

    bool have_track = (cur_path != NULL);
    home_update_hero(&st, have_track);
    mini_update(&st, have_track);
    if (g_wps_open) wps_update(&st, have_track);
    if (g_queue_sheet_open) {
        if (st.queue != g_queue_last_count || st.qpos != g_queue_last_qpos ||
            st.track != g_queue_last_track || st.state != g_queue_last_state)
            queue_refresh();
    }

    int want_highlight = (st.state == SHELF_AUDIO_STOPPED) ? -1 : st.track;
    if (want_highlight >= g_track_count) want_highlight = -1;
    if (want_highlight != g_highlight) {
        g_highlight = want_highlight;
        if (browse.tab != NAV_MUSIC && g_home_page &&
            !lv_obj_has_flag(g_home_page, LV_OBJ_FLAG_HIDDEN)) {
            browse_render(true);
        }
    }
}

static void app_music_create(lv_obj_t * parent, const shelf_app_t * app)
{
    shelf_music_ui_build(parent, app);
}

static const shelf_app_ops_t g_music_app_ops = {
    .id = "music",
    .create = app_music_create,
    .tick = shelf_music_ui_update,
    .destroy = shelf_music_ui_reset,
};
SHELF_APP_REGISTER(g_music_app_ops);

#ifdef HOST_PREVIEW
void shelf_music_ui_preview_home_scroll(int y)
{
    if (!g_home_scroll) return;
    lv_obj_scroll_to_y(g_home_scroll, y, LV_ANIM_OFF);
    lv_obj_send_event(g_home_scroll, LV_EVENT_SCROLL, NULL);
    shelf_log("music UI: preview home scroll y=%d appbar=%d",
              (int) lv_obj_get_scroll_y(g_home_scroll), g_home_appbar_shown ? 1 : 0);
}

void shelf_music_ui_preview_scroll(int y)
{
    if (browse.tab == NAV_MUSIC) browse_select(NAV_LIBRARY);
    if (!browse.list) return;
    lv_obj_scroll_to_y(browse.list, y, LV_ANIM_OFF);
    browse_render(true);
    shelf_log("music UI: preview scroll y=%d", (int) lv_obj_get_scroll_y(browse.list));
}

void shelf_music_ui_preview_style(int style)
{
    g_preview_style = style;
}

void shelf_music_ui_preview_list(void)
{
    browse_select(NAV_LIBRARY);
    shelf_music_ui_update();
}

void shelf_music_ui_preview_wps(void)
{
    open_wps();
}

void shelf_music_ui_preview_wps_lyrics(void)
{
    if (!g_wps_open) open_wps();
    wps_set_lyrics_mode(true, false);
}

void shelf_music_ui_preview_wps_layout(int layout)
{
    g_wps_layout = layout;
    if (g_wps_root) wps_set_lyrics_mode(g_wps_lyrics_mode, false);
}

void shelf_music_ui_preview_queue(void)
{
    queue_open();
}
#endif
