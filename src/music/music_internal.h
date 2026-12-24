#ifndef MUSIC_INTERNAL_H
#define MUSIC_INTERNAL_H

#include "shelf_theme.h"
#include "shelf_ui_kit.h"
#include "shelf_services.h"
#include "shelf_cover.h"
#include "shelf_storage.h"
#include "shelf_music_ui.h"
#include "shelf_app_api.h"
#include "shelf_audio.h"
#include "shelf_audioc.h"
#include "shelf_bt.h"
#include "shelf_power.h"
#include "shelf_icon.h"
#include "shelf_artist.h"
#include "shelf_lyrics.h"
#include "shelf_music_style.h"
#include "shelf_wps.h"

#include <stdbool.h>
#include <stdint.h>

/* ----------------------------------------------------------- layout & pool constants */

#define MUSIC_ROW_POOL_SIZE       10
#define MUSIC_SEC_POOL_SIZE       6
#define MUSIC_ARTIST_POOL_SIZE    10   /* 5 rows x 2 cols virtualized card grid */
#define MUSIC_ROW_H               64
#define MUSIC_ROW_STEP            72
#define MUSIC_SEC_H               30

#define MUSIC_LIST_X              SHELF_MARGIN_X
#define MUSIC_LIST_W_FULL         SHELF_CONTENT_W
#define MUSIC_LIST_W_INDEX        420  /* Leaves 40px right gutter for x=444..480 A-Z strip */

#define MUSIC_ARTIST_CARD_W       198
#define MUSIC_ARTIST_CARD_H       236
#define MUSIC_ARTIST_COL_STEP     210  /* x=20 & x=230 screen (0 & 210 in list), 12px gutter */
#define MUSIC_ARTIST_ROW_STEP     248  /* 236 + 12px vertical gutter */

#define MUSIC_DETAIL_ALBUM_MAX    24
#define MUSIC_DETAIL_ALBUM_W      144
#define MUSIC_DETAIL_ALBUM_H      184
#define MUSIC_DETAIL_ALBUM_STEP   156  /* 144 + 12px gap */
#define MUSIC_DETAIL_GALLERY_H    254  /* "专辑" header + 190px hscroll + "曲目" header */

#define MUSIC_BROWSE_LIST_Y       82   /* Fixed viewport; never resized during scroll */
#define MUSIC_BROWSE_TOP_PAD      106  /* Entry 0 at screen y = 82 + 106 = 188 when sy = 0 */
#define MUSIC_BROWSE_H_FULL       582  /* y=82..664 clears bottom nav y=674 */
#define MUSIC_BROWSE_H_MINI       520  /* y=82..602 clears mini-player y=610 */

#define MUSIC_HOME_HERO_X         20
#define MUSIC_HOME_HERO_Y         118
#define MUSIC_HOME_HERO_W         440
#define MUSIC_HOME_HERO_H         188
#define MUSIC_HOME_HERO_ART_SZ    112
#define MUSIC_HOME_HERO_PROG_W    208
#define MUSIC_HOME_SCROLL_H       712  /* Clipped at bottom-nav pill midline (674+38) */

#define MUSIC_MINI_BAR_X          16
#define MUSIC_MINI_BAR_Y          610
#define MUSIC_MINI_BAR_W          448
#define MUSIC_MINI_BAR_H          58
#define MUSIC_MINI_ART_SZ         40
#define MUSIC_MINI_PROG_W         412

#define MUSIC_WPS_PROG_W          416
#define MUSIC_LYRIC_SLOTS         7
#define MUSIC_LYRIC_CENTER        3

#define MUSIC_HOME_ITEMS          8
#define MUSIC_QUEUE_POOL_SIZE     10
#define MUSIC_QUEUE_ROW_H         60
#define MUSIC_QUEUE_ROW_STEP      68
#define MUSIC_QUEUE_MAX_ITEMS     2048

/* Bounded 12-slot 128x128 RGB565 LRU Cover Cache: 12 * 128 * 128 * 2 = 384 KB */
#define MUSIC_LRU_SLOTS           12
#define MUSIC_LRU_SIDE            128

enum {
    MUSIC_NAV_MUSIC   = 0,
    MUSIC_NAV_ARTISTS = 1,
    MUSIC_NAV_LIBRARY = 2,
    MUSIC_NAV_FOLDERS = 3,
    MUSIC_NAV_COUNT   = 4,
};

enum {
    MUSIC_DRILL_NONE   = 0,
    MUSIC_DRILL_ARTIST = 1,
    MUSIC_DRILL_ALBUM  = 2,
    MUSIC_DRILL_FOLDER = 3,
};

