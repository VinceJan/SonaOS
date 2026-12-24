#define _GNU_SOURCE
#include "music/music_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static const char * const k_nav_names[MUSIC_NAV_COUNT] = {
    "音乐", "艺人", "曲库", "文件夹"
};

/* ----------------------------------------------------------- folder & sort helpers */

static size_t folder_len(int id)
{
    const char * path = g_music.tracks[id].path;
    const char * slash = strrchr(path, '/');
    return slash ? (size_t) (slash - path) : 0;
}

static int folder_cmp(const void * a, const void * b)
{
    int i = *(const int *) a;
    int j = *(const int *) b;
    size_t x = folder_len(i);
    size_t y = folder_len(j);
    int cmp = memcmp(g_music.tracks[i].path, g_music.tracks[j].path, x < y ? x : y);
    return cmp ? cmp : (int) x - (int) y;
}

static void folder_path(int id, char path[SHELF_AUDIO_PATH_LEN])
{
    size_t n = folder_len(id);
    if (!n) {
        strcpy(path, "/");
        return;
    }
    memcpy(path, g_music.tracks[id].path, n);
    path[n] = '\0';
}

static int track_idx_alpha_cmp(const void * a, const void * b)
{
    int ia = *(const int *) a;
    int ib = *(const int *) b;
    if (!g_music.tracks || ia < 0 || ib < 0 ||
        ia >= g_music.track_count || ib >= g_music.track_count)
        return ia - ib;
    int c = music_alpha_name_cmp(g_music.tracks[ia].title, g_music.tracks[ib].title);
    if (c) return c;
    return ia - ib;
}

static int track_idx_album_order_cmp(const void * a, const void * b)
{
    int ia = *(const int *) a;
    int ib = *(const int *) b;
    if (!g_music.tracks || ia < 0 || ib < 0 ||
        ia >= g_music.track_count || ib >= g_music.track_count)
        return ia - ib;
    const shelf_audio_track_t * ta = &g_music.tracks[ia];
    const shelf_audio_track_t * tb = &g_music.tracks[ib];
    if (ta->disc != tb->disc) return ta->disc - tb->disc;
    if (ta->track != tb->track) return ta->track - tb->track;
    return music_alpha_name_cmp(ta->title, tb->title);
}

static int album_group_cmp(const void * a, const void * b)
{
    const music_album_group_t * x = (const music_album_group_t *) a;
    const music_album_group_t * y = (const music_album_group_t *) b;
    if (x->year != y->year) {
        if (x->year == 0) return 1;
        if (y->year == 0) return -1;
        return y->year - x->year; /* newest first */
    }
    return music_alpha_name_cmp(x->name, y->name);
}

static bool browse_groups(void)
{
    return (g_music.browse.tab == MUSIC_NAV_ARTISTS &&
            g_music.browse.drill_mode == MUSIC_DRILL_NONE) ||
           (g_music.browse.tab == MUSIC_NAV_FOLDERS &&
            g_music.browse.drill_mode == MUSIC_DRILL_NONE);
}

bool music_browse_is_drilled(void)
{
    return g_music.browse.drill_mode != MUSIC_DRILL_NONE;
}

/* ----------------------------------------------------------- vlist helpers */

static int vlist_find_first(const music_vlist_entry_t * entries, int count, int scroll_y,
                            int step_pad)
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
    while (ans > 0 && entries[ans - 1].y + step_pad > scroll_y) ans--;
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

/* Builds entries for either 1-column rows or 2-column artist card grid. */
static int build_vlist_entries(const int * ids, int count, bool is_artist_grid,
                               bool with_headers, int y_start,
                               music_vlist_entry_t ** out_entries,
                               int letter_y[27], uint32_t * out_mask,
                               int * out_total_h)
{
    for (int i = 0; i < 27; i++) letter_y[i] = -1;
    *out_mask = 0;
    *out_total_h = y_start;
    free(*out_entries);
    *out_entries = NULL;
    if (count <= 0) return 0;

    int cap = count + (with_headers ? 27 : 0);
    music_vlist_entry_t * arr = (music_vlist_entry_t *) malloc((size_t) cap * sizeof(*arr));
    if (!arr) return 0;

    int n = 0;
    int y = y_start;
    char cur_letter = 0;

    if (is_artist_grid) {
        int i = 0;
        while (i < count) {
            int id1 = ids[i];
            const char * name1 = (g_music.artist_groups && id1 >= 0 &&
                                  id1 < g_music.artist_group_count)
                                 ? g_music.artist_groups[id1].name : "";
            char letter = shelf_pinyin_initial(name1);
            int slot = shelf_index_slot_for_char(letter);

            if (with_headers && letter != cur_letter) {
                cur_letter = letter;
                if (n > 0) y += 6;
                if (letter_y[slot] < 0) letter_y[slot] = (y <= y_start) ? 0 : (y - 10);
                *out_mask |= (1u << slot);
                arr[n].y = y;
                arr[n].id = -1;
                arr[n].id2 = -1;
                arr[n].letter = letter;
                n++;
                y += MUSIC_SEC_H + 4;
            } else if (!with_headers) {
                if (letter_y[slot] < 0) letter_y[slot] = (y <= y_start) ? 0 : (y - 10);
                *out_mask |= (1u << slot);
            }

            int id2 = -1;
            if (i + 1 < count) {
                int cand = ids[i + 1];
                const char * name2 = (g_music.artist_groups && cand >= 0 &&
                                      cand < g_music.artist_group_count)
                                     ? g_music.artist_groups[cand].name : "";
                char letter2 = shelf_pinyin_initial(name2);
                if (!with_headers || letter2 == letter) {
                    id2 = cand;
                    i++;
                }
            }

            arr[n].y = y;
            arr[n].id = id1;
            arr[n].id2 = id2;
            arr[n].letter = letter;
            n++;
            y += MUSIC_ARTIST_ROW_STEP;
            i++;
        }
    } else {
        for (int i = 0; i < count; i++) {
            int id = ids ? ids[i] : i;
            const char * name = "";
            if (g_music.tracks && id >= 0 && id < g_music.track_count)
                name = g_music.tracks[id].title;
            char letter = shelf_pinyin_initial(name);
            int slot = shelf_index_slot_for_char(letter);

            if (with_headers && letter != cur_letter) {
                cur_letter = letter;
                if (n > 0) y += 4;
                if (letter_y[slot] < 0) letter_y[slot] = (y <= y_start) ? 0 : (y - 10);
                *out_mask |= (1u << slot);
                arr[n].y = y;
                arr[n].id = -1;
                arr[n].id2 = -1;
                arr[n].letter = letter;
                n++;
                y += MUSIC_SEC_H;
            } else if (!with_headers) {
                if (letter_y[slot] < 0) letter_y[slot] = (y <= y_start) ? 0 : (y - 10);
                *out_mask |= (1u << slot);
            }

            arr[n].y = y;
            arr[n].id = id;
            arr[n].id2 = -1;
            arr[n].letter = letter;
            n++;
            y += MUSIC_ROW_STEP;
        }
    }

    *out_entries = arr;
    *out_total_h = y > y_start ? y + 20 : y_start;
    return n;
}

/* ----------------------------------------------------------- dynamic A-Z scrubber bounds */

static void browse_sync_index_bounds(bool force)
{
    int prog = g_music.browse.collapse_progress;
    if (prog < 0) prog = 0;
    if (prog > 1000) prog = 1000;

    int y = 190 - (108 * prog) / 1000;
    if (y < 82) y = 82;
    int bottom = g_music.mini_visible ? 598 : 662;
    int h = bottom - y;
    if (h < 200) h = 200;

    if (!force && abs(y - g_music.browse.last_idx_y) < 4 &&
        abs(h - g_music.browse.last_idx_h) < 4) {
        return;
    }
    g_music.browse.last_idx_y = y;
    g_music.browse.last_idx_h = h;
    shelf_ui_index_bar_set_bounds(&g_music.browse.index_bar, y, h);
}

static void browse_collapse_cb(shelf_collapsible_header_t * ctrl,
                               int32_t progress_1000, bool pinned, void * ud)
{
    (void) ctrl;
    (void) ud;
    g_music.browse.collapse_progress = (int) progress_1000;
    browse_sync_index_bounds(pinned);
}

/* ----------------------------------------------------------- pooled slot builders */

