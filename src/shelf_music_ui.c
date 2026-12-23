#define _GNU_SOURCE
#include "shelf_theme.h"
#include "shelf_ui_kit.h"
#include "shelf_cover.h"
#include "misc/cache/instance/lv_image_cache.h"
#include "shelf_storage.h"
#include "shelf_music_ui.h"
#include "shelf_app_api.h"
#include "shelf_audio.h"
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

/* ----------------------------------------------------------- constants */

#define ROW_POOL_SIZE       10
#define SEC_POOL_SIZE       6
#define ROW_H               64
#define ROW_STEP            72
#define SEC_H               30

#define LIST_X              SHELF_MARGIN_X
#define LIST_W_FULL         SHELF_CONTENT_W
#define LIST_W_INDEX        420   /* Leaves 40px right gutter for x=444..480 A-Z strip */

#define TABS_H              44
#define TAB_W               105
#define TAB_GAP             6

#define PLAYER_X            20
#define PLAYER_Y            596
#define PLAYER_W            440
#define PLAYER_H            144
#define PROGRESS_W          408

#define LYRICS_X            20
#define LYRICS_W            440
#define LYRIC_SLOTS         7
#define LYRIC_CENTER        3

#define HOME_HERO_X         20
#define HOME_HERO_Y         166
#define HOME_HERO_W         440
#define HOME_HERO_H         188
#define HOME_HERO_PROG_W    184
#define HOME_SCROLL_H       712   /* Clipped at bottom-nav pill midline (y=674+38) to prevent corner bleed */

#define HOME_ITEMS          8
#define QUEUE_POOL_SIZE     10
#define QUEUE_ROW_H         60
#define QUEUE_ROW_STEP      68
#define QUEUE_MAX_ITEMS     2048

enum {
    VIEW_SONGS = 0,
    VIEW_ALBUMS = 1,
    VIEW_ARTISTS = 2,
    VIEW_SINGERS = 3,
};

enum {
    NAV_MUSIC = 0,
    NAV_ARTISTS = 1,
    NAV_LIBRARY = 2,
    NAV_FOLDERS = 3,
    NAV_COUNT = 4,
};

/* ----------------------------------------------------------- data types */

typedef struct {
    int  y;       /* top Y in scroll container */
    int  id;      /* >=0 item index (track or group), -1 for section header */
    char letter;  /* 'A'..'Z' or '#' */
} vlist_entry_t;