/* ----------------------------------------------------------- shared data types */

typedef struct {
    char name[SHELF_ARTIST_NAME_MAX];
    int  count;        /* total tracks */
    int  album_count;  /* distinct albums */
    int  cover_track;  /* representative track index for 128x128 LRU cover */
    char initial;      /* A..Z or # */
} music_artist_group_t;

typedef struct {
    char name[192];
    char artist[192];
    int  year;
    int  track_count;
    int  cover_track;
} music_album_group_t;

typedef struct {
    int  y;       /* top Y inside scroll container (includes MUSIC_BROWSE_TOP_PAD) */
    int  id;      /* >=0 item index (track, folder, or left artist), -1 for section header */
    int  id2;     /* >=0 right artist index for 2-col grid, else -1 */
    char letter;  /* 'A'..'Z' or '#' */
} music_vlist_entry_t;

typedef struct {
    lv_obj_t * row;
    lv_obj_t * eq_icon;
    lv_obj_t * title;
    lv_obj_t * sub;
    lv_obj_t * right;
    lv_obj_t * chevron;
    int        bound_id;
    int        bound_entry;
} music_row_slot_t;

typedef struct {
    lv_obj_t * box;
    lv_obj_t * lbl;
    lv_obj_t * line;
} music_sec_slot_t;

typedef struct {
    lv_obj_t * card;
    lv_obj_t * vinyl_peek;
    lv_obj_t * vinyl_hub;
    lv_obj_t * cover_box;
    lv_obj_t * cover_img;
    lv_obj_t * glyph;
    lv_obj_t * eq_badge;
    lv_obj_t * eq_icon;
    lv_obj_t * name_lbl;
    lv_obj_t * play_dot;
    lv_obj_t * sub_lbl;
    lv_obj_t * meta_lbl;
    int        bound_id;
    int        bound_entry;
    bool       bound_playing;
    char       bound_album[128];
} music_artist_slot_t;

typedef struct {
    lv_obj_t *          wrap;
    lv_obj_t *          row;
    lv_obj_t *          eq_icon;
    lv_obj_t *          num;
    lv_obj_t *          title;
    lv_obj_t *          artist;
    lv_obj_t *          rm_btn;
    shelf_swipe_deck_t  swipe;
    int                 bound_qpos;
} music_queue_slot_t;

typedef struct {
    lv_obj_t * root;
    lv_obj_t * outer_ring;
    lv_obj_t * mid_ring;
    lv_obj_t * inner_disc;
    lv_obj_t * note_icon;
    lv_obj_t * glyph;
} music_vinyl_art_t;

/* ----------------------------------------------------------- unified music_ctx_t */