static void init_sec_slot(music_sec_slot_t * slot, lv_obj_t * parent, int w)
{
    slot->box = shelf_ui_box(parent, 0, 0, w, MUSIC_SEC_H);
    lv_obj_clear_flag(slot->box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(slot->box, LV_OBJ_FLAG_HIDDEN);

    slot->lbl = shelf_ui_label(slot->box, "A", SHELF_FONT_BODY, SHELF_COL_PRIMARY);
    lv_obj_set_pos(slot->lbl, 4, 6);

    slot->line = shelf_ui_divider(slot->box, 26, 15, w - 30, false);
}

static void resize_sec_pool(int w)
{
    for (int i = 0; i < MUSIC_SEC_POOL_SIZE; i++) {
        music_sec_slot_t * slot = &g_music.browse.secs[i];
        if (!slot->box) continue;
        lv_obj_set_width(slot->box, w);
        if (slot->lbl)
            lv_obj_set_style_text_color(slot->lbl, lv_color_hex(SHELF_COL_PRIMARY), 0);
        if (slot->line)
            lv_obj_set_width(slot->line, w > 34 ? w - 30 : 4);
    }
}

static void browse_row_click_cb(lv_event_t * e);
static void browse_row_long_cb(lv_event_t * e);
static void browse_artist_card_click_cb(lv_event_t * e);

static void init_row_slot(music_row_slot_t * slot, lv_obj_t * parent, int w)
{
    memset(slot, 0, sizeof(*slot));
    slot->bound_id = -1;
    slot->bound_entry = -1;

    slot->row = shelf_ui_box(parent, 0, 0, w, MUSIC_ROW_H);
    lv_obj_add_style(slot->row, &g_shelf_styles.card_sm, 0);
    lv_obj_add_style(slot->row, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_flag(slot->row, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(slot->row, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(slot->row, browse_row_click_cb, LV_EVENT_SHORT_CLICKED, slot);
    lv_obj_add_event_cb(slot->row, browse_row_long_cb, LV_EVENT_LONG_PRESSED, slot);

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

static void layout_row_slot(music_row_slot_t * slot, int w, bool show_eq,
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
    lv_obj_set_style_text_color(slot->sub, lv_color_hex(SHELF_COL_ON_SURFACE_VARIANT), 0);

    if (show_chevron) {
        lv_obj_remove_flag(slot->chevron, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(slot->chevron, w - 32, 22);
        lv_obj_set_style_image_recolor(slot->chevron,
                                       lv_color_hex(SHELF_COL_ON_SURFACE_MUTED), 0);
        lv_obj_add_flag(slot->right, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(slot->chevron, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(slot->right, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(slot->right, w - 72, 24);
        lv_obj_set_width(slot->right, 56);
        lv_obj_set_style_text_color(slot->right, lv_color_hex(SHELF_COL_ON_SURFACE_MUTED), 0);
    }
}

/* 2-Column Visual Artist Card Slot (198x236, 128x128 LRU cover + vinyl sleeve peek) */
static void init_artist_slot(music_artist_slot_t * slot, lv_obj_t * parent)
{
    memset(slot, 0, sizeof(*slot));
    slot->bound_id = -1;
    slot->bound_entry = -1;

    slot->card = shelf_ui_box(parent, 0, 0, MUSIC_ARTIST_CARD_W, MUSIC_ARTIST_CARD_H);
    lv_obj_add_style(slot->card, &g_shelf_styles.card_md, 0);
    lv_obj_add_style(slot->card, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_set_style_clip_corner(slot->card, true, 0);
    lv_obj_add_flag(slot->card, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(slot->card, LV_OBJ_FLAG_GESTURE_BUBBLE);
    shelf_ui_add_tactile(slot->card, SHELF_TACTILE_NUDGE);
    lv_obj_add_event_cb(slot->card, browse_artist_card_click_cb, LV_EVENT_SHORT_CLICKED, slot);

    /* Subtle acoustic vinyl disc peeking 24px out from behind the square cover */
    slot->vinyl_peek = shelf_ui_box(slot->card, 62, 21, 114, 114);
    lv_obj_clear_flag(slot->vinyl_peek, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(slot->vinyl_peek, 57, 0);
    lv_obj_set_style_bg_color(slot->vinyl_peek, lv_color_hex(SHELF_DARK_SURFACE_LOW), 0);
    lv_obj_set_style_bg_opa(slot->vinyl_peek, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(slot->vinyl_peek, 1, 0);
    lv_obj_set_style_border_color(slot->vinyl_peek, lv_color_hex(SHELF_DARK_OUTLINE), 0);

    slot->vinyl_hub = shelf_ui_box(slot->vinyl_peek, 39, 39, 36, 36);
    lv_obj_clear_flag(slot->vinyl_hub, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(slot->vinyl_hub, 18, 0);
    lv_obj_set_style_bg_color(slot->vinyl_hub, lv_color_hex(SHELF_DARK_SURFACE), 0);
    lv_obj_set_style_bg_opa(slot->vinyl_hub, LV_OPA_COVER, 0);

    /* Crisp 128x128 (1:1 native LRU blit) cover container */
    slot->cover_box = shelf_ui_box(slot->card, 22, 14, MUSIC_LRU_SIDE, MUSIC_LRU_SIDE);
    lv_obj_clear_flag(slot->cover_box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(slot->cover_box, 14, 0);
    lv_obj_set_style_clip_corner(slot->cover_box, true, 0);
    lv_obj_set_style_bg_opa(slot->cover_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(slot->cover_box, 1, 0);
    lv_obj_set_style_border_color(slot->cover_box, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);

    slot->glyph = shelf_ui_label(slot->cover_box, "", SHELF_FONT_METRIC, SHELF_COL_ON_PRIMARY);
    lv_obj_clear_flag(slot->glyph, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_center(slot->glyph);

    slot->cover_img = lv_image_create(slot->cover_box);
    lv_obj_clear_flag(slot->cover_img, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(slot->cover_img, 0, 0);
    lv_obj_set_size(slot->cover_img, MUSIC_LRU_SIDE, MUSIC_LRU_SIDE);
    lv_image_set_inner_align(slot->cover_img, LV_IMAGE_ALIGN_COVER);
    lv_obj_add_flag(slot->cover_img, LV_OBJ_FLAG_HIDDEN);

    /* Live EQ badge on cover corner when this artist is playing */
    slot->eq_badge = shelf_ui_box(slot->card, 118, 20, 26, 26);
    lv_obj_clear_flag(slot->eq_badge, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(slot->eq_badge, 13, 0);
    lv_obj_set_style_bg_color(slot->eq_badge, lv_color_hex(SHELF_COL_PRIMARY), 0);
    lv_obj_set_style_bg_opa(slot->eq_badge, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(slot->eq_badge, 1, 0);
    lv_obj_set_style_border_color(slot->eq_badge, lv_color_hex(SHELF_COL_SURFACE_CARD), 0);
    lv_obj_add_flag(slot->eq_badge, LV_OBJ_FLAG_HIDDEN);

    slot->eq_icon = shelf_ui_icon(slot->eq_badge, "equalizer", 5, 5, 16, SHELF_COL_ON_PRIMARY);

    /* Artist name (1-line ellipsis) */
    slot->name_lbl = shelf_ui_label(slot->card, "", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_label_set_long_mode(slot->name_lbl, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(slot->name_lbl, 14, 152);
    lv_obj_set_size(slot->name_lbl, MUSIC_ARTIST_CARD_W - 28, 24);

    /* Now-Playing Album Spotlight row (icon + active album name in SHELF_COL_PRIMARY) */
    slot->play_dot = shelf_ui_icon(slot->card, "music_note", 14, 181, 14, SHELF_COL_PRIMARY);
    lv_obj_add_flag(slot->play_dot, LV_OBJ_FLAG_HIDDEN);

    slot->sub_lbl = shelf_ui_label(slot->card, "", SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_VARIANT);
    lv_label_set_long_mode(slot->sub_lbl, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(slot->sub_lbl, 14, 180);
    lv_obj_set_size(slot->sub_lbl, MUSIC_ARTIST_CARD_W - 28, 20);

    /* Secondary album/track count line (shown below active album when playing) */
    slot->meta_lbl = shelf_ui_label(slot->card, "", SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_label_set_long_mode(slot->meta_lbl, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(slot->meta_lbl, 14, 206);
    lv_obj_set_size(slot->meta_lbl, MUSIC_ARTIST_CARD_W - 28, 18);
    lv_obj_add_flag(slot->meta_lbl, LV_OBJ_FLAG_HIDDEN);
}

static void bind_artist_slot(music_artist_slot_t * slot, int artist_id, int entry_idx,
                             int x, int y, bool force)
{
    if (!slot->card || !g_music.artist_groups || artist_id < 0 ||
        artist_id >= g_music.artist_group_count) {
        if (slot->card) lv_obj_add_flag(slot->card, LV_OBJ_FLAG_HIDDEN);
        slot->bound_id = -1;
        return;
    }

    const music_artist_group_t * grp = &g_music.artist_groups[artist_id];
    const shelf_audio_track_t * cur_t = (g_music.tracks && g_music.highlight >= 0 &&
                                         g_music.highlight < g_music.track_count)
                                        ? &g_music.tracks[g_music.highlight] : NULL;
    bool playing = cur_t && music_track_matches_artist(cur_t, grp->name);
    const char * active_album = playing ? music_track_album_name(cur_t) : "";

    lv_obj_remove_flag(slot->card, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(slot->card, x, y);

    bool visual_changed = force || (slot->bound_id != artist_id) ||
                          (slot->bound_entry != entry_idx) ||
                          (slot->bound_playing != playing) ||
                          (strcmp(slot->bound_album, active_album) != 0);

    if (playing) {
        lv_obj_set_style_bg_color(slot->card, lv_color_hex(SHELF_COL_ROW_SEL_WARM), 0);
        lv_obj_set_style_border_width(slot->card, 2, 0);
        lv_obj_set_style_border_color(slot->card, lv_color_hex(SHELF_COL_PRIMARY), 0);
        lv_obj_remove_flag(slot->eq_badge, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_bg_color(slot->eq_badge, lv_color_hex(SHELF_COL_PRIMARY), 0);
        lv_obj_set_style_border_color(slot->eq_badge, lv_color_hex(SHELF_COL_SURFACE_CARD), 0);
        lv_obj_set_style_image_recolor(slot->eq_icon, lv_color_hex(SHELF_COL_ON_PRIMARY), 0);
    } else {
        lv_obj_set_style_bg_color(slot->card, lv_color_hex(SHELF_COL_SURFACE_CARD), 0);
        lv_obj_set_style_border_width(slot->card, 1, 0);
        lv_obj_set_style_border_color(slot->card, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);
        lv_obj_add_flag(slot->eq_badge, LV_OBJ_FLAG_HIDDEN);
    }

    if (!visual_changed) return;

    bool new_artist = (slot->bound_id != artist_id) || force;
    slot->bound_id = artist_id;
    slot->bound_entry = entry_idx;
    slot->bound_playing = playing;
    snprintf(slot->bound_album, sizeof(slot->bound_album), "%s", active_album);

    if (new_artist) {
        uint32_t col = music_ceramic_color(grp->name, 3);
        lv_obj_set_style_bg_color(slot->cover_box, lv_color_hex(col), 0);
        lv_obj_set_style_border_color(slot->cover_box,
                                      lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);
        char g[8];
        if (shelf_utf8_first_char(grp->name, g, sizeof(g)) == 0) {
            g[0] = '?';
            g[1] = '\0';
        }
        lv_label_set_text(slot->glyph, g);
        lv_obj_set_style_text_color(slot->glyph, lv_color_hex(SHELF_COL_ON_PRIMARY), 0);

        int cov_track = (playing && g_music.highlight >= 0) ? g_music.highlight : grp->cover_track;
        music_cover_lru_request(slot->cover_img, slot->glyph, cov_track);
        lv_label_set_text(slot->name_lbl, grp->name);
    }

    char count_buf[48];
    if (grp->album_count > 0) {
        snprintf(count_buf, sizeof(count_buf), "%d 张专辑 · %d 首",
                 grp->album_count, grp->count);
    } else {
        snprintf(count_buf, sizeof(count_buf), "%d 首曲目", grp->count);
    }

    if (playing) {
        lv_obj_set_pos(slot->name_lbl, 14, 150);
        lv_obj_set_style_text_color(slot->name_lbl, lv_color_hex(SHELF_COL_ON_SURFACE), 0);

        lv_obj_remove_flag(slot->play_dot, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_image_recolor(slot->play_dot, lv_color_hex(SHELF_COL_PRIMARY), 0);

        lv_obj_set_pos(slot->sub_lbl, 32, 178);
        lv_obj_set_width(slot->sub_lbl, MUSIC_ARTIST_CARD_W - 46);
        lv_obj_set_style_text_color(slot->sub_lbl, lv_color_hex(SHELF_COL_PRIMARY), 0);
        lv_label_set_text(slot->sub_lbl, active_album);

        lv_obj_remove_flag(slot->meta_lbl, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_text_color(slot->meta_lbl, lv_color_hex(SHELF_COL_ON_SURFACE_MUTED), 0);
        lv_label_set_text(slot->meta_lbl, count_buf);
    } else {
        lv_obj_set_pos(slot->name_lbl, 14, 156);
        lv_obj_set_style_text_color(slot->name_lbl, lv_color_hex(SHELF_COL_ON_SURFACE), 0);

        lv_obj_add_flag(slot->play_dot, LV_OBJ_FLAG_HIDDEN);

        lv_obj_set_pos(slot->sub_lbl, 14, 188);
        lv_obj_set_width(slot->sub_lbl, MUSIC_ARTIST_CARD_W - 28);
        lv_obj_set_style_text_color(slot->sub_lbl,
                                    lv_color_hex(SHELF_COL_ON_SURFACE_VARIANT), 0);
        lv_label_set_text(slot->sub_lbl, count_buf);

        lv_obj_add_flag(slot->meta_lbl, LV_OBJ_FLAG_HIDDEN);
    }
}

/* ----------------------------------------------------------- Artist Detail Albums Gallery */

static void detail_album_click_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_music.browse.detail_album_count) return;
    const char * aname = g_music.browse.detail_albums[idx].name;

    if (g_music.browse.selected_album[0] &&
        strcasecmp(g_music.browse.selected_album, aname) == 0) {
        g_music.browse.selected_album[0] = '\0';
    } else {
        snprintf(g_music.browse.selected_album, sizeof(g_music.browse.selected_album),
                 "%s", aname);
    }
    music_browse_filter();
}

static void detail_album_long_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_music.browse.detail_album_count || !g_music.tracks) return;

    const char * aname = g_music.browse.detail_albums[idx].name;
    int * ids = (int *) malloc((size_t) g_music.track_count * sizeof(int));
    if (!ids) return;
    int cnt = 0;
    for (int i = 0; i < g_music.track_count; i++) {
        if (!music_track_matches_artist(&g_music.tracks[i], g_music.browse.filter_artist))
            continue;
        if (strcasecmp(music_track_album_name(&g_music.tracks[i]), aname) != 0)
            continue;
        ids[cnt++] = i;
    }
    if (cnt > 1) qsort(ids, (size_t) cnt, sizeof(int), track_idx_album_order_cmp);
    if (cnt > 0) {
        shelf_ime_hide();
        if (shelf_audio_write_queue(ids, cnt) == 0)
            shelf_audio_command("queue_load");
        shelf_audio_command("play %d", ids[0]);
        shelf_svc_invalidate_states();
        char msg[128];
        snprintf(msg, sizeof(msg), "正在播放专辑 · %s", aname);
        shelf_svc_toast(msg);
    }
    free(ids);
}

static void browse_collect_detail_albums(void)
{
    g_music.browse.detail_album_count = 0;
    if (g_music.browse.drill_mode != MUSIC_DRILL_ARTIST || !g_music.tracks ||
        !g_music.browse.filter_artist[0])
        return;

    for (int i = 0; i < g_music.track_count; i++) {
        const shelf_audio_track_t * t = &g_music.tracks[i];
        if (!music_track_matches_artist(t, g_music.browse.filter_artist)) continue;
        const char * aname = music_track_album_name(t);
        int found = -1;
        for (int j = 0; j < g_music.browse.detail_album_count; j++) {
            if (strcasecmp(g_music.browse.detail_albums[j].name, aname) == 0) {
                found = j;
                break;
            }
        }
        if (found >= 0) {
            g_music.browse.detail_albums[found].track_count++;
            if (g_music.browse.detail_albums[found].year == 0 && t->year > 0)
                g_music.browse.detail_albums[found].year = t->year;
        } else if (g_music.browse.detail_album_count < MUSIC_DETAIL_ALBUM_MAX) {
            music_album_group_t * ag =
                &g_music.browse.detail_albums[g_music.browse.detail_album_count++];
            memset(ag, 0, sizeof(*ag));
            snprintf(ag->name, sizeof(ag->name), "%s", aname);
            snprintf(ag->artist, sizeof(ag->artist), "%s", music_track_album_artist(t));
            ag->year = t->year;
            ag->track_count = 1;
            ag->cover_track = i;
        }
    }

    if (g_music.browse.detail_album_count > 1) {
        qsort(g_music.browse.detail_albums, (size_t) g_music.browse.detail_album_count,
              sizeof(g_music.browse.detail_albums[0]), album_group_cmp);
    }
}

static void browse_sync_detail_gallery_states(void)
{
    if (!g_music.browse.detail_gallery) return;
    const shelf_audio_track_t * cur_t = (g_music.tracks && g_music.highlight >= 0 &&
                                         g_music.highlight < g_music.track_count)
                                        ? &g_music.tracks[g_music.highlight] : NULL;
    bool cur_artist_match = cur_t &&
                            music_track_matches_artist(cur_t, g_music.browse.filter_artist);
    const char * cur_album = cur_artist_match ? music_track_album_name(cur_t) : "";

    for (int i = 0; i < g_music.browse.detail_album_count; i++) {
        lv_obj_t * card = g_music.browse.detail_album_cards[i];
        if (!card || !lv_obj_is_valid(card)) continue;
        const char * aname = g_music.browse.detail_albums[i].name;
        bool is_playing = cur_artist_match && (strcasecmp(cur_album, aname) == 0);
        bool is_selected = g_music.browse.selected_album[0] &&
                           (strcasecmp(g_music.browse.selected_album, aname) == 0);

        lv_obj_set_style_bg_color(card,
            lv_color_hex((is_selected || is_playing)
                         ? SHELF_COL_ROW_SEL_WARM : SHELF_COL_SURFACE_CARD), 0);
        lv_obj_set_style_border_width(card, (is_selected || is_playing) ? 2 : 1, 0);
        lv_obj_set_style_border_color(card,
            lv_color_hex((is_selected || is_playing)
                         ? SHELF_COL_PRIMARY : SHELF_COL_OUTLINE_SUBTLE), 0);

        lv_obj_t * eq = g_music.browse.detail_album_eq[i];
        if (eq && lv_obj_is_valid(eq)) {
            if (is_playing) {
                lv_obj_remove_flag(eq, LV_OBJ_FLAG_HIDDEN);
                lv_obj_set_style_bg_color(eq, lv_color_hex(SHELF_COL_PRIMARY), 0);
            } else {
                lv_obj_add_flag(eq, LV_OBJ_FLAG_HIDDEN);
            }
        }
    }

    if (g_music.browse.detail_tracks_hdr && lv_obj_is_valid(g_music.browse.detail_tracks_hdr)) {
        if (g_music.browse.selected_album[0]) {
            char buf[220];
            snprintf(buf, sizeof(buf), "专辑曲目 · %s（再点取消筛选）",
                     g_music.browse.selected_album);
            lv_label_set_text(g_music.browse.detail_tracks_hdr, buf);
            lv_obj_set_style_text_color(g_music.browse.detail_tracks_hdr,
                                        lv_color_hex(SHELF_COL_PRIMARY), 0);
        } else {
            lv_label_set_text(g_music.browse.detail_tracks_hdr, "全部曲目");
            lv_obj_set_style_text_color(g_music.browse.detail_tracks_hdr,
                                        lv_color_hex(SHELF_COL_ON_SURFACE), 0);
        }
    }
}

static void browse_rebuild_detail_gallery(void)
{
    if (g_music.browse.detail_gallery) {
        if (lv_obj_is_valid(g_music.browse.detail_gallery))
            lv_obj_delete(g_music.browse.detail_gallery);
        g_music.browse.detail_gallery = NULL;
    }
    g_music.browse.detail_album_row = NULL;
    g_music.browse.detail_tracks_hdr = NULL;
    for (int i = 0; i < MUSIC_DETAIL_ALBUM_MAX; i++) {
        g_music.browse.detail_album_cards[i] = NULL;
        g_music.browse.detail_album_eq[i] = NULL;
    }

    if (g_music.browse.drill_mode != MUSIC_DRILL_ARTIST ||
        g_music.browse.detail_album_count <= 0 || !g_music.browse.list) {
        return;
    }

    lv_obj_t * gal = shelf_ui_box(g_music.browse.list, 0, MUSIC_BROWSE_TOP_PAD,
                                  MUSIC_LIST_W_FULL, MUSIC_DETAIL_GALLERY_H);
    lv_obj_clear_flag(gal, LV_OBJ_FLAG_CLICKABLE);
    g_music.browse.detail_gallery = gal;

    char hdr_buf[48];
    snprintf(hdr_buf, sizeof(hdr_buf), "专辑 (%d)", g_music.browse.detail_album_count);
    lv_obj_t * h = shelf_ui_label(gal, hdr_buf, SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(h, 2, 0);

    lv_obj_t * hint = shelf_ui_label(gal, "点击筛选 · 长按播放",
                                     SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_align(hint, LV_ALIGN_TOP_RIGHT, -2, 4);

    lv_obj_t * hrow = shelf_ui_box(gal, 0, 28, MUSIC_LIST_W_FULL, 190);
    lv_obj_set_style_bg_opa(hrow, LV_OPA_TRANSP, 0);
    lv_obj_add_flag(hrow, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(hrow, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_scroll_dir(hrow, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(hrow, LV_SCROLLBAR_MODE_OFF);
    g_music.browse.detail_album_row = hrow;

    for (int i = 0; i < g_music.browse.detail_album_count; i++) {
        const music_album_group_t * ag = &g_music.browse.detail_albums[i];
        lv_obj_t * card = shelf_ui_box(hrow, i * MUSIC_DETAIL_ALBUM_STEP, 2,
                                       MUSIC_DETAIL_ALBUM_W, MUSIC_DETAIL_ALBUM_H);
        lv_obj_add_style(card, &g_shelf_styles.card_sm, 0);
        lv_obj_add_style(card, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        lv_obj_set_style_clip_corner(card, true, 0);
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(card, LV_OBJ_FLAG_GESTURE_BUBBLE);
        shelf_ui_add_tactile(card, SHELF_TACTILE_NUDGE);
        lv_obj_add_event_cb(card, detail_album_click_cb, LV_EVENT_SHORT_CLICKED,
                            (void *) (intptr_t) i);
        lv_obj_add_event_cb(card, detail_album_long_cb, LV_EVENT_LONG_PRESSED,
                            (void *) (intptr_t) i);

        uint32_t col = music_ceramic_color(ag->name, 5);
        lv_obj_t * cbox = shelf_ui_box(card, 8, 8, MUSIC_LRU_SIDE, MUSIC_LRU_SIDE);
        lv_obj_clear_flag(cbox, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_radius(cbox, 12, 0);
        lv_obj_set_style_clip_corner(cbox, true, 0);
        lv_obj_set_style_bg_color(cbox, lv_color_hex(col), 0);
        lv_obj_set_style_bg_opa(cbox, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(cbox, 1, 0);
        lv_obj_set_style_border_color(cbox, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);

        char g[8];
        if (shelf_utf8_first_char(ag->name, g, sizeof(g)) == 0) {
            g[0] = '?';
            g[1] = '\0';
        }
        lv_obj_t * glyph = shelf_ui_label(cbox, g, SHELF_FONT_METRIC, SHELF_COL_ON_PRIMARY);
        lv_obj_center(glyph);

        lv_obj_t * img = lv_image_create(cbox);
        lv_obj_clear_flag(img, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_pos(img, 0, 0);
        lv_obj_set_size(img, MUSIC_LRU_SIDE, MUSIC_LRU_SIDE);
        lv_image_set_inner_align(img, LV_IMAGE_ALIGN_COVER);
        lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
        music_cover_lru_request(img, glyph, ag->cover_track);

        /* Live EQ badge on currently playing album */
        lv_obj_t * eq = shelf_ui_box(card, 108, 12, 24, 24);
        lv_obj_clear_flag(eq, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_radius(eq, 12, 0);
        lv_obj_set_style_bg_color(eq, lv_color_hex(SHELF_COL_PRIMARY), 0);
        lv_obj_set_style_bg_opa(eq, LV_OPA_COVER, 0);
        lv_obj_add_flag(eq, LV_OBJ_FLAG_HIDDEN);
        shelf_ui_icon(eq, "equalizer", 4, 4, 16, SHELF_COL_ON_PRIMARY);

        lv_obj_t * tl = shelf_ui_label(card, ag->name, SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
        lv_label_set_long_mode(tl, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_pos(tl, 8, 141);
        lv_obj_set_size(tl, MUSIC_DETAIL_ALBUM_W - 16, 20);

        char sub_buf[48];
        if (ag->year > 0) snprintf(sub_buf, sizeof(sub_buf), "%d · %d 首",
                                   ag->year, ag->track_count);
        else snprintf(sub_buf, sizeof(sub_buf), "%d 首", ag->track_count);

        lv_obj_t * sl = shelf_ui_label(card, sub_buf, SHELF_FONT_CAPTION,
                                       SHELF_COL_ON_SURFACE_MUTED);
        lv_label_set_long_mode(sl, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_pos(sl, 8, 162);
        lv_obj_set_size(sl, MUSIC_DETAIL_ALBUM_W - 16, 16);

        g_music.browse.detail_album_cards[i] = card;
        g_music.browse.detail_album_eq[i] = eq;
    }

    g_music.browse.detail_tracks_hdr = shelf_ui_label(gal, "全部曲目",
                                                      SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_label_set_long_mode(g_music.browse.detail_tracks_hdr, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(g_music.browse.detail_tracks_hdr, 2, 226);
    lv_obj_set_size(g_music.browse.detail_tracks_hdr, MUSIC_LIST_W_FULL - 4, 24);

    browse_sync_detail_gallery_states();
}

/* ----------------------------------------------------------- virtualized render */

static void browse_hide_all_pools(void)
{
    for (int i = 0; i < MUSIC_ROW_POOL_SIZE; i++) {
        if (g_music.browse.rows[i].row)
            lv_obj_add_flag(g_music.browse.rows[i].row, LV_OBJ_FLAG_HIDDEN);
        g_music.browse.rows[i].bound_id = -1;
        g_music.browse.rows[i].bound_entry = -1;
    }
    for (int i = 0; i < MUSIC_ARTIST_POOL_SIZE; i++) {
        if (g_music.browse.artist_cards[i].card)
            lv_obj_add_flag(g_music.browse.artist_cards[i].card, LV_OBJ_FLAG_HIDDEN);
        g_music.browse.artist_cards[i].bound_id = -1;
        g_music.browse.artist_cards[i].bound_entry = -1;
    }
    for (int i = 0; i < MUSIC_SEC_POOL_SIZE; i++) {
        if (g_music.browse.secs[i].box)
            lv_obj_add_flag(g_music.browse.secs[i].box, LV_OBJ_FLAG_HIDDEN);
    }
}

void music_browse_render(bool force)
{
    if (!g_music.browse.list) return;
    if (g_music.browse.drill_mode == MUSIC_DRILL_ARTIST) {
        browse_sync_detail_gallery_states();
    }

    if (g_music.browse.entry_count <= 0 || !g_music.browse.entries) {
        browse_hide_all_pools();
        g_music.browse.last_sy = -1;
        return;
    }

    int sy = (int) lv_obj_get_scroll_y(g_music.browse.list);
    if (sy < 0) sy = 0;
    if (!force && abs(sy - g_music.browse.last_sy) < 8) return;
    g_music.browse.last_sy = sy;

    int vh = lv_obj_get_height(g_music.browse.list);
    if (vh <= 0) vh = MUSIC_BROWSE_H_FULL;

    bool grid = g_music.browse.grid_mode;
    int step_pad = grid ? MUSIC_ARTIST_ROW_STEP : MUSIC_ROW_STEP;
    int start = vlist_find_first(g_music.browse.entries, g_music.browse.entry_count,
                                 sy, step_pad);
    int max_y = sy + vh + step_pad;

    if (g_music.browse.has_index && start < g_music.browse.entry_count) {
        shelf_ui_index_bar_set_current(&g_music.browse.index_bar,
                                       g_music.browse.entries[start].letter);
    }

    int list_w = g_music.browse.has_index ? MUSIC_LIST_W_INDEX : MUSIC_LIST_W_FULL;
    bool is_grp = browse_groups();
    int ri = 0, ai = 0, si = 0;

    for (int idx = start; idx < g_music.browse.entry_count; idx++) {
        const music_vlist_entry_t * ent = &g_music.browse.entries[idx];
        if (ent->y > max_y) break;

        if (ent->id < 0) {
            if (si < MUSIC_SEC_POOL_SIZE && g_music.browse.secs[si].box) {
                char buf[2] = { ent->letter, '\0' };
                lv_obj_remove_flag(g_music.browse.secs[si].box, LV_OBJ_FLAG_HIDDEN);
                lv_obj_set_y(g_music.browse.secs[si].box, ent->y);
                lv_label_set_text(g_music.browse.secs[si].lbl, buf);
                si++;
            }
            continue;
        }

        if (grid) {
            int col0_x = g_music.browse.has_index ? 0 : 12;
            int col1_x = col0_x + MUSIC_ARTIST_COL_STEP;
            if (ai < MUSIC_ARTIST_POOL_SIZE) {
                bind_artist_slot(&g_music.browse.artist_cards[ai++],
                                 ent->id, idx, col0_x, ent->y, force);
            }
            if (ent->id2 >= 0 && ai < MUSIC_ARTIST_POOL_SIZE) {
                bind_artist_slot(&g_music.browse.artist_cards[ai++],
                                 ent->id2, idx, col1_x, ent->y, force);
            }
            continue;
        }

        if (ri >= MUSIC_ROW_POOL_SIZE) continue;
        int id = ent->id;
        if (!g_music.tracks || id < 0 || id >= g_music.track_count) continue;
        music_row_slot_t * slot = &g_music.browse.rows[ri++];
        if (!slot->row) continue;

        lv_obj_remove_flag(slot->row, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_y(slot->row, ent->y);

        bool hl = !is_grp && id == g_music.highlight;
        layout_row_slot(slot, list_w, hl, is_grp, hl);

        if (force || slot->bound_id != id || slot->bound_entry != idx) {
            slot->bound_id = id;
            slot->bound_entry = idx;
            const char * title = "";
            const char * subtitle = "";
            char info[SHELF_AUDIO_PATH_LEN], duration[24] = "";

            if (is_grp) {
                folder_path(id, info);
                const char * slash = strrchr(info, '/');
                title = slash && slash[1] ? slash + 1 : info;
                subtitle = info;
            } else {
                const shelf_audio_track_t * track = &g_music.tracks[id];
                title = track->title;
                subtitle = music_track_artist_name(track);
                if (track->duration_ms)
                    shelf_audio_format_time(track->duration_ms, duration, sizeof(duration));
            }
            lv_label_set_text(slot->title, title);
            lv_label_set_text(slot->sub, subtitle);
            lv_label_set_text(slot->right, duration);
        }
    }

    for (; ri < MUSIC_ROW_POOL_SIZE; ri++) {
        if (g_music.browse.rows[ri].row)
            lv_obj_add_flag(g_music.browse.rows[ri].row, LV_OBJ_FLAG_HIDDEN);
        g_music.browse.rows[ri].bound_id = -1;
        g_music.browse.rows[ri].bound_entry = -1;
    }
    for (; ai < MUSIC_ARTIST_POOL_SIZE; ai++) {
        if (g_music.browse.artist_cards[ai].card)
            lv_obj_add_flag(g_music.browse.artist_cards[ai].card, LV_OBJ_FLAG_HIDDEN);
        g_music.browse.artist_cards[ai].bound_id = -1;
        g_music.browse.artist_cards[ai].bound_entry = -1;
    }
    for (; si < MUSIC_SEC_POOL_SIZE; si++) {
        if (g_music.browse.secs[si].box)
            lv_obj_add_flag(g_music.browse.secs[si].box, LV_OBJ_FLAG_HIDDEN);
    }
}

/* ----------------------------------------------------------- filter & headers */

static void browse_update_headers(void)
{
    if (!g_music.browse.top_hdr || !g_music.browse.drill_hdr) return;
    if (music_browse_is_drilled()) {
        lv_obj_add_flag(g_music.browse.top_hdr, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(g_music.browse.drill_hdr, LV_OBJ_FLAG_HIDDEN);
        char cbuf[64];
        if (g_music.browse.drill_mode == MUSIC_DRILL_ARTIST &&
            g_music.browse.detail_album_count > 0) {
            snprintf(cbuf, sizeof(cbuf), "%d 张专辑 · %d 首曲目",
                     g_music.browse.detail_album_count, g_music.browse.count);
        } else {
            snprintf(cbuf, sizeof(cbuf), "%d 首曲目", g_music.browse.count);
        }
        lv_label_set_text(g_music.browse.drill_count, cbuf);
    } else {
        lv_obj_remove_flag(g_music.browse.top_hdr, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(g_music.browse.drill_hdr, LV_OBJ_FLAG_HIDDEN);
        if (g_music.browse.subtitle) {
            char sbuf[48];
            if (g_music.browse.tab == MUSIC_NAV_ARTISTS)
                snprintf(sbuf, sizeof(sbuf), "%d 位艺人", g_music.browse.count);
            else if (g_music.browse.tab == MUSIC_NAV_FOLDERS)
                snprintf(sbuf, sizeof(sbuf), "%d 个文件夹", g_music.browse.count);
            else
                snprintf(sbuf, sizeof(sbuf), "%d 首曲目", g_music.browse.count);
            lv_label_set_text(g_music.browse.subtitle, sbuf);
        }
    }
}

void music_browse_filter(void)
{
    if (g_music.browse.tab == MUSIC_NAV_MUSIC || !g_music.browse.search) return;
    const char * q = lv_textarea_get_text(g_music.browse.search);
    bool artists_grid = (g_music.browse.tab == MUSIC_NAV_ARTISTS &&
                         g_music.browse.drill_mode == MUSIC_DRILL_NONE);
    g_music.browse.grid_mode = artists_grid;

    int n = artists_grid ? g_music.artist_group_count : g_music.track_count;

    free(g_music.browse.matches);
    g_music.browse.matches = n ? (int *) malloc((size_t) n * sizeof(int)) : NULL;
    g_music.browse.count = 0;

    for (int i = 0; g_music.browse.matches && i < n; i++) {
        if (artists_grid) {
            if (*q && !strcasestr(g_music.artist_groups[i].name, q)) continue;
            g_music.browse.matches[g_music.browse.count++] = i;
        } else if (browse_groups()) {
            char path[SHELF_AUDIO_PATH_LEN];
            folder_path(i, path);
            if (*q && !strcasestr(path, q)) continue;
            g_music.browse.matches[g_music.browse.count++] = i;
        } else {
            const shelf_audio_track_t * t = &g_music.tracks[i];
            if (g_music.browse.drill_mode == MUSIC_DRILL_ARTIST) {
                if (!music_track_matches_artist(t, g_music.browse.filter_artist)) continue;
                if (g_music.browse.selected_album[0] &&
                    strcasecmp(music_track_album_name(t), g_music.browse.selected_album) != 0)
                    continue;
            } else if (g_music.browse.drill_mode == MUSIC_DRILL_ALBUM) {
                if (strcasecmp(music_track_album_name(t), g_music.browse.filter_album) != 0 ||
                    strcasecmp(music_track_album_artist(t), g_music.browse.filter_artist) != 0)
                    continue;
            } else if (g_music.browse.drill_mode == MUSIC_DRILL_FOLDER &&
                       g_music.browse.filter_folder[0]) {
                char fpath[SHELF_AUDIO_PATH_LEN];
                folder_path(i, fpath);
                if (strcmp(fpath, g_music.browse.filter_folder) != 0) continue;
            }
            if (*q && !strcasestr(t->title, q) && !strcasestr(t->artist, q) &&
                !strcasestr(t->album, q))
                continue;
            g_music.browse.matches[g_music.browse.count++] = i;
        }
    }

    if (g_music.browse.tab == MUSIC_NAV_FOLDERS && browse_groups() && g_music.browse.count > 0) {
        qsort(g_music.browse.matches, (size_t) g_music.browse.count, sizeof(int), folder_cmp);
        int unique = 1;
        for (int i = 1; i < g_music.browse.count; i++) {
            if (folder_cmp(&g_music.browse.matches[i], &g_music.browse.matches[unique - 1]))
                g_music.browse.matches[unique++] = g_music.browse.matches[i];
        }
        g_music.browse.count = unique;
    } else if (!browse_groups() && g_music.browse.count > 1) {
        if (g_music.browse.tab == MUSIC_NAV_LIBRARY &&
            g_music.browse.drill_mode == MUSIC_DRILL_NONE) {
            qsort(g_music.browse.matches, (size_t) g_music.browse.count,
                  sizeof(int), track_idx_alpha_cmp);
        } else if (g_music.browse.drill_mode == MUSIC_DRILL_ALBUM ||
                   (g_music.browse.drill_mode == MUSIC_DRILL_ARTIST &&
                    g_music.browse.selected_album[0])) {
            qsort(g_music.browse.matches, (size_t) g_music.browse.count,
                  sizeof(int), track_idx_album_order_cmp);
        }
    }

    /* Rebuild horizontal Albums gallery only when entering a new artist or after clear */
    bool show_gallery = (g_music.browse.drill_mode == MUSIC_DRILL_ARTIST && !*q);
    if (show_gallery) {
        bool same_artist = g_music.browse.detail_gallery &&
                           lv_obj_is_valid(g_music.browse.detail_gallery) &&
                           strcasecmp(g_music.browse.detail_gallery_artist,
                                      g_music.browse.filter_artist) == 0;
        if (!same_artist) {
            browse_collect_detail_albums();
            browse_rebuild_detail_gallery();
            snprintf(g_music.browse.detail_gallery_artist,
                     sizeof(g_music.browse.detail_gallery_artist),
                     "%s", g_music.browse.filter_artist);
        } else {
            browse_sync_detail_gallery_states();
        }
        if (g_music.browse.detail_album_count <= 0) show_gallery = false;
    } else if (g_music.browse.detail_gallery) {
        lv_obj_delete(g_music.browse.detail_gallery);
        g_music.browse.detail_gallery = NULL;
        g_music.browse.detail_album_row = NULL;
        g_music.browse.detail_tracks_hdr = NULL;
        g_music.browse.detail_gallery_artist[0] = '\0';
    }

    bool alpha_view = (g_music.browse.tab == MUSIC_NAV_ARTISTS &&
                       g_music.browse.drill_mode == MUSIC_DRILL_NONE) ||
                      (g_music.browse.tab == MUSIC_NAV_LIBRARY &&
                       g_music.browse.drill_mode == MUSIC_DRILL_NONE);
    bool show_alpha = alpha_view && !*q && g_music.browse.count > 0;
    int y_start = MUSIC_BROWSE_TOP_PAD + (show_gallery ? MUSIC_DETAIL_GALLERY_H : 0);
    int total_h = 0;
    g_music.browse.entry_count = build_vlist_entries(
        g_music.browse.matches, g_music.browse.count, artists_grid, show_alpha, y_start,
        &g_music.browse.entries, g_music.browse.letter_y, &g_music.browse.mask, &total_h);
    g_music.browse.has_index = show_alpha;

    int list_w = g_music.browse.has_index ? MUSIC_LIST_W_INDEX : MUSIC_LIST_W_FULL;
    lv_obj_set_width(g_music.browse.list, list_w);
    lv_obj_set_height(g_music.browse.spacer, total_h);
    resize_sec_pool(list_w);

    shelf_ui_index_bar_set_mask(&g_music.browse.index_bar, g_music.browse.mask);
    shelf_ui_index_bar_set_visible(&g_music.browse.index_bar, g_music.browse.has_index);
    if (g_music.browse.has_index && g_music.browse.entry_count > 0) {
        shelf_ui_index_bar_set_current(&g_music.browse.index_bar,
                                       g_music.browse.entries[0].letter);
    }
    browse_sync_index_bounds(true);

    browse_update_headers();
    lv_label_set_text(g_music.browse.empty, g_music.browse.count ? "" :
                      n && !g_music.browse.matches ? "内存不足" :
                      *q ? "没有匹配的结果" : "暂无音乐");
    g_music.browse.last_sy = -1;
    browse_hide_all_pools();

    if (!show_gallery) {
        lv_obj_scroll_to_y(g_music.browse.list, 0, LV_ANIM_OFF);
        shelf_ui_collapsible_reset(&g_music.browse.collapsible, false);
    } else if (g_music.browse.list) {
        int vh = lv_obj_get_height(g_music.browse.list);
        int max_sy = total_h - (vh > 0 ? vh : MUSIC_BROWSE_H_FULL);
        if (max_sy < 0) max_sy = 0;
        if (lv_obj_get_scroll_y(g_music.browse.list) > max_sy) {
            lv_obj_scroll_to_y(g_music.browse.list, max_sy, LV_ANIM_OFF);
            shelf_ui_collapsible_sync(&g_music.browse.collapsible);
        }
    }
    music_browse_render(true);
}

/* ----------------------------------------------------------- tab & drill navigation */

void music_browse_update_layout_for_mini(void)
{
    if (!g_music.browse.list) return;
    int want_h = g_music.mini_visible ? MUSIC_BROWSE_H_MINI : MUSIC_BROWSE_H_FULL;
    if (lv_obj_get_height(g_music.browse.list) != want_h) {
        lv_obj_set_height(g_music.browse.list, want_h);
        g_music.browse.last_sy = -1;
        music_browse_render(true);
    }
    browse_sync_index_bounds(true);
}

void music_browse_select(int tab)
{
    shelf_ime_hide();
    int prev_tab = g_music.browse.tab;
    int dir = (tab > prev_tab) ? +1 : -1;

    g_music.browse.tab = tab;
    g_music.browse.drill_mode = MUSIC_DRILL_NONE;
    g_music.browse.filter_folder[0] = '\0';
    g_music.browse.filter_artist[0] = '\0';
    g_music.browse.filter_album[0] = '\0';
    g_music.browse.selected_album[0] = '\0';
    shelf_ui_bottom_nav_set_active(&g_music.bottom_nav, tab);

    if (tab == MUSIC_NAV_MUSIC) {
        lv_obj_add_flag(g_music.browse.page, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(g_music.home_scroll, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(g_music.home_appbar, LV_OBJ_FLAG_HIDDEN);
        if (g_music.mini_bar) {
            shelf_ui_swipe_deck_reset(&g_music.mini_deck, false);
            lv_obj_add_flag(g_music.mini_bar, LV_OBJ_FLAG_HIDDEN);
        }
        g_music.mini_visible = false;
        shelf_ui_index_bar_set_visible(&g_music.browse.index_bar, false);
        free(g_music.browse.matches);
        g_music.browse.matches = NULL;
        free(g_music.browse.entries);
        g_music.browse.entries = NULL;
        g_music.browse.count = 0;
        g_music.browse.entry_count = 0;
        if (prev_tab != tab) {
            shelf_anim_page_slide(g_music.home_scroll, dir, 120);
        }
        return;
    }

    lv_obj_add_flag(g_music.home_scroll, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(g_music.home_appbar, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(g_music.browse.page, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(g_music.browse.title, k_nav_names[tab]);
    lv_textarea_set_placeholder_text(g_music.browse.search,
        tab == MUSIC_NAV_ARTISTS ? "搜索艺人" :
        tab == MUSIC_NAV_FOLDERS ? "搜索文件夹" : "搜索歌曲、艺人或专辑");

    if (*lv_textarea_get_text(g_music.browse.search))
        lv_textarea_set_text(g_music.browse.search, "");
    else
        music_browse_filter();

    if (prev_tab != tab) {
        if (prev_tab == MUSIC_NAV_MUSIC) {
            shelf_anim_page_slide(g_music.browse.page, dir, 120);
        } else {
            shelf_anim_page_slide(g_music.browse.top_hdr, dir, 120);
            shelf_anim_page_slide(g_music.browse.list, dir, 120);
        }
    }

    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    bool have = shelf_svc_music_state(&st, false);
    music_mini_update(&st, have && st.state != SHELF_AUDIO_STOPPED && st.track >= 0);
}

void music_browse_pop_drill(void)
{
    int saved_sy = g_music.browse.saved_parent_sy;
    int tab = g_music.browse.tab;
    g_music.browse.drill_mode = MUSIC_DRILL_NONE;
    g_music.browse.filter_folder[0] = '\0';
    g_music.browse.filter_artist[0] = '\0';
    g_music.browse.filter_album[0] = '\0';
    g_music.browse.selected_album[0] = '\0';
    lv_textarea_set_placeholder_text(g_music.browse.search,
        tab == MUSIC_NAV_ARTISTS ? "搜索艺人" :
        tab == MUSIC_NAV_FOLDERS ? "搜索文件夹" : "搜索歌曲、艺人或专辑");

    if (*lv_textarea_get_text(g_music.browse.search))
        lv_textarea_set_text(g_music.browse.search, "");
    else
        music_browse_filter();

    if (saved_sy > 0 && g_music.browse.list) {
        lv_obj_scroll_to_y(g_music.browse.list, saved_sy, LV_ANIM_OFF);
        shelf_ui_collapsible_sync(&g_music.browse.collapsible);
        music_browse_render(true);
    }
    shelf_anim_pop_out(g_music.browse.top_hdr);
    shelf_anim_pop_out(g_music.browse.list);
}

void music_browse_open_artist(const char * artist_name)
{
    if (!artist_name || !artist_name[0]) return;
    if (g_music.browse.tab != MUSIC_NAV_ARTISTS) {
        music_browse_select(MUSIC_NAV_ARTISTS);
        g_music.browse.saved_parent_sy = 0;
    } else if (g_music.browse.list) {
        g_music.browse.saved_parent_sy = (int) lv_obj_get_scroll_y(g_music.browse.list);
    }
    g_music.browse.drill_mode = MUSIC_DRILL_ARTIST;
    g_music.browse.selected_album[0] = '\0';
    snprintf(g_music.browse.filter_artist, sizeof(g_music.browse.filter_artist),
             "%s", artist_name);
    lv_label_set_text(g_music.browse.drill_title, g_music.browse.filter_artist);
    lv_textarea_set_placeholder_text(g_music.browse.search, "搜索艺人歌曲");
    if (*lv_textarea_get_text(g_music.browse.search))
        lv_textarea_set_text(g_music.browse.search, "");
    else
        music_browse_filter();
    lv_obj_scroll_to_y(g_music.browse.list, 0, LV_ANIM_OFF);
    shelf_ui_collapsible_reset(&g_music.browse.collapsible, false);
    shelf_anim_push_in(g_music.browse.drill_hdr);
    shelf_anim_push_in(g_music.browse.list);
}

void music_browse_open_album(const char * album_name, const char * album_artist)
{
    if (!album_name || !album_name[0]) return;
    music_browse_select(MUSIC_NAV_LIBRARY);
    g_music.browse.saved_parent_sy = 0;
    g_music.browse.drill_mode = MUSIC_DRILL_ALBUM;
    snprintf(g_music.browse.filter_album, sizeof(g_music.browse.filter_album),
             "%s", album_name);
    snprintf(g_music.browse.filter_artist, sizeof(g_music.browse.filter_artist),
             "%s", album_artist ? album_artist : "");
    lv_label_set_text(g_music.browse.drill_title, g_music.browse.filter_album);
    lv_textarea_set_placeholder_text(g_music.browse.search, "搜索专辑歌曲");
    music_browse_filter();
    shelf_anim_push_in(g_music.browse.drill_hdr);
    shelf_anim_push_in(g_music.browse.list);
}

/* ----------------------------------------------------------- event callbacks */

static void browse_index_cb(char letter, int slot, void * ud)
{
    (void) letter;
    (void) ud;
    if (!g_music.browse.list) return;
    int target_y = vlist_target_y_for_slot(g_music.browse.letter_y, slot);
    if (target_y < 0) return;
    lv_obj_scroll_to_y(g_music.browse.list, target_y, LV_ANIM_OFF);
    shelf_ui_collapsible_sync(&g_music.browse.collapsible);
    music_browse_render(true);
}

static void browse_search_cb(lv_event_t * e)
{
    (void) e;
    music_browse_filter();
}

static void browse_scroll_cb(lv_event_t * e)
{
    (void) e;
    music_browse_render(false);
}

static void browse_drill_back_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    music_browse_pop_drill();
}

static void browse_play_all_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (browse_groups() || !g_music.browse.matches || g_music.browse.count <= 0) return;
    shelf_ime_hide();
    if (shelf_audio_write_queue(g_music.browse.matches, g_music.browse.count) == 0)
        shelf_audio_command("queue_load");
    shelf_audio_command("play %d", g_music.browse.matches[0]);
    shelf_svc_invalidate_states();
}

static void rescan_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_ime_hide();
    if (shelf_audio_rescan() == 0) {
        shelf_svc_toast("正在重新扫描曲库…");
    } else {
        shelf_svc_toast("音乐服务未响应");
    }
}

static void browse_artist_card_click_cb(lv_event_t * e)
{
    music_artist_slot_t * slot = (music_artist_slot_t *) lv_event_get_user_data(e);
    if (!slot || slot->bound_id < 0 || slot->bound_id >= g_music.artist_group_count) return;
    shelf_ime_hide();
    music_browse_open_artist(g_music.artist_groups[slot->bound_id].name);
}

static void browse_row_click_cb(lv_event_t * e)
{
    music_row_slot_t * slot = (music_row_slot_t *) lv_event_get_user_data(e);
    if (!slot || slot->bound_id < 0 || !g_music.tracks ||
        slot->bound_id >= g_music.track_count)
        return;
    int id = slot->bound_id;
    shelf_ime_hide();

    if (!browse_groups()) {
        if (g_music.browse.matches && g_music.browse.count > 0 &&
            shelf_audio_write_queue(g_music.browse.matches, g_music.browse.count) == 0) {
            shelf_audio_command("queue_load");
        }
        shelf_audio_command("play %d", id);
        shelf_svc_invalidate_states();
        return;
    }

    /* Folder drill-down */
    if (g_music.browse.list)
        g_music.browse.saved_parent_sy = (int) lv_obj_get_scroll_y(g_music.browse.list);
    g_music.browse.drill_mode = MUSIC_DRILL_FOLDER;
    char path[SHELF_AUDIO_PATH_LEN];
    folder_path(id, path);
    snprintf(g_music.browse.filter_folder, sizeof(g_music.browse.filter_folder), "%s", path);
    const char * slash = strrchr(path, '/');
    lv_label_set_text(g_music.browse.drill_title, slash && slash[1] ? slash + 1 : path);
    lv_textarea_set_placeholder_text(g_music.browse.search, "搜索歌曲");
    if (*lv_textarea_get_text(g_music.browse.search))
        lv_textarea_set_text(g_music.browse.search, "");
    else
        music_browse_filter();
    shelf_anim_push_in(g_music.browse.drill_hdr);
    shelf_anim_push_in(g_music.browse.list);
}

static void browse_row_long_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    music_row_slot_t * slot = (music_row_slot_t *) lv_event_get_user_data(e);
    if (!slot || slot->bound_id < 0 || browse_groups()) return;
    int id = slot->bound_id;
    if (!g_music.tracks || id < 0 || id >= g_music.track_count) return;
    shelf_ime_hide();
    music_track_sheet_open(id);
}

/* ----------------------------------------------------------- build & live theme */

void music_browse_build(lv_obj_t * parent)
{
    g_music.browse.page = shelf_ui_box(parent, 0, 0, SHELF_W, 672);
    lv_obj_add_flag(g_music.browse.page, LV_OBJ_FLAG_HIDDEN);

    /* Fixed-viewport scroll list (NEVER resized during scroll -> zero momentum jitter!) */
    g_music.browse.list = shelf_ui_scroll_col(g_music.browse.page, MUSIC_LIST_X,
                                              MUSIC_BROWSE_LIST_Y,
                                              MUSIC_LIST_W_FULL, MUSIC_BROWSE_H_FULL);
    g_music.browse.spacer = shelf_ui_box(g_music.browse.list, 0, 0, 1, MUSIC_BROWSE_TOP_PAD);
    lv_obj_clear_flag(g_music.browse.spacer, LV_OBJ_FLAG_CLICKABLE);

    for (int i = 0; i < MUSIC_SEC_POOL_SIZE; i++) {
        init_sec_slot(&g_music.browse.secs[i], g_music.browse.list, MUSIC_LIST_W_FULL);
    }
    for (int i = 0; i < MUSIC_ROW_POOL_SIZE; i++) {
        init_row_slot(&g_music.browse.rows[i], g_music.browse.list, MUSIC_LIST_W_FULL);
    }
    for (int i = 0; i < MUSIC_ARTIST_POOL_SIZE; i++) {
        init_artist_slot(&g_music.browse.artist_cards[i], g_music.browse.list);
    }
    lv_obj_add_event_cb(g_music.browse.list, browse_scroll_cb, LV_EVENT_SCROLL, NULL);

    /* Empty state label */
    g_music.browse.empty = shelf_ui_label(g_music.browse.page, "",
                                          SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE_MUTED);
    lv_obj_set_pos(g_music.browse.empty, SHELF_MARGIN_X, 320);
    lv_obj_set_width(g_music.browse.empty, SHELF_CONTENT_W);
    lv_obj_set_style_text_align(g_music.browse.empty, LV_TEXT_ALIGN_CENTER, 0);

    /* Unified header wrapper animated by shelf_collapsible_header_t */
    g_music.browse.hdr_wrap = shelf_ui_box(g_music.browse.page, 0, 0, SHELF_W, 118);
    lv_obj_clear_flag(g_music.browse.hdr_wrap, LV_OBJ_FLAG_CLICKABLE);

    /* Top-level browse header: 48px display title + live count subtitle + Rescan circle */
    g_music.browse.top_hdr = shelf_ui_box(g_music.browse.hdr_wrap, 0, 0, SHELF_W, 118);
    lv_obj_clear_flag(g_music.browse.top_hdr, LV_OBJ_FLAG_CLICKABLE);

    g_music.browse.title = shelf_ui_label(g_music.browse.top_hdr, "",
                                          SHELF_FONT_DISPLAY, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(g_music.browse.title, SHELF_MARGIN_X, 42);
    lv_obj_set_size(g_music.browse.title, 360, 52);
    lv_label_set_long_mode(g_music.browse.title, LV_LABEL_LONG_MODE_DOTS);

    g_music.browse.subtitle = shelf_ui_label(g_music.browse.top_hdr, "",
                                             SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_set_pos(g_music.browse.subtitle, SHELF_MARGIN_X + 2, 94);
    lv_obj_set_size(g_music.browse.subtitle, 340, 20);

    g_music.browse.rescan_btn = shelf_ui_button(g_music.browse.top_hdr,
                                                SHELF_W - SHELF_MARGIN_X - SHELF_TOUCH_MIN,
                                                48, SHELF_TOUCH_MIN, SHELF_TOUCH_MIN,
                                                SHELF_BTN_ICON_CIRCLE, "refresh", NULL,
                                                rescan_clicked_cb, NULL);

    /* Drill-down header: Back circle + Title + Count subtitle + "全部播放" Accent pill */
    g_music.browse.drill_hdr = shelf_ui_box(g_music.browse.hdr_wrap, 0, 0, SHELF_W, 118);
    lv_obj_clear_flag(g_music.browse.drill_hdr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(g_music.browse.drill_hdr, LV_OBJ_FLAG_HIDDEN);

    g_music.browse.drill_back_btn = shelf_ui_button(g_music.browse.drill_hdr,
                                                    SHELF_MARGIN_X, 40,
                                                    SHELF_TOUCH_MIN, SHELF_TOUCH_MIN,
                                                    SHELF_BTN_ICON_CIRCLE, "arrow_back", NULL,
                                                    browse_drill_back_cb, NULL);

    g_music.browse.drill_title = shelf_ui_label(g_music.browse.drill_hdr, "",
                                                SHELF_FONT_TITLE_MD, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(g_music.browse.drill_title, 80, 40);
    lv_obj_set_size(g_music.browse.drill_title, 246, 30);
    lv_label_set_long_mode(g_music.browse.drill_title, LV_LABEL_LONG_MODE_DOTS);

    g_music.browse.drill_count = shelf_ui_label(g_music.browse.drill_hdr, "",
                                                SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_set_pos(g_music.browse.drill_count, 80, 74);
    lv_obj_set_size(g_music.browse.drill_count, 246, 20);

    g_music.browse.drill_play_btn = shelf_ui_button(g_music.browse.drill_hdr, 336, 42, 124, 44,
                                                    SHELF_BTN_FILLED, "play_arrow_fill",
                                                    "全部播放", browse_play_all_cb, NULL);

    /* Unified 52px floating search pill (glides smoothly from y=120 -> y=12 on scroll) */
    g_music.browse.search = shelf_ui_search_bar(g_music.browse.page, 120, "搜索", 64,
                                                browse_search_cb);
    g_music.browse.search_wrap = shelf_ui_search_container(g_music.browse.search);

    /* Wire collapsible floating header controller */
    shelf_collapsible_cfg_t ccfg;
    memset(&ccfg, 0, sizeof(ccfg));
    ccfg.parent = g_music.browse.page;
    ccfg.scroll = g_music.browse.list;
    ccfg.header = g_music.browse.hdr_wrap;
    ccfg.floating_bar = g_music.browse.search_wrap;
    ccfg.collapse_px = 108;
    ccfg.pinned_apron_h = 74;
    ccfg.dark = false;
    ccfg.use_pinned_rim = true;
    ccfg.tap_top_to_scroll = true;
    ccfg.on_change = browse_collapse_cb;
    ccfg.user_data = NULL;
    shelf_ui_collapsible_init(&g_music.browse.collapsible, &ccfg);

    /* Right-edge A-Z / # Pinyin Fast-Scrubber (dynamic bounds updated on collapse & mini) */
    g_music.browse.last_idx_y = 190;
    g_music.browse.last_idx_h = 408;
    shelf_ui_index_bar_create(&g_music.browse.index_bar, g_music.browse.page,
                              190, 408, browse_index_cb, NULL);
    shelf_ui_index_bar_set_visible(&g_music.browse.index_bar, false);
}

void music_browse_apply_theme(void)
{
    if (!g_music.browse.page) return;
    if (g_music.browse.title)
        lv_obj_set_style_text_color(g_music.browse.title, lv_color_hex(SHELF_COL_ON_SURFACE), 0);
    if (g_music.browse.subtitle)
        lv_obj_set_style_text_color(g_music.browse.subtitle,
                                    lv_color_hex(SHELF_COL_ON_SURFACE_VARIANT), 0);
    if (g_music.browse.drill_title)
        lv_obj_set_style_text_color(g_music.browse.drill_title,
                                    lv_color_hex(SHELF_COL_ON_SURFACE), 0);
    if (g_music.browse.drill_count)
        lv_obj_set_style_text_color(g_music.browse.drill_count,
                                    lv_color_hex(SHELF_COL_ON_SURFACE_VARIANT), 0);
    if (g_music.browse.empty)
        lv_obj_set_style_text_color(g_music.browse.empty,
                                    lv_color_hex(SHELF_COL_ON_SURFACE_MUTED), 0);
    if (g_music.browse.collapsible.backdrop &&
        lv_obj_is_valid(g_music.browse.collapsible.backdrop)) {
        lv_obj_set_style_bg_color(g_music.browse.collapsible.backdrop,
                                  lv_color_hex(SHELF_COL_CANVAS), 0);
    }
    if (g_music.browse.search) {
        lv_obj_set_style_text_color(g_music.browse.search,
                                    lv_color_hex(SHELF_COL_ON_SURFACE_MUTED),
                                    LV_PART_TEXTAREA_PLACEHOLDER);
        lv_obj_set_style_border_color(g_music.browse.search,
                                      lv_color_hex(SHELF_COL_PRIMARY), LV_PART_CURSOR);
    }
    if (g_music.browse.rescan_btn) {
        lv_obj_t * ic = lv_obj_get_child(g_music.browse.rescan_btn, 0);
        if (ic && lv_obj_check_type(ic, &lv_image_class))
            lv_obj_set_style_image_recolor(ic, lv_color_hex(SHELF_COL_ON_SURFACE), 0);
    }
    if (g_music.browse.drill_back_btn) {
        lv_obj_t * ic = lv_obj_get_child(g_music.browse.drill_back_btn, 0);
        if (ic && lv_obj_check_type(ic, &lv_image_class))
            lv_obj_set_style_image_recolor(ic, lv_color_hex(SHELF_COL_ON_SURFACE), 0);
    }
    int list_w = g_music.browse.has_index ? MUSIC_LIST_W_INDEX : MUSIC_LIST_W_FULL;
    resize_sec_pool(list_w);
    if (g_music.browse.drill_mode == MUSIC_DRILL_ARTIST &&
        g_music.browse.detail_gallery &&
        lv_obj_is_valid(g_music.browse.detail_gallery)) {
        g_music.browse.detail_gallery_artist[0] = '\0';
        browse_rebuild_detail_gallery();
        snprintf(g_music.browse.detail_gallery_artist,
                 sizeof(g_music.browse.detail_gallery_artist),
                 "%s", g_music.browse.filter_artist);
    }
    if (g_music.browse.tab != MUSIC_NAV_MUSIC) {
        music_browse_render(true);
    }
}