typedef struct {
    lv_obj_t * row;
    lv_obj_t * badge;
    lv_obj_t * eq_icon;
    lv_obj_t * number;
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
    char sub[192];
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

/* ----------------------------------------------------------- static state */

static lv_obj_t * g_parent_page;

/* Detailed library view (songs / albums / artists / singers) */
static lv_obj_t * g_list_page;
static lv_obj_t * g_title_big;
static lv_obj_t * g_title_small;
static lv_obj_t * g_list;
static lv_obj_t * g_list_spacer;
static lv_obj_t * g_empty_box;
static lv_obj_t * g_empty_label;
static lv_obj_t * g_subtitle;
static lv_obj_t * g_now_title;
static lv_obj_t * g_elapsed;
static lv_obj_t * g_total_time;
static lv_obj_t * g_progress_hit;
static lv_obj_t * g_progress_fill;
static lv_obj_t * g_mode_hit;
static lv_obj_t * g_mode_label;
static lv_obj_t * g_play_hit;
static lv_obj_t * g_play_icon;
static lv_obj_t * g_prev_hit;
static lv_obj_t * g_next_hit;
static lv_obj_t * g_icon_img;
static lv_obj_t * g_cover_box;
static lv_obj_t * g_cover_img;
static lv_obj_t * g_tabs[4];
static lv_obj_t * g_tab_labels[4];
static lv_obj_t * g_lyrics_btn;
static lv_obj_t * g_lyrics_btn_label;
static lv_obj_t * g_lyrics_panel;
static lv_obj_t * g_lyrics_title;
static lv_obj_t * g_lyrics_msg;
static lv_obj_t * g_lyrics_labels[LYRIC_SLOTS];

static row_slot_t        g_lib_rows[ROW_POOL_SIZE];
static sec_slot_t        g_lib_secs[SEC_POOL_SIZE];
static vlist_entry_t *   g_lib_entries;
static int               g_lib_entry_count;
static int               g_lib_letter_y[27];
static uint32_t          g_lib_mask;
static bool              g_lib_has_index;
static int               g_lib_last_sy = -1;
static shelf_index_bar_t g_lib_index_bar;

static shelf_audio_track_t * g_tracks;
static int                   g_track_count;
static int                   g_list_state; /* 0 unknown, 1 missing, 2 empty, 3 loaded */
static int                   g_highlight = -1;
static int                   g_last_state = -1;
static int                   g_last_prog_w = -1;
static char                  g_last_mode[16];
static uint64_t              g_duration_ms;
static uint64_t              g_last_pos_sec = (uint64_t) -1;
static uint64_t              g_last_dur_sec = (uint64_t) -1;
static char                  g_last_title[256];
static char                  g_last_subtitle[256];
static char                  g_last_empty[256];
static char                  g_last_lyrics_title[320];

static char           g_cover_track[800];
static char           g_embed_cover_path[900];
static unsigned       g_embed_cover_seq;
static char           g_cover_path_src[900];
static bool           g_cover_pixels_mode;
static bool           g_cover_valid;
static uint16_t *     g_cover_pixels;
static lv_image_dsc_t g_cover_dsc;
static uint16_t *     g_hero_cover_pixels;
static lv_image_dsc_t g_hero_cover_dsc;

static int g_style = SHELF_MUSIC_STYLE_APPLE;
#ifdef HOST_PREVIEW
static int g_preview_style = -1;
#endif

static int       g_view = VIEW_SONGS;
static int       g_drill;
static char      g_filter_album[192];
static char      g_filter_artist[192];
static int *     g_visible_map;
static int       g_visible_songs;
static group_t * g_groups;
static int       g_group_count;

static char           g_lyrics_track_key[800];
static shelf_lyrics_t g_lyrics;
static bool           g_lyrics_open;
static int            g_lyrics_start = -1;
static int            g_lyrics_active = -2;
static bool           g_lyrics_force;

/* Light Home page */
static lv_obj_t *         g_home_page;
static lv_obj_t *         g_home_scroll;
static lv_obj_t *         g_home_appbar;
static lv_obj_t *         g_home_hero;
static lv_obj_t *         g_home_hero_img;
static lv_obj_t *         g_home_hero_badge_dot;
static lv_obj_t *         g_home_hero_badge_lbl;
static lv_obj_t *         g_home_hero_title;
static lv_obj_t *         g_home_hero_artist;
static lv_obj_t *         g_home_hero_play_icon;
static lv_obj_t *         g_home_hero_progress;
static lv_obj_t *         g_home_thumb;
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
static char               g_home_title_cache[256];
static char               g_home_hero_cover_key[1024];
static char               g_home_hero_cover_src[1024];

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
    int               folder;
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
static lv_obj_t * g_wps_root;
static lv_obj_t * g_wps_cover;
static lv_obj_t * g_wps_cover_img;
static lv_obj_t * g_wps_cover_art;
static lv_obj_t * g_wps_cover_art_label;
static lv_obj_t * g_wps_format_pill;
static lv_obj_t * g_wps_format_lbl;
static lv_obj_t * g_wps_title;
static lv_obj_t * g_wps_artist;
static lv_obj_t * g_wps_lyrics_panel;
static lv_obj_t * g_wps_lyrics_labels[LYRIC_SLOTS];
static lv_obj_t * g_wps_lyrics_msg;
static lv_obj_t * g_wps_play_icon;
static lv_obj_t * g_wps_mode_icon;
static lv_obj_t * g_wps_lyrics_icon;
static lv_obj_t * g_wps_progress_fill;
static lv_obj_t * g_wps_progress_knob;
static lv_obj_t * g_wps_elapsed;
static lv_obj_t * g_wps_total;
static lv_obj_t * g_wps_back_btn;
static lv_obj_t * g_wps_queue_btn;
static bool       g_wps_open;
static bool       g_wps_lyrics_mode;
static int        g_wps_layout;
static char       g_wps_last_title[256];
static char       g_wps_last_artist[256];
static char       g_wps_last_badge[32];
static char       g_wps_last_cover_key[1024];
static int        g_wps_last_pw = -1;
static uint64_t   g_wps_last_pos_sec = (uint64_t) -1;
static uint64_t   g_wps_last_dur_sec = (uint64_t) -1;
static int        g_wps_last_playing = -1;
static char       g_wps_last_mode[16];
static int        g_wps_last_lyr_active = -3;
static int        g_wps_last_lyr_count = -1;
static int        g_wps_last_lyr_stopped = -1;

/* Virtualized Queue Bottom Sheet */
static lv_obj_t *   g_queue_sheet;
static lv_obj_t *   g_queue_card;
static lv_obj_t *   g_queue_list;
static lv_obj_t *   g_queue_spacer;
static lv_obj_t *   g_queue_empty;
static lv_obj_t *   g_queue_count_label;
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

/* Forward declarations */
static void update_visible_rows(bool force);
static void update_header_collapse(void);
static void show_home_page(void);
static void show_list_page(void);
static void open_wps(void);
static void close_wps(void);
static void wps_build(void);
static void wps_update(const shelf_audio_state_t * st, bool have_track);
static void wps_sync_cover(void);
static void queue_build(void);
static void queue_open(void);
static void queue_refresh(void);
static void home_build_library_rows(void);
static void browse_filter(void);
static void browse_render(bool force);
static void home_update_hero(const shelf_audio_state_t * st, bool have_track);
static void home_light_scroll_cb(lv_event_t * e);
static void build_home_page_light(lv_obj_t * parent);
static void open_wps_cb(lv_event_t * e);
static void queue_open_cb(lv_event_t * e);
static void list_home_cb(lv_event_t * e);
static void home_library_cb(lv_event_t * e);
static void queue_load_all_cb(lv_event_t * e);
static void queue_row_play_cb(lv_event_t * e);
static void queue_row_remove_cb(lv_event_t * e);
static void play_with_queue(int id);

/* ----------------------------------------------------------- helpers */

static uint32_t style_accent(void)
{
    if (g_style == SHELF_MUSIC_STYLE_QQ) return SHELF_COL_SECONDARY;      /* Acoustic Teal */
    if (g_style == SHELF_MUSIC_STYLE_CLASSIC) return SHELF_COL_INK_PILL;  /* Architectural Ink */
    return SHELF_COL_PRIMARY;                                             /* Acoustic Terracotta */
}

static uint32_t style_accent_container(void)
{
    if (g_style == SHELF_MUSIC_STYLE_QQ) return SHELF_COL_SECONDARY_CONTAINER;
    if (g_style == SHELF_MUSIC_STYLE_CLASSIC) return SHELF_COL_SURFACE_CONTAINER;
    return SHELF_COL_PRIMARY_CONTAINER;
}

static uint32_t style_on_accent_container(void)
{
    if (g_style == SHELF_MUSIC_STYLE_QQ) return SHELF_COL_ON_SECONDARY_CONT;
    if (g_style == SHELF_MUSIC_STYLE_CLASSIC) return SHELF_COL_ON_SURFACE;
    return SHELF_COL_ON_PRIMARY_CONTAINER;
}

static void set_font(lv_obj_t * label, lv_font_t * font)
{
    if (label && font) lv_obj_set_style_text_font(label, font, 0);
}

static void set_label_if_changed(lv_obj_t * label, char * cache, size_t cache_size, const char * text)
{
    if (!label) return;
    if (strcmp(cache, text) == 0) return;
    snprintf(cache, cache_size, "%s", text);
    lv_label_set_text(label, text);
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

/* Creates one pooled alphabetical section header inside a scroll container */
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

/* Creates one pooled Porcelain music row inside a scroll container */
static void init_music_row_slot(row_slot_t * slot, lv_obj_t * parent, int w,
                                lv_event_cb_t cb, void * user_data)
{
    memset(slot, 0, sizeof(*slot));
    slot->bound_id = -1;
    slot->bound_entry = -1;

    slot->row = shelf_ui_box(parent, 0, 0, w, ROW_H);
    lv_obj_add_style(slot->row, &g_shelf_styles.card_sm, 0);
    lv_obj_add_style(slot->row, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_flag(slot->row, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(slot->row, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(slot->row, cb, LV_EVENT_SHORT_CLICKED, user_data);

    slot->eq_icon = shelf_ui_icon(slot->row, "equalizer", 14, 21, 22, SHELF_COL_PRIMARY);
    lv_obj_add_flag(slot->eq_icon, LV_OBJ_FLAG_HIDDEN);

    slot->number = shelf_ui_label(slot->row, "", SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(slot->number, 14, 22);
    lv_obj_set_width(slot->number, 28);
    lv_obj_add_flag(slot->number, LV_OBJ_FLAG_HIDDEN);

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

static void layout_music_row_slot(row_slot_t * slot, int w, bool show_eq, bool show_num,
                                  bool show_chevron, bool active, uint32_t act_bg,
                                  uint32_t act_fg)
{
    lv_obj_set_width(slot->row, w);
    lv_obj_set_style_bg_color(slot->row,
        lv_color_hex(active ? act_bg : SHELF_COL_SURFACE_CARD), 0);
    lv_obj_set_style_border_color(slot->row,
        lv_color_hex(active ? act_fg : SHELF_COL_OUTLINE_SUBTLE), 0);

    int tx = 18;
    if (show_eq) {
        lv_obj_remove_flag(slot->eq_icon, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_image_recolor(slot->eq_icon, lv_color_hex(act_fg), 0);
        lv_obj_add_flag(slot->number, LV_OBJ_FLAG_HIDDEN);
        tx = 44;
    } else if (show_num) {
        lv_obj_add_flag(slot->eq_icon, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(slot->number, LV_OBJ_FLAG_HIDDEN);
        tx = 46;
    } else {
        lv_obj_add_flag(slot->eq_icon, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(slot->number, LV_OBJ_FLAG_HIDDEN);
    }

    int right_reserve = show_chevron ? 92 : 76;
    int tw = w - tx - right_reserve;
    if (tw < 80) tw = 80;

    lv_obj_set_pos(slot->title, tx, 9);
    lv_obj_set_width(slot->title, tw);
    lv_obj_set_style_text_color(slot->title,
        lv_color_hex(active ? act_fg : SHELF_COL_ON_SURFACE), 0);

    lv_obj_set_pos(slot->sub, tx, 36);
    lv_obj_set_width(slot->sub, tw);

    if (show_chevron) {
        lv_obj_remove_flag(slot->chevron, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(slot->chevron, w - 32, 22);
        lv_obj_set_pos(slot->right, w - 92, 24);
        lv_obj_set_width(slot->right, 56);
    } else {
        lv_obj_add_flag(slot->chevron, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(slot->right, w - 72, 24);
        lv_obj_set_width(slot->right, 56);
    }
}

/* ----------------------------------------------------------- track metadata */

static void set_empty_label(const char * text)
{
    if (!g_empty_label) return;
    if (!text || !text[0]) {
        lv_obj_add_flag(g_empty_label, LV_OBJ_FLAG_HIDDEN);
        if (g_empty_box) lv_obj_add_flag(g_empty_box, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    if (strcmp(g_last_empty, text) != 0) {
        snprintf(g_last_empty, sizeof(g_last_empty), "%s", text);
        lv_label_set_text(g_empty_label, text);
    }
    lv_obj_clear_flag(g_empty_label, LV_OBJ_FLAG_HIDDEN);
    if (g_empty_box) lv_obj_clear_flag(g_empty_box, LV_OBJ_FLAG_HIDDEN);
}

static void clear_view_data(void)
{
    free(g_visible_map);
    g_visible_map = NULL;
    g_visible_songs = 0;
    free(g_groups);
    g_groups = NULL;
    g_group_count = 0;
    free(g_lib_entries);
    g_lib_entries = NULL;
    g_lib_entry_count = 0;
}

static bool group_mode(void)
{
    return g_view != VIEW_SONGS && g_drill == 0;
}

static const char * track_album_artist(const shelf_audio_track_t * t)
{
    if (t->album_artist[0]) return t->album_artist;
    if (t->artist[0]) return t->artist;
    return "未知艺术家";
}

static const char * track_album_name(const shelf_audio_track_t * t)
{
    return t->album[0] ? t->album : "未知专辑";
}

static const char * track_singer_name(const shelf_audio_track_t * t)
{
    return t->artist[0] ? t->artist : "未知歌手";
}

static unsigned artist_separators_for_view(int view)
{
    if (!shelf_artist_split_artists()) return 0;
    if (view == VIEW_ARTISTS && !shelf_artist_split_album_artists()) return 0;
    return shelf_artist_separators();
}

static int track_view_names(const shelf_audio_track_t * t, int view,
                            char out[][SHELF_ARTIST_NAME_MAX])
{
    const char * base = view == VIEW_SINGERS ? track_singer_name(t)
                                             : track_album_artist(t);
    unsigned seps = artist_separators_for_view(view);
    int n = seps ? shelf_artist_split_names(base, seps, out, SHELF_ARTIST_PARTS_MAX) : 0;
    if (n <= 0) {
        snprintf(out[0], SHELF_ARTIST_NAME_MAX, "%s", base);
        return 1;
    }
    return n;
}

static bool track_matches_artist(const shelf_audio_track_t * t, int view, const char * name)
{
    char names[SHELF_ARTIST_PARTS_MAX][SHELF_ARTIST_NAME_MAX];
    int n = track_view_names(t, view, names);
    for (int i = 0; i < n; i++) {
        if (strcasecmp(names[i], name) == 0)
            return true;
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

static int group_alpha_cmp(const void * a, const void * b)
{
    const group_t * x = (const group_t *) a;
    const group_t * y = (const group_t *) b;
    int c = alpha_name_cmp(x->name, y->name);
    if (c) return c;
    return strcasecmp(x->sub, y->sub);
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

/* Builds the flat virtualized entry array (with optional A-Z section headers) */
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
            if (g_groups && id >= 0 && id < g_group_count) name = g_groups[id].name;
        } else {
            if (g_tracks && id >= 0 && id < g_track_count) name = g_tracks[id].title;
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
    *out_total_h = y > 8 ? y : 0;
    return n;
}

static void lib_index_cb(char letter, int slot, void * ud)
{
    (void) letter;
    (void) ud;
    if (!g_list) return;
    int target_y = vlist_target_y_for_slot(g_lib_letter_y, slot);
    if (target_y < 0) return;
    lv_obj_scroll_to_y(g_list, target_y, LV_ANIM_OFF);
    update_visible_rows(true);
    update_header_collapse();
}

static void build_view_data(void)
{
    clear_view_data();
    if (!g_tracks || g_track_count <= 0) {
        if (g_list_spacer) lv_obj_set_height(g_list_spacer, 0);
        g_lib_has_index = false;
        shelf_ui_index_bar_set_visible(&g_lib_index_bar, false);
        g_lib_last_sy = -1;
        update_visible_rows(true);
        return;
    }

    if (g_view == VIEW_SONGS) {
        g_drill = 0;
        g_visible_map = (int *) malloc((size_t) g_track_count * sizeof(int));
        if (g_visible_map) {
            for (int i = 0; i < g_track_count; i++) g_visible_map[i] = i;
            g_visible_songs = g_track_count;
            qsort(g_visible_map, (size_t) g_visible_songs, sizeof(int), track_idx_alpha_cmp);
        }
    } else if (g_drill) {
        g_visible_map = (int *) malloc((size_t) g_track_count * sizeof(int));
        if (g_visible_map) {
            for (int i = 0; i < g_track_count; i++) {
                const shelf_audio_track_t * t = &g_tracks[i];
                bool match;
                if (g_view == VIEW_ALBUMS) {
                    match = strcasecmp(track_album_name(t), g_filter_album) == 0 &&
                            strcasecmp(track_album_artist(t), g_filter_artist) == 0;
                } else {
                    match = track_matches_artist(t, g_view, g_filter_artist);
                }
                if (match) g_visible_map[g_visible_songs++] = i;
            }
        }
        if (g_visible_songs == 0) {
            free(g_visible_map);
            g_visible_map = NULL;
            g_drill = 0;
        }
    }

    if (g_view == VIEW_ALBUMS && g_drill == 0) {
        g_groups = (group_t *) malloc((size_t) g_track_count * sizeof(group_t));
        if (g_groups) {
            /* Collect unique (album, album_artist) pairs and sort alphabetically */
            for (int i = 0; i < g_track_count; i++) {
                const char * aname = track_album_artist(&g_tracks[i]);
                const char * album = track_album_name(&g_tracks[i]);
                int found = -1;
                for (int j = 0; j < g_group_count; j++) {
                    if (strcasecmp(g_groups[j].name, album) == 0 &&
                        strcasecmp(g_groups[j].sub, aname) == 0) {
                        found = j;
                        break;
                    }
                }
                if (found >= 0) {
                    g_groups[found].count++;
                } else {
                    group_t * grp = &g_groups[g_group_count++];
                    memset(grp, 0, sizeof(*grp));
                    snprintf(grp->name, sizeof(grp->name), "%s", album);
                    snprintf(grp->sub, sizeof(grp->sub), "%s", aname);
                    grp->count = 1;
                    grp->initial = shelf_pinyin_initial(album);
                }
            }
            if (g_group_count > 1)
                qsort(g_groups, (size_t) g_group_count, sizeof(group_t), group_alpha_cmp);
        }
    } else if (g_view != VIEW_SONGS && g_drill == 0) {
        artist_pair_t * pairs = NULL;
        int pc = 0, cap = 0;
        for (int i = 0; i < g_track_count; i++) {
            char names[SHELF_ARTIST_PARTS_MAX][SHELF_ARTIST_NAME_MAX];
            int n = track_view_names(&g_tracks[i], g_view, names);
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
            g_groups = (group_t *) malloc((size_t) pc * sizeof(group_t));
            if (g_groups) {
                int i = 0;
                while (i < pc) {
                    int j = i + 1;
                    while (j < pc && strcasecmp(pairs[j].name, pairs[i].name) == 0) j++;
                    group_t * grp = &g_groups[g_group_count++];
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

    bool groups = group_mode();
    int item_count = groups ? g_group_count : g_visible_songs;
    bool use_alpha = (g_drill == 0) && item_count > 0;
    int total_h = 0;
    g_lib_entry_count = build_vlist_entries(groups ? NULL : g_visible_map, item_count,
                                            groups, use_alpha,
                                            &g_lib_entries, g_lib_letter_y,
                                            &g_lib_mask, &total_h);
    g_lib_has_index = use_alpha;

    int list_w = g_lib_has_index ? LIST_W_INDEX : LIST_W_FULL;
    if (g_list) lv_obj_set_width(g_list, list_w);
    if (g_list_spacer) lv_obj_set_height(g_list_spacer, total_h);
    resize_sec_pool(g_lib_secs, list_w);

    shelf_ui_index_bar_set_mask(&g_lib_index_bar, g_lib_mask);
    shelf_ui_index_bar_set_visible(&g_lib_index_bar, g_lib_has_index && !g_lyrics_open);
    if (g_lib_entry_count > 0)
        shelf_ui_index_bar_set_current(&g_lib_index_bar, g_lib_entries[0].letter);

    g_lib_last_sy = -1;
    for (int i = 0; i < ROW_POOL_SIZE; i++) {
        g_lib_rows[i].bound_id = -1;
        g_lib_rows[i].bound_entry = -1;
    }
    if (g_list) {
        lv_obj_update_layout(g_list);
        lv_obj_scroll_to_y(g_list, 0, LV_ANIM_OFF);
    }
    update_header_collapse();
    update_visible_rows(true);
}

static void update_tabs(void)
{
    uint32_t acc = style_accent();
    uint32_t acc_bg = style_accent_container();
    uint32_t on_acc_bg = style_on_accent_container();
    for (int i = 0; i < 4; i++) {
        if (!g_tabs[i]) continue;
        bool sel = (i == g_view);
        if (sel) {
            lv_obj_set_style_bg_color(g_tabs[i],
                lv_color_hex(g_style == SHELF_MUSIC_STYLE_CLASSIC ? acc : acc_bg), 0);
            lv_obj_set_style_bg_opa(g_tabs[i], LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(g_tabs[i], 1, 0);
            lv_obj_set_style_border_color(g_tabs[i], lv_color_hex(acc), 0);
            if (g_tab_labels[i]) {
                lv_obj_set_style_text_color(g_tab_labels[i],
                    lv_color_hex(g_style == SHELF_MUSIC_STYLE_CLASSIC
                                 ? SHELF_COL_ON_INK_PILL : on_acc_bg), 0);
            }
        } else {
            lv_obj_set_style_bg_color(g_tabs[i], lv_color_hex(SHELF_COL_SURFACE_LOW), 0);
            lv_obj_set_style_bg_opa(g_tabs[i], LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(g_tabs[i], 1, 0);
            lv_obj_set_style_border_color(g_tabs[i], lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);
            if (g_tab_labels[i]) {
                lv_obj_set_style_text_color(g_tab_labels[i],
                    lv_color_hex(SHELF_COL_ON_SURFACE_VARIANT), 0);
            }
        }
    }
}

static void tab_clicked_cb(lv_event_t * e)
{
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx > 3) return;
    int new_view = idx;
    int new_drill = 0;
    if (idx != VIEW_SONGS && g_view == idx && g_drill != 0) new_drill = 0;
    if (new_view == g_view && new_drill == g_drill) return;
    g_view = new_view;
    g_drill = new_drill;
    g_last_subtitle[0] = '\0';
    update_tabs();
    build_view_data();
    shelf_log("music UI: view %s",
              g_view == VIEW_ALBUMS ? "albums" :
              g_view == VIEW_ARTISTS ? "artists" :
              g_view == VIEW_SINGERS ? "singers" : "songs");
}

static void row_clicked_cb(lv_event_t * e)
{
    row_slot_t * slot = (row_slot_t *) lv_event_get_user_data(e);
    if (!slot || slot->bound_id < 0) return;
    int id = slot->bound_id;
    if (group_mode()) {
        if (id >= g_group_count) return;
        const group_t * grp = &g_groups[id];
        if (g_view == VIEW_ALBUMS) {
            snprintf(g_filter_album, sizeof(g_filter_album), "%s", grp->name);
            snprintf(g_filter_artist, sizeof(g_filter_artist), "%s", grp->sub);
            shelf_log("music UI: album %s / %s", grp->sub, grp->name);
        } else {
            snprintf(g_filter_artist, sizeof(g_filter_artist), "%s", grp->name);
            g_filter_album[0] = '\0';
            shelf_log(g_view == VIEW_SINGERS ? "music UI: singer %s" : "music UI: artist %s",
                      grp->name);
        }
        g_drill = 1;
        g_last_subtitle[0] = '\0';
        build_view_data();
        return;
    }
    if (id >= 0 && id < g_track_count) play_with_queue(id);
}

static void play_with_queue(int id)
{
    if (id < 0 || id >= g_track_count) return;
    if (g_visible_map && g_visible_songs > 0) {
        if (shelf_audio_write_queue(g_visible_map, g_visible_songs) == 0)
            shelf_audio_command("queue_load");
    }
    shelf_audio_command("play %d", id);
}

static void play_clicked_cb(lv_event_t * e)
{
    (void) e;
    shelf_audio_command("toggle");
}

static void prev_clicked_cb(lv_event_t * e)
{
    (void) e;
    shelf_audio_command("prev");
}

static void next_clicked_cb(lv_event_t * e)
{
    (void) e;
    shelf_audio_command("next");
}

static const char * mode_label(const char * mode)
{
    if (strcmp(mode, "sequential") == 0) return "顺序播放";
    if (strcmp(mode, "repeat_one") == 0) return "单曲循环";
    if (strcmp(mode, "shuffle") == 0) return "随机播放";
    return "列表循环";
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
    (void) e;
    const char * cur = g_last_mode[0] ? g_last_mode : "repeat_all";
    shelf_audio_command("set_mode %s", mode_next(cur));
}

static void progress_clicked_cb(lv_event_t * e)
{
    lv_obj_t * hit = lv_event_get_current_target(e);
    int width = lv_obj_get_width(hit);
    if (width <= 0 || g_duration_ms == 0) return;
    if (g_last_state == SHELF_AUDIO_STOPPED) return;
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
    shelf_audio_command("seek %llu", (unsigned long long) ms);
}

static void update_visible_rows(bool force)
{
    if (!g_list || !g_list_spacer) return;
    if (g_list_state != 3 || g_lib_entry_count <= 0 || !g_lib_entries) {
        for (int i = 0; i < ROW_POOL_SIZE; i++) {
            if (g_lib_rows[i].row) lv_obj_add_flag(g_lib_rows[i].row, LV_OBJ_FLAG_HIDDEN);
            g_lib_rows[i].bound_id = -1;
            g_lib_rows[i].bound_entry = -1;
        }
        for (int i = 0; i < SEC_POOL_SIZE; i++) {
            if (g_lib_secs[i].box) lv_obj_add_flag(g_lib_secs[i].box, LV_OBJ_FLAG_HIDDEN);
        }
        g_lib_last_sy = -1;
        return;
    }

    int sy = (int) lv_obj_get_scroll_y(g_list);
    if (sy < 0) sy = 0;
    if (!force && abs(sy - g_lib_last_sy) < 8) return;
    g_lib_last_sy = sy;

    int vh = lv_obj_get_height(g_list);
    if (vh <= 0) vh = 396;
    int start = vlist_find_first(g_lib_entries, g_lib_entry_count, sy);
    int max_y = sy + vh + ROW_STEP;

    if (g_lib_has_index && start < g_lib_entry_count) {
        shelf_ui_index_bar_set_current(&g_lib_index_bar, g_lib_entries[start].letter);
    }

    bool groups = group_mode();
    int list_w = g_lib_has_index ? LIST_W_INDEX : LIST_W_FULL;
    uint32_t acc = style_accent();
    uint32_t acc_bg = style_accent_container();
    int ri = 0, si = 0;
    int track_ordinal = 0;
    if (g_style == SHELF_MUSIC_STYLE_CLASSIC && !groups) {
        for (int k = 0; k < start; k++) {
            if (g_lib_entries[k].id >= 0) track_ordinal++;
        }
    }

    for (int idx = start; idx < g_lib_entry_count; idx++) {
        const vlist_entry_t * ent = &g_lib_entries[idx];
        if (ent->y > max_y) break;

        if (ent->id < 0) {
            if (si < SEC_POOL_SIZE && g_lib_secs[si].box) {
                char buf[2] = { ent->letter, '\0' };
                lv_obj_remove_flag(g_lib_secs[si].box, LV_OBJ_FLAG_HIDDEN);
                lv_obj_set_y(g_lib_secs[si].box, ent->y);
                lv_label_set_text(g_lib_secs[si].lbl, buf);
                lv_obj_set_style_text_color(g_lib_secs[si].lbl, lv_color_hex(acc), 0);
                si++;
            }
            continue;
        }

        track_ordinal++;
        if (ri >= ROW_POOL_SIZE) continue;
        row_slot_t * slot = &g_lib_rows[ri++];
        if (!slot->row) continue;

        lv_obj_remove_flag(slot->row, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_y(slot->row, ent->y);

        int id = ent->id;
        bool hl = !groups && id == g_highlight;
        bool show_num = !groups && !hl && g_style == SHELF_MUSIC_STYLE_CLASSIC;
        layout_music_row_slot(slot, list_w, hl, show_num, groups, hl, acc_bg, acc);

        if (force || slot->bound_id != id || slot->bound_entry != idx) {
            slot->bound_id = id;
            slot->bound_entry = idx;
            if (groups) {
                const group_t * grp = &g_groups[id];
                char sub[192] = "";
                char count[32] = "";
                if (g_view == VIEW_ALBUMS) {
                    snprintf(sub, sizeof(sub), "%s", grp->sub);
                    snprintf(count, sizeof(count), "%d 首", grp->count);
                } else {
                    snprintf(sub, sizeof(sub), "%d 首曲目", grp->count);
                }
                lv_label_set_text(slot->title, grp->name);
                lv_label_set_text(slot->sub, sub);
                lv_label_set_text(slot->right, count);
            } else {
                const shelf_audio_track_t * t = &g_tracks[id];
                if (show_num) {
                    char nb[16];
                    snprintf(nb, sizeof(nb), "%d", track_ordinal);
                    lv_label_set_text(slot->number, nb);
                }
                lv_label_set_text(slot->title, t->title);
                lv_label_set_text(slot->sub, t->artist[0] ? t->artist : t->album);
                char duration[32] = "";
                if (t->duration_ms > 0)
                    shelf_audio_format_time(t->duration_ms, duration, sizeof(duration));
                lv_label_set_text(slot->right, duration);
            }
        }
    }

    for (; ri < ROW_POOL_SIZE; ri++) {
        if (g_lib_rows[ri].row) lv_obj_add_flag(g_lib_rows[ri].row, LV_OBJ_FLAG_HIDDEN);
        g_lib_rows[ri].bound_id = -1;
        g_lib_rows[ri].bound_entry = -1;
    }
    for (; si < SEC_POOL_SIZE; si++) {
        if (g_lib_secs[si].box) lv_obj_add_flag(g_lib_secs[si].box, LV_OBJ_FLAG_HIDDEN);
    }
}

static void list_scroll_cb(lv_event_t * e)
{
    if (lv_event_get_code(e) == LV_EVENT_SCROLL) {
        update_visible_rows(false);
        update_header_collapse();
    }
}

static void update_header_collapse(void)
{
    if (g_style != SHELF_MUSIC_STYLE_APPLE || !g_title_big || !g_title_small || !g_list)
        return;
    int sy = (int) lv_obj_get_scroll_y(g_list);
    if (sy < 0) sy = 0;
    if (sy > 60) sy = 60;
    int t = sy * 255 / 60;
    lv_obj_set_style_text_opa(g_title_big, (lv_opa_t) (255 - t), 0);
    lv_obj_set_style_text_opa(g_title_small, (lv_opa_t) t, 0);
    lv_obj_set_pos(g_title_big, 20, 52 - sy * 22 / 60);
}

/* ------------------------------------------------------------- lyrics */

static void lyrics_clear_loaded(void)
{
    shelf_lyrics_free(&g_lyrics);
    g_lyrics_track_key[0] = '\0';
    g_lyrics_start = -1;
    g_lyrics_active = -2;
    g_lyrics_force = true;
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
    g_lyrics_start = -1;
    g_lyrics_active = -2;
    g_lyrics_force = true;
    if (!key[0]) return;
    if (shelf_lyrics_load(key, title, &g_lyrics)) {
        shelf_log("music UI: lyrics %d lines from %s", g_lyrics.count, g_lyrics.source);
    } else {
        shelf_log("music UI: no lyrics for %s", key);
    }
}

static void lyrics_render(const shelf_audio_state_t * st, bool have_track)
{
    if (!g_lyrics_panel) return;
    bool stopped = !have_track || st->state == SHELF_AUDIO_STOPPED;
    char title[320];
    if (stopped) snprintf(title, sizeof(title), "歌词 · 未播放");
    else snprintf(title, sizeof(title), "歌词 · %s", st->title[0] ? st->title : "未知曲目");
    set_label_if_changed(g_lyrics_title, g_last_lyrics_title,
                         sizeof(g_last_lyrics_title), title);

    if (stopped || g_lyrics.count == 0) {
        for (int i = 0; i < LYRIC_SLOTS; i++) {
            if (g_lyrics_labels[i]) lv_obj_add_flag(g_lyrics_labels[i], LV_OBJ_FLAG_HIDDEN);
        }
        if (g_lyrics_msg) {
            lv_label_set_text(g_lyrics_msg, stopped ? "暂无播放歌曲" :
                              "未找到歌词\n将同名 .lrc 或内嵌标签歌词放到曲目目录");
            lv_obj_clear_flag(g_lyrics_msg, LV_OBJ_FLAG_HIDDEN);
        }
        g_lyrics_start = -1;
        g_lyrics_active = -2;
        return;
    }
    if (g_lyrics_msg) lv_obj_add_flag(g_lyrics_msg, LV_OBJ_FLAG_HIDDEN);

    int active = g_lyrics.synced ? shelf_lyrics_line_at(&g_lyrics, st->position_ms) : -1;
    int start = g_lyrics_start;
    if (active >= 0) {
        start = active - LYRIC_CENTER;
        if (start < 0) start = 0;
        if (start > g_lyrics.count - LYRIC_SLOTS) start = g_lyrics.count - LYRIC_SLOTS;
        if (start < 0) start = 0;
    } else if (start < 0) {
        start = 0;
    }
    if (!g_lyrics_force && start == g_lyrics_start && active == g_lyrics_active)
        return;
    g_lyrics_start = start;
    g_lyrics_active = active;
    g_lyrics_force = false;
    uint32_t acc = style_accent();
    for (int i = 0; i < LYRIC_SLOTS; i++) {
        lv_obj_t * label = g_lyrics_labels[i];
        if (!label) continue;
        int idx = start + i;
        if (idx < 0 || idx >= g_lyrics.count) {
            lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_label_set_text(label, g_lyrics.lines[idx].text);
        lv_obj_clear_flag(label, LV_OBJ_FLAG_HIDDEN);
        bool cur = (idx == active);
        set_font(label, cur ? SHELF_FONT_BODY_LG : SHELF_FONT_BODY);
        lv_obj_set_style_text_color(label,
            lv_color_hex(cur ? acc : SHELF_COL_ON_SURFACE_MUTED), 0);
        lv_obj_set_style_text_opa(label, cur ? LV_OPA_COVER : 200, 0);
    }
}

static void lyrics_toggle_cb(lv_event_t * e)
{
    (void) e;
    if (!g_lyrics_panel) return;
    g_lyrics_open = !g_lyrics_open;
    if (g_lyrics_open) {
        lv_obj_clear_flag(g_lyrics_panel, LV_OBJ_FLAG_HIDDEN);
        shelf_anim_opa(g_lyrics_panel, LV_OPA_20, LV_OPA_COVER, SHELF_ANIM_TAB_MS, NULL);
        if (g_lyrics_btn_label) lv_label_set_text(g_lyrics_btn_label, "返回");
        shelf_ui_index_bar_set_visible(&g_lib_index_bar, false);
        g_lyrics_force = true;
    } else {
        lv_obj_add_flag(g_lyrics_panel, LV_OBJ_FLAG_HIDDEN);
        if (g_lyrics_btn_label) lv_label_set_text(g_lyrics_btn_label, "歌词");
        shelf_ui_index_bar_set_visible(&g_lib_index_bar, g_lib_has_index);
    }
    shelf_music_ui_update();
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

/* Fast integer fixed-point bilinear center-crop RGB565 resampler (MIPS-friendly,
 * eliminates blocky nearest-neighbor upscaling on Hero 440x188 & WPS covers). */
static uint16_t * rgb565_cover_bilinear(const uint16_t * src, int sw, int sh,
                                        int dst_w, int dst_h)
{
    if (!src || sw <= 0 || sh <= 0 || dst_w <= 0 || dst_h <= 0) return NULL;
    uint16_t * out = (uint16_t *) malloc((size_t) dst_w * (size_t) dst_h * sizeof(uint16_t));
    if (!out) return NULL;

    int crop_w, crop_h, crop_x, crop_y;
    if ((int64_t) sw * dst_h >= (int64_t) sh * dst_w) {
        crop_h = sh;
        crop_w = (int) ((int64_t) sh * dst_w / dst_h);
        if (crop_w < 1) crop_w = 1;
        if (crop_w > sw) crop_w = sw;
        crop_x = (sw - crop_w) / 2;
        crop_y = 0;
    } else {
        crop_w = sw;
        crop_h = (int) ((int64_t) sw * dst_h / dst_w);
        if (crop_h < 1) crop_h = 1;
        if (crop_h > sh) crop_h = sh;
        crop_x = 0;
        crop_y = (sh - crop_h) / 2;
    }

    int max_x = sw - 1;
    int max_y = sh - 1;

    for (int y = 0; y < dst_h; y++) {
        int64_t sy_fp = ((int64_t) crop_y << 8) +
                        (((int64_t) (y * 2 + 1) * crop_h * 256) / (dst_h * 2)) - 128;
        if (sy_fp < 0) sy_fp = 0;
        int y0 = (int) (sy_fp >> 8);
        int fy = (int) (sy_fp & 255);
        if (y0 >= max_y) { y0 = max_y; fy = 0; }
        int y1 = (y0 < max_y) ? (y0 + 1) : max_y;
        const uint16_t * row0 = src + (size_t) y0 * (size_t) sw;
        const uint16_t * row1 = src + (size_t) y1 * (size_t) sw;
        uint16_t * dst_row = out + (size_t) y * (size_t) dst_w;

        for (int x = 0; x < dst_w; x++) {
            int64_t sx_fp = ((int64_t) crop_x << 8) +
                            (((int64_t) (x * 2 + 1) * crop_w * 256) / (dst_w * 2)) - 128;
            if (sx_fp < 0) sx_fp = 0;
            int x0 = (int) (sx_fp >> 8);
            int fx = (int) (sx_fp & 255);
            if (x0 >= max_x) { x0 = max_x; fx = 0; }
            int x1 = (x0 < max_x) ? (x0 + 1) : max_x;

            uint16_t p00 = row0[x0], p10 = row0[x1];
            uint16_t p01 = row1[x0], p11 = row1[x1];

            uint32_t w00 = (uint32_t) ((256 - fx) * (256 - fy));
            uint32_t w10 = (uint32_t) (fx * (256 - fy));
            uint32_t w01 = (uint32_t) ((256 - fx) * fy);
            uint32_t w11 = (uint32_t) (fx * fy);

            uint32_t r = (((p00 >> 11) & 31u) * w00 + ((p10 >> 11) & 31u) * w10 +
                          ((p01 >> 11) & 31u) * w01 + ((p11 >> 11) & 31u) * w11 + 32768u) >> 16;
            uint32_t g = (((p00 >> 5)  & 63u) * w00 + ((p10 >> 5)  & 63u) * w10 +
                          ((p01 >> 5)  & 63u) * w01 + ((p11 >> 5)  & 63u) * w11 + 32768u) >> 16;
            uint32_t b = (( p00        & 31u) * w00 + ( p10        & 31u) * w10 +
                          ( p01        & 31u) * w01 + ( p11        & 31u) * w11 + 32768u) >> 16;

            dst_row[x] = (uint16_t) ((r << 11) | (g << 5) | b);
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
}

static bool decode_cover_buffers(const char * path)
{
    /* Decode native cover once (JPEG/PNG/BMP, <=440x440), then bilinearly produce
     * sharp 1:1 Hero (440x188, 165KB) and WPS/List (320x320, 204KB) RGB565 buffers. */
    uint16_t * src_px = NULL;
    int sw = 0, sh = 0;
    if (!shelf_image_decode_fit(path, 440, 440, &src_px, &sw, &sh) || !src_px)
        return false;

    uint16_t * sq_px = rgb565_cover_bilinear(src_px, sw, sh, 320, 320);
    uint16_t * hero_px = rgb565_cover_bilinear(src_px, sw, sh, HOME_HERO_W, HOME_HERO_H);
    free(src_px);

    if (!sq_px) {
        free(hero_px);
        return false;
    }

    free_cover_buffers();
    g_cover_pixels = sq_px;
    describe_pixels(&g_cover_dsc, sq_px, 320, 320);
    if (hero_px) {
        g_hero_cover_pixels = hero_px;
        describe_pixels(&g_hero_cover_dsc, hero_px, HOME_HERO_W, HOME_HERO_H);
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
        lv_image_set_src(g_cover_img, &g_cover_dsc);
        lv_obj_set_size(g_cover_img, 76, 76);
        lv_obj_set_pos(g_cover_img, 0, 0);
        lv_image_set_inner_align(g_cover_img, LV_IMAGE_ALIGN_COVER);
        g_cover_pixels_mode = true;
        g_cover_path_src[0] = '\0';
        return true;
    }
    /* Fallback for formats decoded directly by LVGL */
    const char * ext = strrchr(path, '.');
    bool jpeg = ext && (strcasecmp(ext, ".jpg") == 0 ||
                        strcasecmp(ext, ".jpeg") == 0);
    if (jpeg) {
        shelf_log("music UI: cannot decode cover %s", path);
        return false;
    }
    free_cover_buffers();
    char src[900];
    snprintf(src, sizeof(src), "S:%s", path);
    lv_image_set_src(g_cover_img, src);
    lv_obj_set_size(g_cover_img, 76, 76);
    lv_obj_set_pos(g_cover_img, 0, 0);
    lv_image_set_inner_align(g_cover_img, LV_IMAGE_ALIGN_COVER);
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
    if (!g_cover_box || !g_cover_img) return;
    const char * key = (track_path && track_path[0]) ? track_path : "";
    if (strcmp(key, g_cover_track) == 0) return;
    snprintf(g_cover_track, sizeof(g_cover_track), "%s", key);
    if (!key[0]) {
        unlink_embed_cover();
        free_cover_buffers();
        g_cover_valid = false;
        lv_obj_add_flag(g_cover_box, LV_OBJ_FLAG_HIDDEN);
        if (g_icon_img) lv_obj_clear_flag(g_icon_img, LV_OBJ_FLAG_HIDDEN);
        wps_sync_cover();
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
    if (ok) {
        g_cover_valid = true;
        lv_obj_clear_flag(g_cover_box, LV_OBJ_FLAG_HIDDEN);
        if (g_icon_img) lv_obj_add_flag(g_icon_img, LV_OBJ_FLAG_HIDDEN);
        if (embedded) shelf_log("music UI: cover embedded %s", key);
        else shelf_log("music UI: cover %s", found);
    } else {
        g_cover_valid = false;
        lv_obj_add_flag(g_cover_box, LV_OBJ_FLAG_HIDDEN);
        if (g_icon_img) lv_obj_clear_flag(g_icon_img, LV_OBJ_FLAG_HIDDEN);
    }
    wps_sync_cover();
}

static void try_load_list(void)
{
    if (!g_list) return;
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
        g_list_state = 2;
        g_tracks = NULL;
        g_track_count = 0;
        clear_view_data();
        if (g_list_spacer) lv_obj_set_height(g_list_spacer, 0);
        update_visible_rows(true);
        shelf_log("music UI: playlist is empty");
        return;
    }

    shelf_audio_free_list(g_tracks, g_track_count);
    g_tracks = tracks;
    g_track_count = count;
    g_list_state = 3;
    shelf_log("music UI: loaded %d tracks", count);
    update_tabs();
    build_view_data();
    g_last_subtitle[0] = '\0';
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

static void singer_name(int id, char * out)
{
    char names[SHELF_ARTIST_PARTS_MAX][SHELF_ARTIST_NAME_MAX];
    track_view_names(&g_tracks[id], VIEW_SINGERS, names);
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
    singer_name(g_home_current, artist);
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
            if (!track_matches_artist(&g_tracks[i], VIEW_SINGERS, name)) continue;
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
            singer_name(i, name);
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
    snprintf(g_filter_album, sizeof(g_filter_album), "%s", g_home_album_names[idx]);
    snprintf(g_filter_artist, sizeof(g_filter_artist), "%s", g_home_album_artists[idx]);
    g_view = VIEW_ALBUMS;
    g_drill = 1;
    g_last_subtitle[0] = '\0';
    update_tabs();
    build_view_data();
    if (g_list) lv_obj_scroll_to_y(g_list, 0, LV_ANIM_OFF);
    show_list_page();
}

static void home_artist_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_home_artist_count) return;
    snprintf(g_filter_artist, sizeof(g_filter_artist), "%s", g_home_artist_names[idx]);
    g_filter_album[0] = '\0';
    g_view = VIEW_SINGERS;
    g_drill = 1;
    g_last_subtitle[0] = '\0';
    update_tabs();
    build_view_data();
    if (g_list) lv_obj_scroll_to_y(g_list, 0, LV_ANIM_OFF);
    show_list_page();
}

/* ----------------------------------------------------- Tactile Acoustic Home */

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

static lv_obj_t * home_hero_icon_btn(lv_obj_t * parent, int x, int y,
                                     const char * icon, lv_event_cb_t cb)
{
    lv_obj_t * b = shelf_ui_box(parent, x, y, 44, 48);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(b, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_bg_color(b, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(b, 0, 0);
    lv_obj_set_style_bg_opa(b, 28, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_radius(b, 22, 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_SHORT_CLICKED, NULL);
    return shelf_ui_icon(b, icon, 11, 13, 22, SHELF_DARK_ON_SURFACE);
}

static void home_nav_home_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (g_home_scroll) lv_obj_scroll_to_y(g_home_scroll, 0, LV_ANIM_ON);
}

static void home_hero_toggle_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_audio_command("toggle");
}

static void home_hero_prev_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_audio_command("prev");
}

static void home_hero_next_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_audio_command("next");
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

static void home_light_build_hero(lv_obj_t * parent)
{
    /* Centered Hero Now-Playing card: x=20, w=440, h=188, r=24, solid Warm Obsidian base */
    g_home_hero = shelf_ui_box(parent, HOME_HERO_X, HOME_HERO_Y, HOME_HERO_W, HOME_HERO_H);
    lv_obj_add_flag(g_home_hero, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(g_home_hero, SHELF_RAD_XL, 0);
    lv_obj_set_style_clip_corner(g_home_hero, true, 0);
    lv_obj_set_style_bg_color(g_home_hero, lv_color_hex(0x23201E), 0);
    lv_obj_set_style_bg_opa(g_home_hero, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_home_hero, 1, 0);
    lv_obj_set_style_border_color(g_home_hero, lv_color_hex(0x3A3632), 0);
    lv_obj_add_event_cb(g_home_hero, open_wps_cb, LV_EVENT_SHORT_CLICKED, NULL);

    g_home_hero_img = lv_image_create(g_home_hero);
    lv_obj_clear_flag(g_home_hero_img, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(g_home_hero_img, 0, 0);
    lv_obj_set_size(g_home_hero_img, HOME_HERO_W, HOME_HERO_H);
    lv_image_set_inner_align(g_home_hero_img, LV_IMAGE_ALIGN_COVER);
    lv_obj_add_flag(g_home_hero_img, LV_OBJ_FLAG_HIDDEN);

    /* Rich Warm Obsidian scrim over artwork for effortless legibility */
    lv_obj_t * shade = shelf_ui_box(g_home_hero, 0, 0, HOME_HERO_W, HOME_HERO_H);
    lv_obj_clear_flag(shade, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(shade, lv_color_hex(SHELF_DARK_CANVAS), 0);
    lv_obj_set_style_bg_opa(shade, 150, 0);

    /* Subtle live-status badge */
    lv_obj_t * live_pill = shelf_ui_box(g_home_hero, 22, 18, LV_SIZE_CONTENT, 24);
    lv_obj_clear_flag(live_pill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(live_pill, lv_color_hex(SHELF_DARK_CANVAS), 0);
    lv_obj_set_style_bg_opa(live_pill, 155, 0);
    lv_obj_set_style_radius(live_pill, SHELF_RAD_PILL, 0);
    lv_obj_set_style_pad_hor(live_pill, 10, 0);
    lv_obj_set_style_pad_ver(live_pill, 4, 0);
    lv_obj_set_flex_flow(live_pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(live_pill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(live_pill, 6, 0);

    g_home_hero_badge_dot = shelf_ui_box(live_pill, 0, 0, 7, 7);
    lv_obj_set_style_radius(g_home_hero_badge_dot, 4, 0);
    lv_obj_set_style_bg_color(g_home_hero_badge_dot, lv_color_hex(SHELF_DARK_ON_MUTED), 0);
    lv_obj_set_style_bg_opa(g_home_hero_badge_dot, LV_OPA_COVER, 0);
    g_home_hero_badge_lbl = shelf_ui_label(live_pill, "未播放", SHELF_FONT_CAPTION, SHELF_DARK_ON_VARIANT);

    g_home_hero_title = shelf_ui_label(g_home_hero, "暂无播放", SHELF_FONT_BODY_LG, SHELF_DARK_ON_SURFACE);
    lv_label_set_long_mode(g_home_hero_title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(g_home_hero_title, 22, 52);
    lv_obj_set_size(g_home_hero_title, 314, 26);

    g_home_hero_artist = shelf_ui_label(g_home_hero, "从曲库选择音乐", SHELF_FONT_BODY, 0xD6CFC5);
    lv_label_set_long_mode(g_home_hero_artist, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(g_home_hero_artist, 22, 82);
    lv_obj_set_size(g_home_hero_artist, 314, 20);

    /* Acoustic Terracotta Play/Pause pill CTA */
    lv_obj_t * play = shelf_ui_box(g_home_hero, 350, 52, 68, 48);
    lv_obj_add_flag(play, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(play, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_bg_color(play, lv_color_hex(SHELF_COL_PRIMARY), 0);
    lv_obj_set_style_bg_opa(play, LV_OPA_COVER, 0);
    lv_obj_add_style(play, &g_shelf_styles.pressed_primary, LV_STATE_PRESSED);
    lv_obj_set_style_radius(play, 18, 0);
    lv_obj_add_event_cb(play, home_hero_toggle_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_home_hero_play_icon = shelf_ui_icon(play, "play_arrow_fill", 22, 12, 24, SHELF_COL_ON_PRIMARY);

    /* Transport controls & crisp wavy scrubber (all hit targets 44x48) */
    g_home_shuffle = home_hero_icon_btn(g_home_hero, 12, 128, "shuffle", home_hero_shuffle_cb);
    g_home_like    = home_hero_icon_btn(g_home_hero, 56, 128, "thumb_up", home_like_cb);
    home_hero_icon_btn(g_home_hero, 100, 128, "skip_previous_fill", home_hero_prev_cb);
    home_hero_icon_btn(g_home_hero, 336, 128, "skip_next_fill", home_hero_next_cb);
    home_hero_icon_btn(g_home_hero, 384, 128, "queue_music", queue_open_cb);

    lv_obj_t * hit = shelf_ui_box(g_home_hero, 148, 128, HOME_HERO_PROG_W, 48);
    lv_obj_add_flag(hit, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(hit, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(hit, progress_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);

    lv_obj_t * track = shelf_ui_box(hit, 0, 23, HOME_HERO_PROG_W, 2);
    lv_obj_clear_flag(track, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(track, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(track, 72, 0);

    g_home_hero_progress = shelf_ui_box(hit, 0, 18, 0, 12);
    lv_obj_clear_flag(g_home_hero_progress, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_clip_corner(g_home_hero_progress, false, 0);
    static const lv_point_precise_t wave[] = {
        {0, 6}, {12, 9}, {24, 9}, {38, 5}, {52, 3}, {66, 5}, {80, 9},
        {94, 9}, {108, 5}, {122, 3}, {136, 5}, {150, 9}, {166, 8}, {184, 5}
    };
    lv_obj_t * line = lv_line_create(g_home_hero_progress);
    lv_line_set_points(line, wave, sizeof(wave) / sizeof(wave[0]));
    lv_obj_set_style_line_color(line, lv_color_hex(SHELF_DARK_PRIMARY), 0);
    lv_obj_set_style_line_width(line, 2, 0);
    lv_obj_set_style_line_rounded(line, true, 0);

    g_home_thumb = shelf_ui_box(hit, 0, 15, 4, 18);
    lv_obj_clear_flag(g_home_thumb, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_home_thumb, lv_color_hex(SHELF_DARK_ON_SURFACE), 0);
    lv_obj_set_style_bg_opa(g_home_thumb, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_home_thumb, 2, 0);
}

static void home_light_build_appbar(lv_obj_t * parent)
{
    /* Smooth collapsing Porcelain floating header bar (r=32, #FFFFFF + 1px #E5E1D9) */
    g_home_appbar = shelf_ui_box(parent, 20, -72, 440, 64);
    lv_obj_add_style(g_home_appbar, &g_shelf_styles.card, 0);
    lv_obj_set_style_radius(g_home_appbar, 32, 0);
    lv_obj_add_flag(g_home_appbar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_home_appbar, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_home_appbar, open_wps_cb, LV_EVENT_SHORT_CLICKED, NULL);

    shelf_ui_button(g_home_appbar, 8, 8, 48, 48, SHELF_BTN_ICON_TONAL,
                    "expand_less", NULL, home_nav_home_cb, NULL);

    g_home_bar_title = shelf_ui_label(g_home_appbar, "音乐", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_label_set_long_mode(g_home_bar_title, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
    lv_obj_set_style_text_align(g_home_bar_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_size(g_home_bar_title, 304, 24);
    lv_obj_center(g_home_bar_title);

    lv_obj_t * trail = shelf_ui_box(g_home_appbar, 384, 8, 48, 48);
    lv_obj_add_flag(trail, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(trail, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(trail, &g_shelf_styles.btn_filled, 0);
    lv_obj_add_style(trail, &g_shelf_styles.pressed_primary, LV_STATE_PRESSED);
    lv_obj_add_event_cb(trail, home_hero_toggle_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_home_bar_play = shelf_ui_icon(trail, "play_arrow_fill", 12, 12, 24, SHELF_COL_ON_PRIMARY);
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
    return (browse.tab == NAV_ARTISTS && !g_drill) ||
           (browse.tab == NAV_FOLDERS && browse.folder < 0);
}

static bool browse_is_drilled(void)
{
    return (browse.tab == NAV_ARTISTS && g_drill) ||
           (browse.tab == NAV_FOLDERS && browse.folder >= 0);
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
    if (vh <= 0) vh = 478;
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
        layout_music_row_slot(slot, list_w, hl, false, is_grp, hl,
                              SHELF_COL_PRIMARY_CONTAINER, SHELF_COL_PRIMARY);

        if (force || slot->bound_id != id || slot->bound_entry != idx) {
            slot->bound_id = id;
            slot->bound_entry = idx;
            const char * title = "";
            const char * subtitle = "";
            char info[SHELF_AUDIO_PATH_LEN], duration[24] = "";

            if (is_grp && browse.tab == NAV_ARTISTS) {
                title = g_groups[id].name;
                snprintf(info, sizeof(info), "%d 首曲目", g_groups[id].count);
                subtitle = info;
            } else if (is_grp) {
                folder_path(id, info);
                const char * slash = strrchr(info, '/');
                title = slash && slash[1] ? slash + 1 : info;
                subtitle = info;
            } else {
                const shelf_audio_track_t * track = &g_tracks[id];
                title = track->title;
                subtitle = track_singer_name(track);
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
    bool artists = browse_groups() && browse.tab == NAV_ARTISTS;
    int n = artists ? g_group_count : g_visible_songs;

    free(browse.matches);
    browse.matches = n ? (int *) malloc((size_t) n * sizeof(int)) : NULL;
    browse.count = 0;

    for (int i = 0; browse.matches && i < n; i++) {
        int id = artists ? i : g_visible_map[i];
        if (artists) {
            if (*q && !strcasestr(g_groups[id].name, q)) continue;
        } else if (browse_groups()) {
            char path[SHELF_AUDIO_PATH_LEN];
            folder_path(id, path);
            if (*q && !strcasestr(path, q)) continue;
        } else {
            const shelf_audio_track_t * t = &g_tracks[id];
            if (browse.folder >= 0 && folder_cmp(&id, &browse.folder)) continue;
            if (*q && !strcasestr(t->title, q) && !strcasestr(t->artist, q) &&
                !strcasestr(t->album, q)) continue;
        }
        browse.matches[browse.count++] = id;
    }

    if (browse.tab == NAV_FOLDERS && browse_groups() && browse.count > 0) {
        qsort(browse.matches, (size_t) browse.count, sizeof(int), folder_cmp);
        int unique = 1;
        for (int i = 1; i < browse.count; i++) {
            if (folder_cmp(&browse.matches[i], &browse.matches[unique - 1]))
                browse.matches[unique++] = browse.matches[i];
        }
        browse.count = unique;
    } else if (!browse_groups() && browse.count > 1 && browse.tab == NAV_LIBRARY) {
        qsort(browse.matches, (size_t) browse.count, sizeof(int), track_idx_alpha_cmp);
    }

    /* Enable A-Z / Pinyin fast-scrubber on Artists and Library (when not filtering) */
    bool alpha_view = (browse.tab == NAV_ARTISTS && !g_drill) ||
                      (browse.tab == NAV_LIBRARY);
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
    browse.folder = -1;
    shelf_ui_bottom_nav_set_active(&g_bottom_nav, tab);

    if (tab == NAV_MUSIC) {
        lv_obj_add_flag(browse.page, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(g_home_scroll, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(g_home_appbar, LV_OBJ_FLAG_HIDDEN);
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

    g_view = (tab == NAV_ARTISTS) ? VIEW_SINGERS : VIEW_SONGS;
    g_drill = 0;
    g_last_subtitle[0] = '\0';
    update_tabs();
    build_view_data();
    if (*lv_textarea_get_text(browse.search)) lv_textarea_set_text(browse.search, "");
    else browse_filter();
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
        if (id >= g_group_count) return;
        snprintf(g_filter_artist, sizeof(g_filter_artist), "%s", g_groups[id].name);
        lv_label_set_text(browse.drill_title, g_filter_artist);
        g_drill = 1;
        g_last_subtitle[0] = '\0';
        build_view_data();
    } else {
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

static void browse_build(lv_obj_t * parent)
{
    browse.page = shelf_ui_box(parent, 0, 0, SHELF_W, 672);
    lv_obj_add_flag(browse.page, LV_OBJ_FLAG_HIDDEN);

    /* Top-level browse header (Display title + Detailed Library shortcut button) */
    browse.top_hdr = shelf_ui_box(browse.page, 0, 0, SHELF_W, 118);
    browse.title = shelf_ui_label(browse.top_hdr, "", SHELF_FONT_DISPLAY, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(browse.title, SHELF_MARGIN_X, SHELF_HDR_LARGE_TITLE_Y);
    lv_obj_set_size(browse.title, 360, 58);
    lv_label_set_long_mode(browse.title, LV_LABEL_LONG_MODE_DOTS);

    shelf_ui_button(browse.top_hdr, SHELF_W - SHELF_MARGIN_X - SHELF_TOUCH_MIN,
                    SHELF_HDR_LARGE_TITLE_Y + 4, SHELF_TOUCH_MIN, SHELF_TOUCH_MIN,
                    SHELF_BTN_ICON_CIRCLE, "library_music", NULL, home_library_cb, NULL);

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

    /* Unified 52px search bar */
    browse.search = shelf_ui_search_create(browse.page, 124, "搜索", 64, browse_search_cb);

    /* Empty state label */
    browse.empty = shelf_ui_label(browse.page, "", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(browse.empty, SHELF_MARGIN_X, 340);
    lv_obj_set_width(browse.empty, SHELF_CONTENT_W);
    lv_obj_set_style_text_align(browse.empty, LV_TEXT_ALIGN_CENTER, 0);

    /* Virtualized scrollable list (clears y=674 floating bottom nav) */
    browse.list = shelf_ui_scroll_col(browse.page, LIST_X, 188, LIST_W_FULL, 476);
    browse.spacer = shelf_ui_box(browse.list, 0, 0, 1, 0);
    lv_obj_clear_flag(browse.spacer, LV_OBJ_FLAG_CLICKABLE);

    for (int i = 0; i < SEC_POOL_SIZE; i++) {
        init_sec_slot(&browse.secs[i], browse.list, LIST_W_FULL);
    }
    for (int i = 0; i < ROW_POOL_SIZE; i++) {
        init_music_row_slot(&browse.rows[i], browse.list, LIST_W_FULL,
                            browse_click_cb, &browse.rows[i]);
    }
    lv_obj_add_event_cb(browse.list, browse_scroll_cb, LV_EVENT_SCROLL, NULL);

    /* Right-edge A-Z / # Pinyin Fast-Scrubber */
    shelf_ui_index_bar_create(&browse.index_bar, browse.page, 190, 470, browse_index_cb, NULL);
    shelf_ui_index_bar_set_visible(&browse.index_bar, false);
}

static void build_home_page_light(lv_obj_t * parent)
{
    g_home_page = shelf_ui_page_create(parent, false);
    lv_obj_clear_flag(g_home_page, LV_OBJ_FLAG_CLICKABLE);

    /* Clipped strictly at bottom-nav midline (h=712) so tiles NEVER bleed into pill corners */
    g_home_scroll = shelf_ui_scroll_col(g_home_page, 0, 0, SHELF_W, HOME_SCROLL_H);
    lv_obj_add_event_cb(g_home_scroll, home_light_scroll_cb, LV_EVENT_SCROLL, NULL);

    /* Display Header */
    lv_obj_t * title = shelf_ui_label(g_home_scroll, "音乐", SHELF_FONT_DISPLAY, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(title, SHELF_MARGIN_X, SHELF_HDR_LARGE_TITLE_Y);
    shelf_ui_button(g_home_scroll, SHELF_W - SHELF_MARGIN_X - SHELF_TOUCH_MIN,
                    SHELF_HDR_LARGE_TITLE_Y + 4, SHELF_TOUCH_MIN, SHELF_TOUCH_MIN,
                    SHELF_BTN_ICON_CIRCLE, "library_music", NULL, home_library_cb, NULL);

    home_section_label(g_home_scroll, SHELF_MARGIN_X, 126, "正在播放");
    home_light_build_hero(g_home_scroll);

    /* Full-width horizontal Artist scroller (x=0, w=480, pad_hor=20 — zero right-clip!) */
    g_artist_heading = home_section_label(g_home_scroll, SHELF_MARGIN_X, 378, "常听艺人");
    g_home_artists_row = home_light_hscroll(g_home_scroll, 418, 156);

    /* Full-width horizontal Recent/Album scroller (x=0, w=480, pad_hor=20) */
    g_album_heading = home_section_label(g_home_scroll, SHELF_MARGIN_X, 590, "专辑");
    g_home_albums_row = home_light_hscroll(g_home_scroll, 630, 188);

    /* Generous bottom breathing spacer so last row scrolls cleanly above floating nav */
    lv_obj_t * spacer = shelf_ui_box(g_home_scroll, 0, 824, 1, 160);
    lv_obj_clear_flag(spacer, LV_OBJ_FLAG_CLICKABLE);

    /* Opaque #F8F7F4 floor apron (y=712..800) behind bottom nav: zero corner/home-bar bleed */
    lv_obj_t * apron = shelf_ui_box(g_home_page, 0, 712, SHELF_W, 88);
    lv_obj_set_style_bg_color(apron, lv_color_hex(SHELF_COL_CANVAS), 0);
    lv_obj_set_style_bg_opa(apron, LV_OPA_COVER, 0);
    lv_obj_clear_flag(apron, LV_OBJ_FLAG_CLICKABLE);

    load_recent();
    browse_build(g_home_page);

    /* Floating Porcelain Bottom Nav at y=674..750 (clears y=756..800 home strip) */
    static const char * const nav_icons[NAV_COUNT] = {
        "music_note", "groups", "list", "folder"
    };
    shelf_ui_bottom_nav_create(&g_bottom_nav, g_home_page,
                               nav_icons, nav_names, NAV_COUNT, NAV_MUSIC, browse_nav_cb);

    home_light_build_appbar(g_home_page);
    g_home_appbar_shown = false;
    g_home_hero_cover_key[0] = '\0';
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
            const shelf_audio_track_t * t = &g_tracks[st->track];
            artist = t->artist[0] ? t->artist : "未知艺术家";
        } else {
            artist = "未知艺术家";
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
            singer_name(id, name);
            liked = artist_favorite(name, false);
        }
        if (playing && remember_track(id)) home_build_library_rows();
        shelf_icon_set(g_home_like, liked ? "thumb_up_fill" : "thumb_up");
        lv_obj_set_style_image_recolor(g_home_like,
            lv_color_hex(liked ? SHELF_DARK_PRIMARY : SHELF_DARK_ON_SURFACE), 0);
        lv_obj_set_style_opa(g_home_like,
            (id < 0 || !g_tracks || id >= g_track_count || !g_tracks[id].artist[0])
            ? LV_OPA_50 : LV_OPA_COVER, 0);

        /* Subtle solid ceramic tint behind dark scrim (zero banding!) */
        uint32_t base_col = (id >= 0) ? shelf_color_mix_hex(ceramic_color(title, 7),
                                                            SHELF_DARK_CANVAS, 35)
                                      : 0x23201E;
        lv_obj_set_style_bg_color(g_home_hero, lv_color_hex(base_col), 0);
    }

    int shuffled = (st && strcmp(st->mode, "shuffle") == 0) ? 1 : 0;
    if (g_home_shuffle && shuffled != g_home_last_shuffled) {
        g_home_last_shuffled = shuffled;
        lv_obj_set_style_image_recolor(g_home_shuffle,
            lv_color_hex(shuffled ? SHELF_DARK_PRIMARY : SHELF_DARK_ON_SURFACE), 0);
        lv_obj_set_style_bg_opa(lv_obj_get_parent(g_home_shuffle), shuffled ? 36 : 0, 0);
    }

    if (g_home_hero_img) {
        char key[1024];
        key[0] = '\0';
        if (g_cover_valid)
            snprintf(key, sizeof(key), "%d|%s", g_cover_pixels_mode ? 1 : 0,
                     g_cover_pixels_mode ? g_cover_track : g_cover_path_src);
        if (strcmp(key, g_home_hero_cover_key) != 0) {
            if (key[0]) {
                if (g_cover_pixels_mode && g_hero_cover_pixels) {
                    lv_image_set_src(g_home_hero_img, &g_hero_cover_dsc);
                } else if (g_cover_pixels_mode) {
                    lv_image_set_src(g_home_hero_img, &g_cover_dsc);
                } else {
                    snprintf(g_home_hero_cover_src, sizeof(g_home_hero_cover_src),
                             "S:%s", g_cover_path_src);
                    lv_image_set_src(g_home_hero_img, g_home_hero_cover_src);
                }
                lv_obj_remove_flag(g_home_hero_img, LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_obj_add_flag(g_home_hero_img, LV_OBJ_FLAG_HIDDEN);
            }
            snprintf(g_home_hero_cover_key, sizeof(g_home_hero_cover_key), "%s", key);
        }
    }

    if (g_home_hero_progress) {
        uint64_t dur = have_track && st ? st->duration_ms : 0;
        int w = dur ? (int) ((st->position_ms * (uint64_t) HOME_HERO_PROG_W) / dur) : 0;
        if (w < 0) w = 0;
        if (w > HOME_HERO_PROG_W) w = HOME_HERO_PROG_W;
        if (w != g_home_last_prog_w) {
            g_home_last_prog_w = w;
            lv_obj_set_width(g_home_hero_progress, w);
            int tx = w * (HOME_HERO_PROG_W - 4) / HOME_HERO_PROG_W;
            lv_obj_set_x(g_home_thumb, tx);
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

static void show_home_page(void)
{
    if (!g_home_page) return;
    if (browse.tab != NAV_MUSIC) browse_select(NAV_MUSIC);
    if (g_list_page) lv_obj_add_flag(g_list_page, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(g_home_page, LV_OBJ_FLAG_HIDDEN);
    if (g_wps_root) lv_obj_move_foreground(g_wps_root);
    if (g_queue_sheet) lv_obj_move_foreground(g_queue_sheet);
    shelf_log("music UI: home");
}

static void show_list_page(void)
{
    if (g_list_page) lv_obj_remove_flag(g_list_page, LV_OBJ_FLAG_HIDDEN);
    if (g_home_page) lv_obj_add_flag(g_home_page, LV_OBJ_FLAG_HIDDEN);
    if (g_wps_root) lv_obj_move_foreground(g_wps_root);
    if (g_queue_sheet) lv_obj_move_foreground(g_queue_sheet);
    shelf_log("music UI: list");
}

static void list_home_cb(lv_event_t * e)
{
    (void) e;
    show_home_page();
}

static void home_library_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    show_list_page();
}

static void open_wps_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    open_wps();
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

static void wps_cover_resize_inner(int w, int h)
{
    if (g_wps_cover_img) {
        lv_obj_set_pos(g_wps_cover_img, 0, 0);
        lv_obj_set_size(g_wps_cover_img, w, h);
        lv_image_set_scale(g_wps_cover_img, 256);
        lv_image_set_inner_align(g_wps_cover_img, LV_IMAGE_ALIGN_COVER);
    }
    if (g_wps_cover_art) {
        lv_obj_set_size(g_wps_cover_art, w, h);
        lv_obj_t * ring = lv_obj_get_child(g_wps_cover_art, 0);
        if (ring && ring != g_wps_cover_art_label) {
            int d = (w * 58) / 100;
            lv_obj_set_size(ring, d, d);
            lv_obj_set_style_radius(ring, d / 2, 0);
            lv_obj_center(ring);
        }
    }
    if (g_wps_cover_art_label) lv_obj_center(g_wps_cover_art_label);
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
        if (g_wps_cover_art_label) lv_obj_add_flag(g_wps_cover_art_label, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(g_wps_cover_img, LV_OBJ_FLAG_HIDDEN);
        if (g_wps_cover_art_label) lv_obj_remove_flag(g_wps_cover_art_label, LV_OBJ_FLAG_HIDDEN);
    }
}

static void wps_apply_layout(bool animate)
{
    if (!g_wps_root) return;
    /* Solid Warm Obsidian #141312 across all 3 WPS layouts — ZERO RGB565 banding */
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
    if (g_wps_dragging && (g_wps_drag_dy > 40 || g_wps_drag_dy < -40)) return;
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
    if (dir == LV_DIR_LEFT) shelf_audio_command("next");
    else if (dir == LV_DIR_RIGHT) shelf_audio_command("prev");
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
            wps_cover_target(false, &tx, &ty, &tw, &th);
            int off = dy / 4;
            if (off < -42) off = -42;
            lv_obj_set_y(g_wps_cover, ty + off);
            if (g_wps_lyrics_panel && -dy > 30) {
                lv_obj_remove_flag(g_wps_lyrics_panel, LV_OBJ_FLAG_HIDDEN);
                lv_obj_set_style_opa(g_wps_lyrics_panel,
                    (lv_opa_t) (-dy * 2 > 220 ? 220 : -dy * 2), 0);
            }
        } else if (g_wps_lyrics_mode && dy > 0) {
            wps_cover_target(true, &tx, &ty, &tw, &th);
            int off = dy / 5;
            if (off > 26) off = 26;
            lv_obj_set_pos(g_wps_cover, tx + off, ty);
        }
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        int dy = g_wps_drag_dy;
        g_wps_dragging = false;
        if (!g_wps_lyrics_mode && dy < -64) {
            wps_set_lyrics_mode(true, true);
        } else if (g_wps_lyrics_mode && dy > 64) {
            wps_set_lyrics_mode(false, true);
        } else {
            int x, y, w, h;
            wps_cover_target(g_wps_lyrics_mode, &x, &y, &w, &h);
            wps_cover_move(x, y, w, h, true);
            if (!g_wps_lyrics_mode && g_wps_lyrics_panel) {
                lv_obj_set_style_opa(g_wps_lyrics_panel, LV_OPA_COVER, 0);
                lv_obj_add_flag(g_wps_lyrics_panel, LV_OBJ_FLAG_HIDDEN);
            }
        }
        g_wps_drag_dy = 0;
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

    /* Top bar: symmetric 48x48 dark buttons + truly centered "正在播放" */
    g_wps_back_btn = shelf_ui_button(g_wps_root, 20, 28, 48, 48,
                                     SHELF_BTN_ICON_DARK, "expand_more", NULL,
                                     wps_close_cb, NULL);

    lv_obj_t * heading = shelf_ui_label(g_wps_root, "正在播放", SHELF_FONT_BODY,
                                        SHELF_DARK_ON_VARIANT);
    lv_obj_set_pos(heading, 120, 42);
    lv_obj_set_width(heading, 240);
    lv_obj_set_style_text_align(heading, LV_TEXT_ALIGN_CENTER, 0);

    /* Preserves exact (436, 52) center for main_preview.c music-wps-queue */
    g_wps_queue_btn = shelf_ui_button(g_wps_root, 412, 28, 48, 48,
                                      SHELF_BTN_ICON_DARK, "queue_music", NULL,
                                      queue_open_cb, NULL);

    /* Album Cover: r=20 + crisp 1px #2E2C29 rim */
    g_wps_cover = shelf_ui_box(g_wps_root, 90, 104, 300, 300);
    lv_obj_add_flag(g_wps_cover, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_wps_cover, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_radius(g_wps_cover, SHELF_RAD_LG, 0);
    lv_obj_set_style_clip_corner(g_wps_cover, true, 0);
    lv_obj_set_style_border_width(g_wps_cover, 1, 0);
    lv_obj_set_style_border_color(g_wps_cover, lv_color_hex(0x2E2C29), 0);
    lv_obj_add_event_cb(g_wps_cover, wps_cover_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);

    g_wps_cover_art = shelf_ui_box(g_wps_cover, 0, 0, 300, 300);
    lv_obj_clear_flag(g_wps_cover_art, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_wps_cover_art, lv_color_hex(0x22201E), 0);
    lv_obj_set_style_bg_opa(g_wps_cover_art, LV_OPA_COVER, 0);

    lv_obj_t * vinyl_ring = shelf_ui_box(g_wps_cover_art, 0, 0, 176, 176);
    lv_obj_clear_flag(vinyl_ring, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(vinyl_ring, 88, 0);
    lv_obj_set_style_border_width(vinyl_ring, 1, 0);
    lv_obj_set_style_border_color(vinyl_ring, lv_color_hex(0x3A3632), 0);
    lv_obj_center(vinyl_ring);

    g_wps_cover_art_label = shelf_ui_label(g_wps_cover_art, "♪",
                                           SHELF_FONT_DISPLAY, SHELF_DARK_ON_SURFACE);
    lv_obj_center(g_wps_cover_art_label);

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

    /* Subtle audio format pill badge */
    g_wps_format_pill = shelf_ui_box(g_wps_root, 0, 498, LV_SIZE_CONTENT, 24);
    lv_obj_clear_flag(g_wps_format_pill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_wps_format_pill, lv_color_hex(SHELF_DARK_SURFACE_LOW), 0);
    lv_obj_set_style_bg_opa(g_wps_format_pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_wps_format_pill, 1, 0);
    lv_obj_set_style_border_color(g_wps_format_pill, lv_color_hex(0x2E2C29), 0);
    lv_obj_set_style_radius(g_wps_format_pill, SHELF_RAD_PILL, 0);
    lv_obj_set_style_pad_hor(g_wps_format_pill, 12, 0);
    lv_obj_set_style_pad_ver(g_wps_format_pill, 4, 0);
    g_wps_format_lbl = shelf_ui_label(g_wps_format_pill, "HI-FI AUDIO",
                                      SHELF_FONT_CAPTION, SHELF_DARK_ON_VARIANT);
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

    /* Seekable Terracotta Progress Scrubber (hit zone 416x40) */
    lv_obj_t * phit = shelf_ui_box(g_wps_root, 32, 548, 416, 40);
    lv_obj_add_flag(phit, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(phit, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(phit, progress_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);

    lv_obj_t * ptrack = shelf_ui_box(phit, 0, 18, 416, 4);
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

    /* Solid Warm Ivory #F5F3EE Play/Pause circle with #141312 glyph for punchy contrast */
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

    lv_obj_add_flag(g_wps_root, LV_OBJ_FLAG_HIDDEN);
    wps_apply_layout(false);
}

static void wps_reset_caches(void)
{
    g_wps_last_title[0] = '\0';
    g_wps_last_artist[0] = '\0';
    g_wps_last_badge[0] = '\0';
    g_wps_last_cover_key[0] = '\0';
    g_wps_last_pw = -1;
    g_wps_last_pos_sec = (uint64_t) -1;
    g_wps_last_dur_sec = (uint64_t) -1;
    g_wps_last_playing = -1;
    g_wps_last_mode[0] = '\0';
    g_wps_last_lyr_active = -3;
    g_wps_last_lyr_count = -1;
    g_wps_last_lyr_stopped = -1;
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

static void wps_format_badge_text(const shelf_audio_track_t * t, char * out, size_t sz)
{
    if (!t || !t->format[0]) {
        snprintf(out, sz, "LOCAL AUDIO");
        return;
    }
    char fmt[16];
    size_t i = 0;
    for (; t->format[i] && i < sizeof(fmt) - 1; i++)
        fmt[i] = (char) toupper((unsigned char) t->format[i]);
    fmt[i] = '\0';

    bool lossless = (strcmp(fmt, "FLAC") == 0 || strcmp(fmt, "WAV") == 0 ||
                     strcmp(fmt, "ALAC") == 0 || strcmp(fmt, "AIFF") == 0 ||
                     strcmp(fmt, "DSD") == 0);
    snprintf(out, sz, lossless ? "%s · LOSSLESS" : "%s · AUDIO", fmt);
}

static void wps_update(const shelf_audio_state_t * st, bool have_track)
{
    if (!g_wps_root) return;
    const char * title = (have_track && st->title[0]) ? st->title : "未播放";
    if (strcmp(g_wps_last_title, title) != 0) {
        snprintf(g_wps_last_title, sizeof(g_wps_last_title), "%s", title);
        lv_label_set_text(g_wps_title, title);
        char g[8];
        first_glyph(title, g);
        if (g_wps_cover_art_label) lv_label_set_text(g_wps_cover_art_label, g);
        if (g_wps_cover_art) {
            uint32_t col = have_track
                ? shelf_color_mix_hex(ceramic_color(title, 7), SHELF_DARK_SURFACE_LOW, 45)
                : 0x22201E;
            lv_obj_set_style_bg_color(g_wps_cover_art, lv_color_hex(col), 0);
        }
    }

    char artist[256] = "Shelf 音乐";
    char badge[32] = "LOCAL AUDIO";
    if (have_track && st->track >= 0 && st->track < g_track_count && g_tracks) {
        const shelf_audio_track_t * t = &g_tracks[st->track];
        snprintf(artist, sizeof(artist), "%s · %s",
                 t->artist[0] ? t->artist : "未知艺术家",
                 t->album[0] ? t->album : "未知专辑");
        wps_format_badge_text(t, badge, sizeof(badge));
    }
    if (strcmp(g_wps_last_artist, artist) != 0) {
        snprintf(g_wps_last_artist, sizeof(g_wps_last_artist), "%s", artist);
        lv_label_set_text(g_wps_artist, artist);
    }
    if (g_wps_format_lbl && strcmp(g_wps_last_badge, badge) != 0) {
        snprintf(g_wps_last_badge, sizeof(g_wps_last_badge), "%s", badge);
        lv_label_set_text(g_wps_format_lbl, badge);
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
        int pw = (int) ((uint64_t) 416 * pos / dur);
        if (pw != g_wps_last_pw) {
            g_wps_last_pw = pw;
            lv_obj_set_width(g_wps_progress_fill, pw);
            if (g_wps_progress_knob) {
                int kx = pw - 6;
                if (kx < 0) kx = 0;
                if (kx > 404) kx = 404;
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
            lv_label_set_text(slot->artist, t->artist[0] ? t->artist : "未知艺术家");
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

static void queue_backdrop_cb(lv_event_t * e)
{
    (void) e;
    if (g_queue_sheet) lv_obj_add_flag(g_queue_sheet, LV_OBJ_FLAG_HIDDEN);
    if (g_queue_confirm) {
        lv_obj_delete(g_queue_confirm);
        g_queue_confirm = NULL;
    }
    g_queue_sheet_open = false;
}

static void queue_card_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
}

static void queue_close_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    queue_backdrop_cb(e);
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
    if (!g_queue_sheet) return;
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

    shelf_ui_button(g_queue_card, 300, 24, 104, 44, SHELF_BTN_DESTRUCTIVE,
                    "delete_sweep", "清空", queue_clear_cb, NULL);
    shelf_ui_button(g_queue_card, 412, 24, 48, 44, SHELF_BTN_ICON_DARK,
                    "expand_more", NULL, queue_close_cb, NULL);

    shelf_ui_divider(g_queue_card, 20, 82, 440, true);

    g_queue_list = shelf_ui_scroll_col(g_queue_card, 20, 92, 440, 536);
    lv_obj_add_event_cb(g_queue_list, queue_scroll_cb, LV_EVENT_SCROLL, NULL);

    g_queue_spacer = shelf_ui_box(g_queue_list, 0, 0, 1, 0);
    lv_obj_clear_flag(g_queue_spacer, LV_OBJ_FLAG_CLICKABLE);

    /* Virtualized 10-row pool (O(1) memory even for 2048 tracks) */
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

    /* Empty queue container */
    g_queue_empty = shelf_ui_box(g_queue_card, 20, 180, 440, 200);
    lv_obj_add_flag(g_queue_empty, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t * emsg = shelf_ui_label(g_queue_empty,
        "当前没有播放队列\n从歌曲 / 专辑列表点歌后会生成当前队列",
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

/* ---------------------------- Harmonized Tactile Acoustic Detailed Library */

static void build_music_view(lv_obj_t * parent, const shelf_app_t * app)
{
    g_list_page = shelf_ui_page_create(parent, false);
    lv_obj_clear_flag(g_list_page, LV_OBJ_FLAG_CLICKABLE);
    parent = g_list_page;

    bool classic = (g_style == SHELF_MUSIC_STYLE_CLASSIC);
    bool apple = (g_style == SHELF_MUSIC_STYLE_APPLE);
    bool qq = (g_style == SHELF_MUSIC_STYLE_QQ);

    int tabs_y   = qq ? 190 : 132;
    int list_y   = qq ? 246 : 186;
    int list_h   = qq ? 338 : 398;
    int lyrics_y = tabs_y;
    int lyrics_h = (PLAYER_Y - 12) - lyrics_y;

    uint32_t acc = style_accent();

    /* Top-left Home button covers (60, 22) for main_preview.c music-list-home */
    lv_obj_t * home_btn = shelf_ui_button(parent, 16, 4, 96, 44,
                                          SHELF_BTN_SECONDARY, "home", "主页",
                                          list_home_cb, NULL);
    (void) home_btn;

    if (qq) {
        /* Refined Acoustic Teal Porcelain Hero Banner (zero dark neon gradients!) */
        lv_obj_t * hero = shelf_ui_box(parent, 20, 56, 440, 122);
        lv_obj_set_style_bg_color(hero, lv_color_hex(SHELF_COL_SECONDARY_CONTAINER), 0);
        lv_obj_set_style_bg_opa(hero, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(hero, SHELF_RAD_XL, 0);
        lv_obj_set_style_border_width(hero, 1, 0);
        lv_obj_set_style_border_color(hero, lv_color_hex(0xBDDCD7), 0);
        lv_obj_set_style_clip_corner(hero, true, 0);

        lv_obj_t * hero_title = shelf_ui_label(hero, app->name, SHELF_FONT_TITLE_LG,
                                               SHELF_COL_ON_SECONDARY_CONT);
        lv_obj_set_pos(hero_title, 104, 18);

        g_subtitle = shelf_ui_label(hero, "发现好音乐", SHELF_FONT_BODY, SHELF_COL_SECONDARY);
        lv_obj_set_pos(g_subtitle, 106, 58);
        lv_label_set_long_mode(g_subtitle, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_size(g_subtitle, 244, 20);

        lv_obj_t * hero_tag = shelf_ui_badge(hero, "本地音乐 · 无损播放",
                                             SHELF_COL_SURFACE_CARD, SHELF_COL_SECONDARY);
        lv_obj_set_pos(hero_tag, 104, 84);
    } else if (apple) {
        g_title_big = shelf_ui_label(parent, app->name, SHELF_FONT_METRIC, SHELF_COL_ON_SURFACE);
        lv_obj_set_pos(g_title_big, 20, 52);

        g_title_small = shelf_ui_label(parent, app->name, SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
        lv_obj_set_style_text_opa(g_title_small, LV_OPA_TRANSP, 0);
        lv_obj_set_pos(g_title_small, 124, 14);

        g_subtitle = shelf_ui_label(parent, "正在载入曲库…", SHELF_FONT_BODY,
                                    SHELF_COL_ON_SURFACE_VARIANT);
        lv_obj_set_pos(g_subtitle, 22, 102);
        lv_label_set_long_mode(g_subtitle, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(g_subtitle, 336);
    } else {
        lv_obj_t * title = shelf_ui_label(parent, app->name, SHELF_FONT_TITLE_LG, SHELF_COL_ON_SURFACE);
        lv_obj_set_pos(title, 112, 56);

        g_subtitle = shelf_ui_label(parent, "后台音乐服务", SHELF_FONT_BODY,
                                    SHELF_COL_ON_SURFACE_VARIANT);
        lv_obj_set_pos(g_subtitle, 114, 98);
        lv_label_set_long_mode(g_subtitle, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(g_subtitle, 260);
    }

    int cover_x = qq ? 36 : apple ? 384 : 20;
    int cover_y = qq ? 79 : apple ? 50 : 50;
    if (app->icon[0] && access(app->icon, R_OK) == 0) {
        char src[640];
        snprintf(src, sizeof(src), "S:%s", app->icon);
        g_icon_img = lv_image_create(parent);
        lv_image_set_src(g_icon_img, src);
        lv_obj_set_pos(g_icon_img, cover_x, cover_y);
        lv_obj_clear_flag(g_icon_img, LV_OBJ_FLAG_CLICKABLE);
    }
    g_cover_box = shelf_ui_box(parent, cover_x, cover_y, 76, 76);
    lv_obj_set_style_radius(g_cover_box, SHELF_RAD_MD, 0);
    lv_obj_set_style_clip_corner(g_cover_box, true, 0);
    lv_obj_set_style_border_width(g_cover_box, 1, 0);
    lv_obj_set_style_border_color(g_cover_box, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);
    lv_obj_add_flag(g_cover_box, LV_OBJ_FLAG_HIDDEN | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_cover_box, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_cover_box, open_wps_cb, LV_EVENT_SHORT_CLICKED, NULL);

    g_cover_img = lv_image_create(g_cover_box);
    lv_obj_set_pos(g_cover_img, 0, 0);
    lv_obj_set_size(g_cover_img, 76, 76);
    lv_image_set_inner_align(g_cover_img, LV_IMAGE_ALIGN_COVER);
    lv_obj_clear_flag(g_cover_img, LV_OBJ_FLAG_CLICKABLE);

    /* Lyrics toggle button (preserves exact "歌词" / "返回" label for previews) */
    int lbtn_x = qq ? 364 : apple ? 292 : 380;
    int lbtn_y = qq ? 68 : 54;
    int lbtn_w = 80;
    g_lyrics_btn = shelf_ui_box(parent, lbtn_x, lbtn_y, lbtn_w, 44);
    lv_obj_add_flag(g_lyrics_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_lyrics_btn, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(g_lyrics_btn, &g_shelf_styles.btn_outlined, 0);
    lv_obj_add_style(g_lyrics_btn, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_event_cb(g_lyrics_btn, lyrics_toggle_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_lyrics_btn_label = shelf_ui_label(g_lyrics_btn, "歌词", SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
    lv_obj_center(g_lyrics_btn_label);

    /* 4 Category Tabs (exact labels: "歌曲", "专辑", "艺术家", "歌手") */
    static const char * const tab_text[4] = {"歌曲", "专辑", "艺术家", "歌手"};
    for (int i = 0; i < 4; i++) {
        lv_obj_t * tab = shelf_ui_box(parent, 20 + i * (TAB_W + TAB_GAP), tabs_y, TAB_W, TABS_H);
        lv_obj_add_flag(tab, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(tab, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_set_style_radius(tab, SHELF_RAD_PILL, 0);
        lv_obj_add_style(tab, &g_shelf_styles.pressed_tonal, LV_STATE_PRESSED);
        lv_obj_add_event_cb(tab, tab_clicked_cb, LV_EVENT_SHORT_CLICKED, (void *) (intptr_t) i);
        g_tabs[i] = tab;

        lv_obj_t * lbl = shelf_ui_label(tab, tab_text[i], SHELF_FONT_BODY,
                                        SHELF_COL_ON_SURFACE_VARIANT);
        lv_obj_center(lbl);
        g_tab_labels[i] = lbl;
    }
    update_tabs();

    /* Virtualized Alphabetical Library List */
    g_list = shelf_ui_scroll_col(parent, LIST_X, list_y, LIST_W_FULL, list_h);
    g_list_spacer = shelf_ui_box(g_list, 0, 0, 1, 0);
    lv_obj_clear_flag(g_list_spacer, LV_OBJ_FLAG_CLICKABLE);

    for (int i = 0; i < SEC_POOL_SIZE; i++) {
        init_sec_slot(&g_lib_secs[i], g_list, LIST_W_FULL);
    }
    for (int i = 0; i < ROW_POOL_SIZE; i++) {
        init_music_row_slot(&g_lib_rows[i], g_list, LIST_W_FULL,
                            row_clicked_cb, &g_lib_rows[i]);
    }
    lv_obj_add_event_cb(g_list, list_scroll_cb, LV_EVENT_SCROLL, NULL);

    /* Right-edge A-Z / # Pinyin Fast-Scrubber for Detailed Library */
    shelf_ui_index_bar_create(&g_lib_index_bar, parent, list_y + 2, list_h - 4,
                              lib_index_cb, NULL);
    shelf_ui_index_bar_set_visible(&g_lib_index_bar, false);

    /* Empty state */
    g_empty_box = shelf_ui_box(parent, LIST_X, list_y + 80, LIST_W_FULL, 120);
    lv_obj_clear_flag(g_empty_box, LV_OBJ_FLAG_CLICKABLE);
    g_empty_label = shelf_ui_label(g_empty_box, "等待后台音乐服务…",
                                   SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_style_text_align(g_empty_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(g_empty_label, 0, 0);
    lv_obj_set_size(g_empty_label, LIST_W_FULL, 120);

    /* Inline Porcelain Lyrics Overlay */
    g_lyrics_panel = shelf_ui_box(parent, LYRICS_X, lyrics_y, LYRICS_W, lyrics_h);
    lv_obj_add_style(g_lyrics_panel, &g_shelf_styles.card, 0);
    lv_obj_add_flag(g_lyrics_panel, LV_OBJ_FLAG_HIDDEN);

    g_lyrics_title = shelf_ui_label(g_lyrics_panel, "歌词", SHELF_FONT_BODY,
                                    SHELF_COL_ON_SURFACE_VARIANT);
    lv_label_set_long_mode(g_lyrics_title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(g_lyrics_title, 20, 14);
    lv_obj_set_size(g_lyrics_title, LYRICS_W - 40, 20);
    shelf_ui_divider(g_lyrics_panel, 20, 42, LYRICS_W - 40, false);

    int slot_step = (lyrics_h - 60) / LYRIC_SLOTS;
    if (slot_step < 38) slot_step = 38;
    for (int i = 0; i < LYRIC_SLOTS; i++) {
        lv_obj_t * lbl = shelf_ui_label(g_lyrics_panel, "", SHELF_FONT_BODY,
                                        SHELF_COL_ON_SURFACE_MUTED);
        lv_label_set_long_mode(lbl, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(lbl, 16, 52 + i * slot_step);
        lv_obj_set_size(lbl, LYRICS_W - 32, 28);
        lv_obj_add_flag(lbl, LV_OBJ_FLAG_HIDDEN);
        g_lyrics_labels[i] = lbl;
    }
    g_lyrics_msg = shelf_ui_label(g_lyrics_panel,
                                  "未找到歌词\n把同名 .lrc 文件放到歌曲目录",
                                  SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_style_text_align(g_lyrics_msg, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(g_lyrics_msg, 20, lyrics_h / 2 - 28);
    lv_obj_set_size(g_lyrics_msg, LYRICS_W - 40, 64);
    lv_obj_add_flag(g_lyrics_msg, LV_OBJ_FLAG_HIDDEN);

    /* Porcelain Docked Mini-Player Card (y=596..740, clears y=756 home strip) */
    lv_obj_t * panel = shelf_ui_card_create(parent, PLAYER_X, PLAYER_Y, PLAYER_W, PLAYER_H);

    g_now_title = shelf_ui_label(panel, "未播放", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_label_set_long_mode(g_now_title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(g_now_title, 18, 12);
    lv_obj_set_size(g_now_title, PROGRESS_W - 88, 24);
    lv_obj_add_flag(g_now_title, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_now_title, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_now_title, open_wps_cb, LV_EVENT_SHORT_CLICKED, NULL);

    shelf_ui_button(panel, PLAYER_W - 88, 8, 72, 32, SHELF_BTN_SECONDARY,
                    NULL, "展开", open_wps_cb, NULL);

    g_progress_hit = shelf_ui_box(panel, 16, 36, PROGRESS_W, 24);
    lv_obj_add_flag(g_progress_hit, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_progress_hit, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_progress_hit, progress_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);

    lv_obj_t * track = shelf_ui_box(g_progress_hit, 0, 10, PROGRESS_W, 4);
    lv_obj_clear_flag(track, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(track, lv_color_hex(SHELF_COL_SURFACE_HIGH), 0);
    lv_obj_set_style_bg_opa(track, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(track, 2, 0);

    g_progress_fill = shelf_ui_box(track, 0, 0, 0, 4);
    lv_obj_clear_flag(g_progress_fill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_progress_fill, lv_color_hex(acc), 0);
    lv_obj_set_style_bg_opa(g_progress_fill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_progress_fill, 2, 0);

    g_elapsed = shelf_ui_label(panel, "--:--", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(g_elapsed, 18, 56);

    g_total_time = shelf_ui_label(panel, "--:--", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_align(g_total_time, LV_ALIGN_TOP_RIGHT, -18, 56);

    /* Bottom transport bar: Queue(76x48) | Prev(56x56) | Play(56x56) | Next(56x56) | Mode(86x48) */
    shelf_ui_button(panel, 16, 84, 76, 48, SHELF_BTN_SECONDARY,
                    NULL, "列表", queue_open_cb, NULL);

    g_prev_hit = shelf_ui_button(panel, 118, 80, 56, 56, SHELF_BTN_ICON_TONAL,
                                 "skip_previous_fill", NULL, prev_clicked_cb, NULL);
    lv_obj_set_style_radius(g_prev_hit, 28, 0);

    g_play_hit = shelf_ui_box(panel, 192, 78, 58, 58);
    lv_obj_add_flag(g_play_hit, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_play_hit, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_bg_color(g_play_hit, lv_color_hex(acc), 0);
    lv_obj_set_style_bg_opa(g_play_hit, LV_OPA_COVER, 0);
    lv_obj_add_style(g_play_hit, &g_shelf_styles.pressed_primary, LV_STATE_PRESSED);
    lv_obj_set_style_radius(g_play_hit, 29, 0);
    lv_obj_add_event_cb(g_play_hit, play_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_play_icon = shelf_ui_icon(g_play_hit, "play_arrow_fill", 15, 15, 28, SHELF_COL_ON_PRIMARY);

    g_next_hit = shelf_ui_button(panel, 268, 80, 56, 56, SHELF_BTN_ICON_TONAL,
                                 "skip_next_fill", NULL, next_clicked_cb, NULL);
    lv_obj_set_style_radius(g_next_hit, 28, 0);

    g_mode_hit = shelf_ui_box(panel, 338, 84, 86, 48);
    lv_obj_add_flag(g_mode_hit, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_mode_hit, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(g_mode_hit, &g_shelf_styles.btn_secondary, 0);
    lv_obj_add_style(g_mode_hit, &g_shelf_styles.pressed_tonal, LV_STATE_PRESSED);
    lv_obj_add_event_cb(g_mode_hit, mode_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_mode_label = shelf_ui_label(g_mode_hit, "列表循环", SHELF_FONT_CAPTION, acc);
    lv_obj_center(g_mode_label);

    (void) classic;
    update_header_collapse();
}

/* ------------------------------------------------------------- lifecycle */

void shelf_music_ui_build(lv_obj_t * parent, const shelf_app_t * app)
{
    shelf_artist_config_load();
#ifdef HOST_PREVIEW
    g_style = g_preview_style >= 0 ? g_preview_style : shelf_music_style_get();
#else
    g_style = shelf_music_style_get();
#endif
    shelf_music_ui_reset();
    shelf_log("music UI: style %s", shelf_music_style_key(g_style));
    g_last_pos_sec = (uint64_t) -1;
    g_last_dur_sec = (uint64_t) -1;
    g_parent_page = parent;
    build_music_view(parent, app);
    build_home_page_light(parent);
    wps_build();
    queue_build();
    show_home_page();
    try_load_list();
    shelf_music_ui_update();
}

void shelf_music_ui_reset(void)
{
    shelf_audio_free_list(g_tracks, g_track_count);
    g_tracks = NULL;
    g_track_count = 0;

    g_title_big = NULL;
    g_title_small = NULL;
    g_list = NULL;
    g_list_spacer = NULL;
    g_empty_box = NULL;
    g_empty_label = NULL;
    g_subtitle = NULL;
    g_now_title = NULL;
    g_elapsed = NULL;
    g_total_time = NULL;
    g_progress_hit = NULL;
    g_progress_fill = NULL;
    g_mode_hit = NULL;
    g_mode_label = NULL;
    g_play_hit = NULL;
    g_play_icon = NULL;
    g_prev_hit = NULL;
    g_next_hit = NULL;
    g_icon_img = NULL;
    g_cover_box = NULL;
    g_cover_img = NULL;

    free_cover_buffers();

    for (int i = 0; i < 4; i++) {
        g_tabs[i] = NULL;
        g_tab_labels[i] = NULL;
    }
    g_lyrics_btn = NULL;
    g_lyrics_btn_label = NULL;
    g_lyrics_panel = NULL;
    g_lyrics_title = NULL;
    g_lyrics_msg = NULL;
    for (int i = 0; i < LYRIC_SLOTS; i++) g_lyrics_labels[i] = NULL;

    memset(g_lib_rows, 0, sizeof(g_lib_rows));
    memset(g_lib_secs, 0, sizeof(g_lib_secs));
    memset(&g_lib_index_bar, 0, sizeof(g_lib_index_bar));
    g_lib_has_index = false;
    g_lib_last_sy = -1;
    g_lib_mask = 0;

    g_list_state = 0;
    g_highlight = -1;
    g_last_state = -1;
    g_last_prog_w = -1;
    g_last_mode[0] = '\0';
    g_duration_ms = 0;
    g_last_pos_sec = (uint64_t) -1;
    g_last_dur_sec = (uint64_t) -1;
    g_last_title[0] = '\0';
    g_last_subtitle[0] = '\0';
    g_last_empty[0] = '\0';
    g_last_lyrics_title[0] = '\0';
    g_cover_track[0] = '\0';
    g_cover_valid = false;
    g_cover_pixels_mode = false;
    g_cover_path_src[0] = '\0';
    g_parent_page = NULL;
    g_list_page = NULL;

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
    g_home_title_cache[0] = '\0';
    g_home_page = NULL;
    g_home_scroll = NULL;
    g_home_appbar = NULL;
    g_home_hero = NULL;
    g_home_hero_img = NULL;
    g_home_hero_badge_dot = NULL;
    g_home_hero_badge_lbl = NULL;
    g_home_hero_title = NULL;
    g_home_hero_artist = NULL;
    g_home_hero_play_icon = NULL;
    g_home_hero_progress = NULL;
    g_home_thumb = NULL;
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

    g_wps_root = NULL;
    g_wps_cover = NULL;
    g_wps_cover_img = NULL;
    g_wps_cover_art = NULL;
    g_wps_cover_art_label = NULL;
    g_wps_format_pill = NULL;
    g_wps_format_lbl = NULL;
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
    g_wps_dragging = false;
    g_wps_drag_dy = 0;
    wps_reset_caches();

    g_queue_sheet = NULL;
    g_queue_card = NULL;
    g_queue_list = NULL;
    g_queue_spacer = NULL;
    g_queue_empty = NULL;
    g_queue_count_label = NULL;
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

    unlink_embed_cover();
    g_view = VIEW_SONGS;
    g_drill = 0;
    g_filter_album[0] = '\0';
    g_filter_artist[0] = '\0';
    clear_view_data();
    lyrics_clear_loaded();
    g_lyrics_open = false;
    g_lyrics_force = true;
}

void shelf_music_ui_update(void)
{
    if (!g_list) return;

    try_load_list();

    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    bool have = shelf_audio_read_state(&st);

    if (!have) {
        g_duration_ms = 0;
        update_cover(NULL);
        home_update_hero(NULL, false);
        set_label_if_changed(g_subtitle, g_last_subtitle, sizeof(g_last_subtitle),
                             "后台音乐服务未运行");
        set_empty_label("等待后台音乐服务…");
        return;
    }

    char sub[256];
    if (st.scanning) {
        snprintf(sub, sizeof(sub), "正在扫描曲库…");
    } else if (st.total > 0) {
        if (g_drill == 1) {
            if (g_view == VIEW_ALBUMS)
                snprintf(sub, sizeof(sub), "专辑 · %s", g_filter_album);
            else if (g_view == VIEW_ARTISTS)
                snprintf(sub, sizeof(sub), "艺术家 · %s", g_filter_artist);
            else
                snprintf(sub, sizeof(sub), "歌手 · %s", g_filter_artist);
        } else if (g_view == VIEW_ALBUMS) {
            snprintf(sub, sizeof(sub), "%d 张专辑 · 点选查看", g_group_count);
        } else if (g_view == VIEW_ARTISTS) {
            snprintf(sub, sizeof(sub), "%d 位艺术家 · 点选查看", g_group_count);
        } else if (g_view == VIEW_SINGERS) {
            snprintf(sub, sizeof(sub), "%d 位歌手 · 点选查看", g_group_count);
        } else {
            snprintf(sub, sizeof(sub), "%d 首曲目 · 后台音乐服务", st.total);
        }
    } else {
        snprintf(sub, sizeof(sub), "没有找到音乐");
    }
    set_label_if_changed(g_subtitle, g_last_subtitle, sizeof(g_last_subtitle), sub);

    g_duration_ms = st.duration_ms;
    if (st.mode[0] && strcmp(st.mode, g_last_mode) != 0) {
        snprintf(g_last_mode, sizeof(g_last_mode), "%s", st.mode);
        if (g_mode_label) lv_label_set_text(g_mode_label, mode_label(st.mode));
    }

    if (g_list_state == 3 && g_track_count > 0) {
        set_empty_label("");
    } else if (st.scanning) {
        set_empty_label("正在扫描曲库…\n\n首次扫描会读取标签，请稍候");
    } else if (g_list_state == 2) {
        set_empty_label("没有找到音乐\n\n把音乐放进卡根 Music\n或 .Firmware/shelf/music/");
    } else if (st.total > 0) {
        set_empty_label("正在载入曲库…");
    } else {
        set_empty_label("等待曲库…");
    }

    char now[256];
    if (st.state == SHELF_AUDIO_STOPPED) {
        if (st.error[0]) snprintf(now, sizeof(now), "%s", st.error);
        else snprintf(now, sizeof(now), "未播放");
    } else if (st.title[0]) {
        snprintf(now, sizeof(now), "%s", st.title);
    } else {
        snprintf(now, sizeof(now), "未知曲目");
    }
    if (strcmp(now, g_last_title) != 0) {
        snprintf(g_last_title, sizeof(g_last_title), "%s", now);
        lv_label_set_text(g_now_title, now);
    }

    int prog_w = 0;
    if (st.state != SHELF_AUDIO_STOPPED && st.duration_ms > 0) {
        uint64_t pos = st.position_ms;
        if (pos > st.duration_ms) pos = st.duration_ms;
        prog_w = (int) ((uint64_t) PROGRESS_W * pos / st.duration_ms);
    }
    if (prog_w != g_last_prog_w) {
        g_last_prog_w = prog_w;
        lv_obj_set_width(g_progress_fill, prog_w);
    }

    uint64_t pos_sec = (st.duration_ms > 0 && st.state != SHELF_AUDIO_STOPPED)
                       ? st.position_ms / 1000 : (uint64_t) -1;
    uint64_t dur_sec = (st.duration_ms > 0 && st.state != SHELF_AUDIO_STOPPED)
                       ? st.duration_ms / 1000 : (uint64_t) -1;
    if (pos_sec != g_last_pos_sec) {
        g_last_pos_sec = pos_sec;
        if (pos_sec == (uint64_t) -1) {
            lv_label_set_text(g_elapsed, "--:--");
        } else {
            char buf[32];
            shelf_audio_format_time(st.position_ms, buf, sizeof(buf));
            lv_label_set_text(g_elapsed, buf);
        }
    }
    if (dur_sec != g_last_dur_sec) {
        g_last_dur_sec = dur_sec;
        if (dur_sec == (uint64_t) -1) {
            lv_label_set_text(g_total_time, "--:--");
        } else {
            char buf[32];
            shelf_audio_format_time(st.duration_ms, buf, sizeof(buf));
            lv_label_set_text(g_total_time, buf);
        }
    }

    if (st.state != g_last_state) {
        g_last_state = st.state;
        if (g_play_icon)
            shelf_icon_set(g_play_icon,
                           st.state == SHELF_AUDIO_PLAYING ? "pause_fill" : "play_arrow_fill");
    }

    const char * cur_path = NULL;
    if (st.state != SHELF_AUDIO_STOPPED && st.track >= 0 &&
        st.track < g_track_count && g_tracks)
        cur_path = g_tracks[st.track].path;
    if (cur_path) lyrics_load_for(cur_path, st.title);
    update_cover(cur_path);
    if (g_lyrics_open) lyrics_render(&st, cur_path != NULL);
    home_update_hero(&st, cur_path != NULL);
    if (g_wps_open) wps_update(&st, cur_path != NULL);
    if (g_queue_sheet_open) {
        if (st.queue != g_queue_last_count || st.qpos != g_queue_last_qpos ||
            st.track != g_queue_last_track || st.state != g_queue_last_state)
            queue_refresh();
    }

    int want_highlight = (st.state == SHELF_AUDIO_STOPPED) ? -1 : st.track;
    if (want_highlight >= g_track_count) want_highlight = -1;
    if (want_highlight != g_highlight) {
        g_highlight = want_highlight;
        update_visible_rows(true);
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
    if (!g_list) return;
    lv_obj_scroll_to_y(g_list, y, LV_ANIM_OFF);
    update_visible_rows(true);
    update_header_collapse();
    shelf_log("music UI: preview scroll y=%d", (int) lv_obj_get_scroll_y(g_list));
}

void shelf_music_ui_preview_style(int style)
{
    g_preview_style = style;
}

void shelf_music_ui_preview_list(void)
{
    show_list_page();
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