typedef struct {
    lv_obj_t *            parent_page;

    /* Library & playback state */
    shelf_audio_track_t * tracks;
    int                   track_count;
    int                   list_state; /* 0 unknown, 1 missing, 2 empty, 3 loaded */
    int                   loaded_total;
    bool                  was_scanning;
    int                   highlight;
    int                   last_state;
    char                  last_mode[16];
    uint64_t              duration_ms;

    music_artist_group_t * artist_groups;
    int                    artist_group_count;

    /* Active track single-decode cover buffers (320 -> 112 & 40 RAM downsample) */
    char                  cover_track[800];
    bool                  cover_valid;
    uint16_t *            cover_pixels;       /* 320x320 WPS */
    lv_image_dsc_t        cover_dsc;
    uint16_t *            hero_cover_pixels;  /* 112x112 Hero */
    lv_image_dsc_t        hero_cover_dsc;
    uint16_t *            mini_cover_pixels;  /* 40x40 Mini-Player */
    lv_image_dsc_t        mini_cover_dsc;

    /* Lyrics state */
    char                  lyrics_track_key[800];
    shelf_lyrics_t        lyrics;

    /* Shared drag-scrubber state (Hero + WPS) */
    bool                  scrub_active;
    bool                  scrub_is_wps;
    uint64_t              scrub_ms;

    /* Home page */
    lv_obj_t *            home_page;
    lv_obj_t *            home_scroll;
    lv_obj_t *            home_title;
    lv_obj_t *            home_apron;
    lv_obj_t *            home_appbar;
    lv_obj_t *            home_hero;
    lv_obj_t *            home_hero_cover;
    lv_obj_t *            home_hero_img;
    lv_obj_t *            home_hero_pill;
    music_vinyl_art_t     home_hero_vinyl;
    lv_obj_t *            home_hero_badge_dot;
    lv_obj_t *            home_hero_badge_lbl;
    lv_obj_t *            home_hero_title;
    lv_obj_t *            home_hero_artist;
    lv_obj_t *            home_hero_play_btn;
    lv_obj_t *            home_hero_play_icon;
    lv_obj_t *            home_hero_track;
    lv_obj_t *            home_hero_progress;
    lv_obj_t *            home_hero_thumb;
    lv_obj_t *            home_hero_time;
    lv_obj_t *            home_like;
    lv_obj_t *            home_shuffle;
    lv_obj_t *            home_bar_back_btn;
    lv_obj_t *            home_bar_title;
    lv_obj_t *            home_bar_play_btn;
    lv_obj_t *            home_bar_play;
    lv_obj_t *            artist_heading;
    lv_obj_t *            album_heading;
    lv_obj_t *            home_artists_row;
    lv_obj_t *            home_albums_row;
    shelf_swipe_deck_t    hero_deck;
    shelf_drag_bubble_t   hero_loupe;
    shelf_bottom_nav_t    bottom_nav;
    bool                  home_appbar_shown;
    int                   home_current;
    int                   home_playing;
    int                   home_last_shuffled;
    int                   home_last_prog_w;
    uint64_t              home_last_time_sec;
    char                  home_title_cache[256];
    char                  home_hero_cover_key[832];

    /* Home horizontal card caches */
    char                  home_album_names[MUSIC_HOME_ITEMS][192];
    char                  home_album_artists[MUSIC_HOME_ITEMS][192];
    char                  home_artist_names[MUSIC_HOME_ITEMS][SHELF_ARTIST_NAME_MAX];
    int                   home_album_count;
    int                   home_artist_count;
    char                  recent[MUSIC_HOME_ITEMS][SHELF_AUDIO_PATH_LEN];
    int                   artist_tracks[MUSIC_HOME_ITEMS];
    int                   album_tracks[MUSIC_HOME_ITEMS];
    bool                  home_album_is_recent[MUSIC_HOME_ITEMS];
    bool                  showing_recent;

    /* Live Rescan progress pill */
    lv_obj_t *            scan_pill;
    lv_obj_t *            scan_pill_icon;
    lv_obj_t *            scan_pill_lbl;
    int                   scan_last_found;
    bool                  scan_pill_shown;

    /* Floating Mini-Player */
    lv_obj_t *            mini_bar;
    lv_obj_t *            mini_cover_box;
    lv_obj_t *            mini_cover_img;
    lv_obj_t *            mini_note_icon;
    lv_obj_t *            mini_title;
    lv_obj_t *            mini_artist;
    lv_obj_t *            mini_play_btn;
    lv_obj_t *            mini_play_icon;
    lv_obj_t *            mini_prog_track;
    lv_obj_t *            mini_prog_fill;
    shelf_swipe_deck_t    mini_deck;
    bool                  mini_visible;
    int                   mini_last_track;
    int                   mini_last_playing;
    int                   mini_last_pw;
    char                  mini_title_cache[256];
    char                  mini_cover_key[832];

    /* Browse page (2-Col Artists + Artist Detail Albums + Library + Folders) */
    struct {
        int                        tab;
        int                        drill_mode;
        char                       filter_folder[SHELF_AUDIO_PATH_LEN];
        char                       filter_artist[192];
        char                       filter_album[192];
        char                       selected_album[192]; /* Artist Detail album toggle */
        int                        saved_parent_sy;
        int                        count;
        int *                      matches;
        music_vlist_entry_t *      entries;
        int                        entry_count;
        int                        letter_y[27];
        uint32_t                   mask;
        bool                       has_index;
        bool                       grid_mode; /* true on top-level Artists 2-col grid */
        int                        last_sy;
        int                        last_idx_y;
        int                        last_idx_h;
        int                        collapse_progress;

        music_album_group_t        detail_albums[MUSIC_DETAIL_ALBUM_MAX];
        int                        detail_album_count;
        char                       detail_gallery_artist[192];
        lv_obj_t *                 detail_gallery;
        lv_obj_t *                 detail_album_row;
        lv_obj_t *                 detail_tracks_hdr;
        lv_obj_t *                 detail_album_cards[MUSIC_DETAIL_ALBUM_MAX];
        lv_obj_t *                 detail_album_eq[MUSIC_DETAIL_ALBUM_MAX];

        lv_obj_t *                 page;
        lv_obj_t *                 hdr_wrap;
        lv_obj_t *                 top_hdr;
        lv_obj_t *                 title;
        lv_obj_t *                 subtitle;
        lv_obj_t *                 rescan_btn;
        lv_obj_t *                 drill_hdr;
        lv_obj_t *                 drill_back_btn;
        lv_obj_t *                 drill_title;
        lv_obj_t *                 drill_count;
        lv_obj_t *                 drill_play_btn;
        lv_obj_t *                 search;
        lv_obj_t *                 search_wrap;
        lv_obj_t *                 list;
        lv_obj_t *                 spacer;
        lv_obj_t *                 empty;
        music_row_slot_t           rows[MUSIC_ROW_POOL_SIZE];
        music_sec_slot_t           secs[MUSIC_SEC_POOL_SIZE];
        music_artist_slot_t        artist_cards[MUSIC_ARTIST_POOL_SIZE];
        shelf_index_bar_t          index_bar;
        shelf_collapsible_header_t collapsible;
    } browse;

    /* Full-screen Warm Obsidian WPS */
    lv_obj_t *            wps_scrim;
    lv_obj_t *            wps_root;
    lv_obj_t *            wps_cover;
    lv_obj_t *            wps_cover_img;
    music_vinyl_art_t     wps_vinyl;
    lv_obj_t *            wps_like_badge;
    lv_obj_t *            wps_like_badge_icon;
    lv_obj_t *            wps_format_pill;
    lv_obj_t *            wps_format_dot;
    lv_obj_t *            wps_format_lbl;
    lv_obj_t *            wps_sleep_btn;
    lv_obj_t *            wps_sleep_icon;
    lv_obj_t *            wps_sleep_pill;
    lv_obj_t *            wps_sleep_pill_icon;
    lv_obj_t *            wps_sleep_pill_lbl;
    lv_obj_t *            wps_title;
    lv_obj_t *            wps_artist;
    lv_obj_t *            wps_lyrics_panel;
    lv_obj_t *            wps_lyrics_labels[MUSIC_LYRIC_SLOTS];
    lv_obj_t *            wps_lyrics_msg;
    lv_obj_t *            wps_play_icon;
    lv_obj_t *            wps_mode_icon;
    lv_obj_t *            wps_lyrics_icon;
    lv_obj_t *            wps_progress_track;
    lv_obj_t *            wps_progress_fill;
    lv_obj_t *            wps_progress_knob;
    lv_obj_t *            wps_elapsed;
    lv_obj_t *            wps_total;
    lv_obj_t *            wps_back_btn;
    lv_obj_t *            wps_queue_btn;
    shelf_swipe_deck_t    wps_deck;
    shelf_drag_bubble_t   wps_loupe;
    lv_timer_t *          wps_tap_timer;
    lv_timer_t *          wps_like_timer;
    bool                  wps_open;
    bool                  wps_lyrics_mode;
    bool                  wps_marquee_on;
    int                   wps_layout;
    char                  wps_last_title[256];
    char                  wps_last_artist[256];
    char                  wps_last_badge[96];
    int                   wps_last_hires;
    char                  wps_last_cover_key[832];
    int                   wps_last_pw;
    uint64_t              wps_last_pos_sec;
    uint64_t              wps_last_dur_sec;
    int                   wps_last_playing;
    char                  wps_last_mode[16];
    int                   wps_last_lyr_active;
    int                   wps_last_lyr_count;
    int                   wps_last_lyr_stopped;
    char                  wps_last_sleep[48];
    int                   wps_last_sleep_on;

    /* Virtualized Queue Bottom Sheet */
    lv_obj_t *            queue_sheet;
    lv_obj_t *            queue_card;
    lv_obj_t *            queue_hdr;
    lv_obj_t *            queue_list;
    lv_obj_t *            queue_spacer;
    lv_obj_t *            queue_empty;
    lv_obj_t *            queue_count_label;
    lv_obj_t *            queue_clear_btn;
    lv_obj_t *            queue_confirm;
    music_queue_slot_t    queue_pool[MUSIC_QUEUE_POOL_SIZE];
    int *                 queue_items;
    int                   queue_count;
    int                   queue_first;
    bool                  queue_sheet_open;
    int                   queue_last_count;
    int                   queue_last_qpos;
    int                   queue_last_state;
    int                   queue_last_track;

    /* Transient sheets & modals */
    lv_obj_t *            sleep_sheet;
    lv_obj_t *            sleep_chips[6];
    shelf_switch_t        sleep_shutdown_sw;
    bool                  sleep_shutdown_pref;
    lv_obj_t *            signal_sheet;
    lv_obj_t *            track_sheet;
    int                   track_sheet_idx;
    lv_obj_t *            track_detail_modal;

#ifdef HOST_PREVIEW
    int                   preview_style;
#endif
} music_ctx_t;

extern music_ctx_t g_music;

/* ----------------------------------------------------------- coordinator helpers (shelf_music_ui.c) */

const char * music_track_artist_name(const shelf_audio_track_t * t);
const char * music_track_album_name(const shelf_audio_track_t * t);
const char * music_track_album_artist(const shelf_audio_track_t * t);
int          music_track_split_artists(const shelf_audio_track_t * t,
                                       char out[][SHELF_ARTIST_NAME_MAX]);
bool         music_track_matches_artist(const shelf_audio_track_t * t, const char * name);
void         music_primary_artist_name(int id, char * out);
int          music_alpha_name_cmp(const char * a, const char * b);
void         music_build_artist_groups(void);
void         music_set_font(lv_obj_t * label, lv_font_t * font);
uint32_t     music_dark_accent(void);

/* Shared transport & swipe-deck callbacks */
void         music_play_clicked_cb(lv_event_t * e);
void         music_prev_clicked_cb(lv_event_t * e);
void         music_next_clicked_cb(lv_event_t * e);
void         music_mode_clicked_cb(lv_event_t * e);
void         music_bind_scrubber(lv_obj_t * hit, bool is_wps);
void         music_track_deck_peek_cb(shelf_swipe_deck_t * deck, int dir,
                                      shelf_swipe_peek_t * out, void * ud);
void         music_track_deck_commit_cb(shelf_swipe_deck_t * deck, int dir, void * ud);

/* ----------------------------------------------------------- music_cover.c */

uint32_t     music_ceramic_color(const char * name, int salt);
void         music_vinyl_create(music_vinyl_art_t * v, lv_obj_t * parent, int size);
void         music_vinyl_layout(music_vinyl_art_t * v, int w, int h);
void         music_vinyl_set_theme(music_vinyl_art_t * v, bool have_track, const char * title);

void         music_cover_update(const char * track_path);
void         music_cover_free_active(void);

/* Shared bounded 12-slot 128x128 RGB565 LRU Cover Cache (<= 384 KB) */
void         music_cover_lru_request(lv_obj_t * img, lv_obj_t * fallback, int track_idx);
void         music_cover_lru_detach(lv_obj_t * img);
void         music_cover_lru_cancel_pending(void);
void         music_cover_lru_clear(void);

/* ----------------------------------------------------------- music_home.c */

void         music_home_build(lv_obj_t * parent);
void         music_home_build_rows(void);
void         music_home_update_hero(const shelf_audio_state_t * st, bool have_track);
void         music_home_sync_cover(void);
void         music_home_apply_theme(void);
void         music_home_nav_scroll_top(void);
bool         music_artist_favorite(const char * artist, bool toggle);
void         music_home_sync_like_icon(bool liked);
void         music_mini_update(const shelf_audio_state_t * st, bool have_track);
void         music_mini_sync_cover(void);
void         music_mini_apply_theme(void);
void         music_home_optimistic_meta(const char * title, const char * artist);
void         music_mini_optimistic_meta(const char * title, const char * artist);

/* ----------------------------------------------------------- music_browse.c */

void         music_browse_build(lv_obj_t * parent);
void         music_browse_filter(void);
void         music_browse_render(bool force);
void         music_browse_select(int tab);
void         music_browse_open_artist(const char * artist_name);
void         music_browse_open_album(const char * album_name, const char * album_artist);
void         music_browse_update_layout_for_mini(void);
void         music_browse_apply_theme(void);
bool         music_browse_is_drilled(void);
void         music_browse_pop_drill(void);

/* ----------------------------------------------------------- music_wps.c */

void         music_wps_build(void);
void         music_wps_open(void);
void         music_wps_close(void);
void         music_wps_update(const shelf_audio_state_t * st, bool have_track);
void         music_wps_sync_cover(void);
void         music_wps_sync_marquee(void);
void         music_wps_set_lyrics_mode(bool lyrics, bool animate);
void         music_wps_apply_theme(void);
void         music_wps_reset_runtime(void);
void         music_wps_optimistic_meta(const char * title, const char * artist);
void         music_lyrics_load_for(const char * track_path, const char * title);
void         music_lyrics_clear(void);
void         music_sleep_sheet_close(void);
void         music_signal_sheet_close(void);

/* ----------------------------------------------------------- music_queue.c */

void         music_queue_build(void);
void         music_queue_open(void);
void         music_queue_close(void);
void         music_queue_refresh(void);
void         music_queue_apply_theme(void);
void         music_queue_open_cb(lv_event_t * e);
void         music_track_sheet_open(int lib_idx);
void         music_track_sheet_close(void);
void         music_track_detail_close(void);

#endif /* MUSIC_INTERNAL_H */
