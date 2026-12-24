#define _GNU_SOURCE
#include "music/music_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

music_ctx_t g_music;

/* ----------------------------------------------------------- shared metadata helpers */

void music_set_font(lv_obj_t * label, lv_font_t * font)
{
    if (label && font) lv_obj_set_style_text_font(label, font, 0);
}

uint32_t music_dark_accent(void)
{
    return shelf_theme_accent_color(shelf_theme_accent_get(), true);
}

int music_alpha_name_cmp(const char * a, const char * b)
{
    int sa = shelf_index_slot_for_char(shelf_pinyin_initial(a));
    int sb = shelf_index_slot_for_char(shelf_pinyin_initial(b));
    if (sa != sb) return sa - sb;
    int c = strcasecmp(a ? a : "", b ? b : "");
    if (c) return c;
    return strcmp(a ? a : "", b ? b : "");
}

const char * music_track_album_artist(const shelf_audio_track_t * t)
{
    if (t->album_artist[0]) return t->album_artist;
    if (t->artist[0]) return t->artist;
    return "未知艺人";
}

const char * music_track_album_name(const shelf_audio_track_t * t)
{
    return t->album[0] ? t->album : "未知专辑";
}

const char * music_track_artist_name(const shelf_audio_track_t * t)
{
    return t->artist[0] ? t->artist : "未知艺人";
}

int music_track_split_artists(const shelf_audio_track_t * t,
                              char out[][SHELF_ARTIST_NAME_MAX])
{
    const char * base = music_track_artist_name(t);
    unsigned seps = shelf_artist_split_artists() ? shelf_artist_separators() : 0;
    int n = seps ? shelf_artist_split_names(base, seps, out, SHELF_ARTIST_PARTS_MAX) : 0;
    if (n <= 0) {
        snprintf(out[0], SHELF_ARTIST_NAME_MAX, "%s", base);
        return 1;
    }
    return n;
}

bool music_track_matches_artist(const shelf_audio_track_t * t, const char * name)
{
    char names[SHELF_ARTIST_PARTS_MAX][SHELF_ARTIST_NAME_MAX];
    int n = music_track_split_artists(t, names);
    for (int i = 0; i < n; i++) {
        if (strcasecmp(names[i], name) == 0) return true;
    }
    return false;
}

void music_primary_artist_name(int id, char * out)
{
    char names[SHELF_ARTIST_PARTS_MAX][SHELF_ARTIST_NAME_MAX];
    music_track_split_artists(&g_music.tracks[id], names);
    snprintf(out, SHELF_ARTIST_NAME_MAX, "%s", names[0]);
}

typedef struct {
    char name[SHELF_ARTIST_NAME_MAX];
    int  track;
} artist_pair_t;

static int artist_pair_cmp(const void * a, const void * b)
{
    const artist_pair_t * x = (const artist_pair_t *) a;
    const artist_pair_t * y = (const artist_pair_t *) b;
    int c = music_alpha_name_cmp(x->name, y->name);
    if (c) return c;
    return x->track - y->track;
}

void music_build_artist_groups(void)
{
    free(g_music.artist_groups);
    g_music.artist_groups = NULL;
    g_music.artist_group_count = 0;
    if (!g_music.tracks || g_music.track_count <= 0) return;

    artist_pair_t * pairs = NULL;
    int pc = 0, cap = 0;
    for (int i = 0; i < g_music.track_count; i++) {
        char names[SHELF_ARTIST_PARTS_MAX][SHELF_ARTIST_NAME_MAX];
        int n = music_track_split_artists(&g_music.tracks[i], names);
        for (int k = 0; k < n; k++) {
            if (pc == cap) {
                int ncap = cap ? cap * 2 : 64;
                artist_pair_t * grown = (artist_pair_t *)
                    realloc(pairs, (size_t) ncap * sizeof(*grown));
                if (!grown) {
                    n = 0;
                    break;
                }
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
        g_music.artist_groups = (music_artist_group_t *)
            malloc((size_t) pc * sizeof(music_artist_group_t));
        if (g_music.artist_groups) {
            int i = 0;
            while (i < pc) {
                int j = i + 1;
                while (j < pc && strcasecmp(pairs[j].name, pairs[i].name) == 0) j++;
                music_artist_group_t * grp =
                    &g_music.artist_groups[g_music.artist_group_count++];
                memset(grp, 0, sizeof(*grp));
                snprintf(grp->name, sizeof(grp->name), "%s", pairs[i].name);
                grp->count = j - i;
                grp->cover_track = pairs[i].track;
                grp->initial = shelf_pinyin_initial(pairs[i].name);

                /* Count distinct albums for this artist (bounded fast pass) */
                const char * seen[32];
                int seen_n = 0;
                for (int m = i; m < j; m++) {
                    const char * al = music_track_album_name(&g_music.tracks[pairs[m].track]);
                    bool dup = false;
                    for (int s = 0; s < seen_n; s++) {
                        if (strcasecmp(seen[s], al) == 0) {
                            dup = true;
                            break;
                        }
                    }
                    if (!dup) {
                        if (seen_n < 32) seen[seen_n] = al;
                        seen_n++;
                    }
                }
                grp->album_count = seen_n;
                i = j;
            }
        }
    }
    free(pairs);
}

/* ----------------------------------------------------------- transport & swipe-deck */

void music_play_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_audio_command("toggle");
    shelf_svc_invalidate_states();
}

void music_prev_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_audio_command("prev");
    shelf_svc_invalidate_states();
}

void music_next_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_audio_command("next");
    shelf_svc_invalidate_states();
}

static const char * mode_next(const char * mode)
{
    if (strcmp(mode, "repeat_all") == 0) return "sequential";
    if (strcmp(mode, "sequential") == 0) return "repeat_one";
    if (strcmp(mode, "repeat_one") == 0) return "shuffle";
    return "repeat_all";
}

void music_mode_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    const char * cur = g_music.last_mode[0] ? g_music.last_mode : "repeat_all";
    shelf_audio_command("set_mode %s", mode_next(cur));
    shelf_svc_invalidate_states();
}

/* Shared swipe-deck peek/commit callbacks for Hero (1), Mini-Player (2), and WPS Cover (3) */
void music_track_deck_peek_cb(shelf_swipe_deck_t * deck, int dir,
                              shelf_swipe_peek_t * out, void * ud)
{
    (void) deck;
    int surface = (int) (intptr_t) ud;
    static char s_title[256];
    static char s_artist[SHELF_ARTIST_LEN];

    if (surface == 3 && g_music.wps_lyrics_mode) {
        out->available = false;
        out->badge = "";
        out->title = "";
        out->subtitle = NULL;
        out->icon = dir > 0 ? "skip_next_fill" : "skip_previous_fill";
        out->accent_color = music_dark_accent();
        return;
    }

    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    bool have = shelf_svc_music_state(&st, false);
    int idx = (dir > 0) ? st.next_track : st.prev_track;
    const char * title = (dir > 0) ? st.next_title : st.prev_title;
    const char * artist = (dir > 0) ? st.next_artist : st.prev_artist;

    bool avail = have && st.state != SHELF_AUDIO_STOPPED && (idx >= 0 || title[0] != '\0');
    out->icon = (dir > 0) ? "skip_next_fill" : "skip_previous_fill";
    out->accent_color = (surface == 2 && !shelf_theme_is_dark())
                        ? SHELF_COL_PRIMARY : music_dark_accent();
    out->available = avail;

    if (avail) {
        snprintf(s_title, sizeof(s_title), "%s", title[0] ? title : "未知曲目");
        snprintf(s_artist, sizeof(s_artist), "%s", artist[0] ? artist : "未知艺人");
        out->badge = (dir > 0) ? "下一首" : "上一首";
        out->title = s_title;
        out->subtitle = s_artist;
    } else {
        out->badge = (dir > 0) ? "下一首" : "上一首";
        out->title = "暂无可切换曲目";
        out->subtitle = NULL;
    }
}

void music_track_deck_commit_cb(shelf_swipe_deck_t * deck, int dir, void * ud)
{
    (void) deck;
    int surface = (int) (intptr_t) ud;
    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    if (shelf_svc_music_state(&st, false)) {
        const char * title = (dir > 0) ? st.next_title : st.prev_title;
        const char * artist = (dir > 0) ? st.next_artist : st.prev_artist;
        if (title[0]) {
            if (surface == 1) music_home_optimistic_meta(title, artist);
            else if (surface == 2) music_mini_optimistic_meta(title, artist);
            else if (surface == 3) music_wps_optimistic_meta(title, artist);
        }
    }
    shelf_audio_command(dir > 0 ? "next" : "prev");
    shelf_svc_invalidate_states();
}

/* ----------------------------------------------------------- scrubber + floating time loupe */

static void set_scrubber_expanded(bool is_wps, bool expanded)
{
    if (is_wps) {
        if (g_music.wps_progress_track) {
            lv_obj_set_y(g_music.wps_progress_track, expanded ? 16 : 18);
            lv_obj_set_height(g_music.wps_progress_track, expanded ? 8 : 4);
            lv_obj_set_style_radius(g_music.wps_progress_track, expanded ? 4 : 2, 0);
        }
        if (g_music.wps_progress_fill) {
            lv_obj_set_height(g_music.wps_progress_fill, expanded ? 8 : 4);
            lv_obj_set_style_radius(g_music.wps_progress_fill, expanded ? 4 : 2, 0);
        }
        if (g_music.wps_progress_knob) {
            int sz = expanded ? 18 : 12;
            lv_obj_set_size(g_music.wps_progress_knob, sz, sz);
            lv_obj_set_y(g_music.wps_progress_knob, expanded ? 11 : 14);
            lv_obj_set_style_radius(g_music.wps_progress_knob, sz / 2, 0);
            lv_obj_set_style_border_width(g_music.wps_progress_knob, expanded ? 2 : 0, 0);
            lv_obj_set_style_border_color(g_music.wps_progress_knob,
                                          lv_color_hex(music_dark_accent()), 0);
        }
    } else {
        if (g_music.home_hero_track) {
            lv_obj_set_y(g_music.home_hero_track, expanded ? 12 : 14);
            lv_obj_set_height(g_music.home_hero_track, expanded ? 8 : 4);
            lv_obj_set_style_radius(g_music.home_hero_track, expanded ? 4 : 2, 0);
        }
        if (g_music.home_hero_progress) {
            lv_obj_set_height(g_music.home_hero_progress, expanded ? 8 : 4);
            lv_obj_set_style_radius(g_music.home_hero_progress, expanded ? 4 : 2, 0);
        }
        if (g_music.home_hero_thumb) {
            int sz = expanded ? 16 : 10;
            lv_obj_set_size(g_music.home_hero_thumb, sz, sz);
            lv_obj_set_y(g_music.home_hero_thumb, expanded ? 8 : 11);
            lv_obj_set_style_radius(g_music.home_hero_thumb, sz / 2, 0);
            lv_obj_set_style_border_width(g_music.home_hero_thumb, expanded ? 2 : 0, 0);
            lv_obj_set_style_border_color(g_music.home_hero_thumb,
                                          lv_color_hex(music_dark_accent()), 0);
        }
    }
}

static void apply_scrub_visual(bool is_wps, int x, int width, uint64_t ms,
                               const lv_area_t * hit_area)
{
    char cur_s[24], dur_s[24], loupe_s[56];
    shelf_audio_format_time(ms, cur_s, sizeof(cur_s));
    shelf_audio_format_time(g_music.duration_ms, dur_s, sizeof(dur_s));
    snprintf(loupe_s, sizeof(loupe_s), "%s / %s", cur_s, dur_s);

    if (is_wps) {
        int pw = (width > 0) ? (x * MUSIC_WPS_PROG_W / width) : 0;
        if (pw < 0) pw = 0;
        if (pw > MUSIC_WPS_PROG_W) pw = MUSIC_WPS_PROG_W;
        if (g_music.wps_progress_fill) lv_obj_set_width(g_music.wps_progress_fill, pw);
        if (g_music.wps_progress_knob) {
            int sz = lv_obj_get_width(g_music.wps_progress_knob);
            int kx = pw - sz / 2;
            if (kx < 0) kx = 0;
            if (kx > MUSIC_WPS_PROG_W - sz) kx = MUSIC_WPS_PROG_W - sz;
            lv_obj_set_x(g_music.wps_progress_knob, kx);
        }
        if (g_music.wps_elapsed) lv_label_set_text(g_music.wps_elapsed, cur_s);
        g_music.wps_last_pw = pw;
        g_music.wps_last_pos_sec = ms / 1000u;

        if (hit_area) {
            shelf_ui_drag_bubble_show(&g_music.wps_loupe,
                                      hit_area->x1 + x, hit_area->y1 + 18,
                                      loupe_s, NULL, SHELF_DARK_ON_SURFACE);
        }
    } else {
        int pw = (width > 0) ? (x * MUSIC_HOME_HERO_PROG_W / width) : 0;
        if (pw < 0) pw = 0;
        if (pw > MUSIC_HOME_HERO_PROG_W) pw = MUSIC_HOME_HERO_PROG_W;
        if (g_music.home_hero_progress) lv_obj_set_width(g_music.home_hero_progress, pw);
        if (g_music.home_hero_thumb) {
            int sz = lv_obj_get_width(g_music.home_hero_thumb);
            int kx = pw - sz / 2;
            if (kx < 0) kx = 0;
            if (kx > MUSIC_HOME_HERO_PROG_W - sz) kx = MUSIC_HOME_HERO_PROG_W - sz;
            lv_obj_set_x(g_music.home_hero_thumb, kx);
        }
        if (g_music.home_hero_time) lv_label_set_text(g_music.home_hero_time, cur_s);
        g_music.home_last_prog_w = pw;
        g_music.home_last_time_sec = ms / 1000u;

        if (hit_area) {
            shelf_ui_drag_bubble_show(&g_music.hero_loupe,
                                      hit_area->x1 + x, hit_area->y1 + 14,
                                      loupe_s, NULL, SHELF_COL_INK_PILL);
        }
    }
}

static void progress_scrub_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    lv_event_code_t code = lv_event_get_code(e);
    bool is_wps = (lv_event_get_user_data(e) != NULL);

    if (code == LV_EVENT_PRESS_LOST) {
        if (g_music.scrub_active && g_music.scrub_is_wps == is_wps) {
            g_music.scrub_active = false;
            set_scrubber_expanded(is_wps, false);
            shelf_ui_drag_bubble_hide(is_wps ? &g_music.wps_loupe : &g_music.hero_loupe, true);
        }
        return;
    }
    if (g_music.duration_ms == 0 || g_music.last_state == SHELF_AUDIO_STOPPED) {
        g_music.scrub_active = false;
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
        uint64_t ms = g_music.duration_ms * (uint64_t) x / (uint64_t) width;

        if (!g_music.scrub_active) set_scrubber_expanded(is_wps, true);
        g_music.scrub_active = true;
        g_music.scrub_is_wps = is_wps;
        g_music.scrub_ms = ms;
        apply_scrub_visual(is_wps, x, width, ms, &area);
    } else if (code == LV_EVENT_RELEASED) {
        if (g_music.scrub_active && g_music.scrub_is_wps == is_wps) {
            uint64_t target = g_music.scrub_ms;
            g_music.scrub_active = false;
            set_scrubber_expanded(is_wps, false);
            shelf_ui_drag_bubble_hide(is_wps ? &g_music.wps_loupe : &g_music.hero_loupe, true);
            shelf_audio_command("seek %llu", (unsigned long long) target);
            shelf_svc_invalidate_states();
        }
    }
}

void music_bind_scrubber(lv_obj_t * hit, bool is_wps)
{
    void * ud = is_wps ? (void *) (intptr_t) 1 : NULL;
    lv_obj_add_flag(hit, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(hit, LV_OBJ_FLAG_GESTURE_BUBBLE | LV_OBJ_FLAG_SCROLL_CHAIN);
    lv_obj_add_event_cb(hit, progress_scrub_cb, LV_EVENT_PRESSED, ud);
    lv_obj_add_event_cb(hit, progress_scrub_cb, LV_EVENT_PRESSING, ud);
    lv_obj_add_event_cb(hit, progress_scrub_cb, LV_EVENT_RELEASED, ud);
    lv_obj_add_event_cb(hit, progress_scrub_cb, LV_EVENT_PRESS_LOST, ud);
}

/* ----------------------------------------------------------- scan pill & list loader */

static void build_scan_pill(lv_obj_t * parent)
{
    g_music.scan_pill = shelf_ui_box(parent, 0, 14, LV_SIZE_CONTENT, 28);
    lv_obj_clear_flag(g_music.scan_pill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_music.scan_pill,
                              lv_color_hex(SHELF_COL_PRIMARY_CONTAINER), 0);
    lv_obj_set_style_bg_opa(g_music.scan_pill, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_music.scan_pill, 1, 0);
    lv_obj_set_style_border_color(g_music.scan_pill, lv_color_hex(SHELF_COL_PRIMARY), 0);
    lv_obj_set_style_radius(g_music.scan_pill, SHELF_RAD_PILL, 0);
    lv_obj_set_style_pad_hor(g_music.scan_pill, 12, 0);
    lv_obj_set_style_pad_ver(g_music.scan_pill, 4, 0);
    lv_obj_set_flex_flow(g_music.scan_pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_music.scan_pill, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g_music.scan_pill, 6, 0);

    g_music.scan_pill_icon = shelf_ui_icon(g_music.scan_pill, "refresh", 0, 0, 14,
                                           SHELF_COL_PRIMARY);
    g_music.scan_pill_lbl = shelf_ui_label(g_music.scan_pill, "扫描曲库…",
                                           SHELF_FONT_CAPTION,
                                           SHELF_COL_ON_PRIMARY_CONTAINER);
    lv_obj_align(g_music.scan_pill, LV_ALIGN_TOP_MID, 0, 14);
    lv_obj_add_flag(g_music.scan_pill, LV_OBJ_FLAG_HIDDEN);
}

static void update_scan_pill(const shelf_audio_state_t * st)
{
    if (!g_music.scan_pill || !g_music.scan_pill_lbl) return;
    bool scanning = st && st->scanning;
    if (scanning) {
        int found = st->scan_found > 0 ? st->scan_found : st->total;
        if (!g_music.scan_pill_shown || found != g_music.scan_last_found) {
            g_music.scan_last_found = found;
            g_music.scan_pill_shown = true;
            char buf[64];
            if (found > 0) snprintf(buf, sizeof(buf), "扫描曲库 · 已索引 %d 首", found);
            else snprintf(buf, sizeof(buf), "扫描曲库中…");
            lv_label_set_text(g_music.scan_pill_lbl, buf);
            lv_obj_remove_flag(g_music.scan_pill, LV_OBJ_FLAG_HIDDEN);
            lv_obj_align(g_music.scan_pill, LV_ALIGN_TOP_MID, 0, 14);
            lv_obj_move_foreground(g_music.scan_pill);
        }
    } else if (g_music.scan_pill_shown) {
        g_music.scan_pill_shown = false;
        g_music.scan_last_found = -1;
        lv_obj_add_flag(g_music.scan_pill, LV_OBJ_FLAG_HIDDEN);
    }
}

static void try_load_list(void)
{
    if (!g_music.home_page) return;
    if (g_music.list_state == 2 || g_music.list_state == 3) return;
    if (access(SHELFD_LIST, F_OK) != 0) {
        g_music.list_state = 1;
        return;
    }

    shelf_audio_track_t * tracks = NULL;
    int count = 0;
    shelf_audio_read_list(&tracks, &count);
    music_cover_lru_cancel_pending();
    if (count <= 0) {
        shelf_audio_free_list(tracks, count);
        shelf_audio_free_list(g_music.tracks, g_music.track_count);
        g_music.tracks = NULL;
        g_music.track_count = 0;
        g_music.loaded_total = 0;
        g_music.list_state = 2;
        music_build_artist_groups();
        music_home_build_rows();
        music_browse_filter();
        shelf_log("music UI: playlist is empty");
        return;
    }

    shelf_audio_free_list(g_music.tracks, g_music.track_count);
    g_music.tracks = tracks;
    g_music.track_count = count;
    g_music.loaded_total = count;
    g_music.list_state = 3;
    shelf_log("music UI: loaded %d tracks", count);
    music_build_artist_groups();
    music_home_build_rows();
    music_browse_filter();
}

/* ----------------------------------------------------------- back handler & theme listener */

static bool music_back_handler(void)
{
    if (g_music.track_detail_modal) {
        music_track_detail_close();
        return true;
    }
    if (g_music.track_sheet) {
        music_track_sheet_close();
        return true;
    }
    if (g_music.sleep_sheet) {
        music_sleep_sheet_close();
        return true;
    }
    if (g_music.signal_sheet) {
        music_signal_sheet_close();
        return true;
    }
    if (g_music.queue_confirm) {
        lv_obj_delete(g_music.queue_confirm);
        g_music.queue_confirm = NULL;
        return true;
    }
    if (g_music.queue_sheet_open) {
        music_queue_close();
        return true;
    }
    if (g_music.wps_open) {
        music_wps_close();
        return true;
    }
    if (g_music.browse.tab != MUSIC_NAV_MUSIC && music_browse_is_drilled()) {
        music_browse_pop_drill();
        return true;
    }
    if (g_music.browse.tab != MUSIC_NAV_MUSIC) {
        music_browse_select(MUSIC_NAV_MUSIC);
        return true;
    }
    return false;
}

static void music_theme_changed_cb(void * ud)
{
    (void) ud;
    if (!g_music.home_page) return;
    if (g_music.scan_pill) {
        lv_obj_set_style_bg_color(g_music.scan_pill,
                                  lv_color_hex(SHELF_COL_PRIMARY_CONTAINER), 0);
        lv_obj_set_style_border_color(g_music.scan_pill,
                                      lv_color_hex(SHELF_COL_PRIMARY), 0);
    }
    if (g_music.scan_pill_icon) {
        lv_obj_set_style_image_recolor(g_music.scan_pill_icon,
                                       lv_color_hex(SHELF_COL_PRIMARY), 0);
    }
    if (g_music.scan_pill_lbl) {
        lv_obj_set_style_text_color(g_music.scan_pill_lbl,
                                    lv_color_hex(SHELF_COL_ON_PRIMARY_CONTAINER), 0);
    }
    music_home_apply_theme();
    music_browse_apply_theme();
    music_wps_apply_theme();
    music_queue_apply_theme();
    shelf_music_ui_update();
}

/* ----------------------------------------------------------- public lifecycle */

void shelf_music_ui_build(lv_obj_t * parent, const shelf_app_t * app)
{
    (void) app;
    shelf_artist_config_load();
    shelf_music_ui_reset();

    g_music.parent_page = parent;
    music_home_build(parent);
    build_scan_pill(g_music.home_page);
    music_wps_build();
    music_queue_build();

    shelf_svc_set_back_handler(music_back_handler);
    shelf_svc_add_theme_listener(music_theme_changed_cb, NULL);

    try_load_list();
    shelf_music_ui_update();
}

void shelf_music_ui_reset(void)
{
    shelf_svc_set_back_handler(NULL);
    shelf_svc_remove_theme_listener(music_theme_changed_cb, NULL);

    music_wps_reset_runtime();
    music_cover_lru_clear();
    music_cover_free_active();
    music_lyrics_clear();

    shelf_audio_free_list(g_music.tracks, g_music.track_count);
    free(g_music.artist_groups);
    free(g_music.browse.matches);
    free(g_music.browse.entries);
    free(g_music.queue_items);

    memset(&g_music, 0, sizeof(g_music));
    g_music.highlight = -1;
    g_music.last_state = -1;
    g_music.home_current = -1;
    g_music.home_playing = -1;
    g_music.home_last_shuffled = -1;
    g_music.home_last_prog_w = -1;
    g_music.home_last_time_sec = (uint64_t) -1;
    g_music.scan_last_found = -1;
    g_music.mini_last_track = -2;
    g_music.mini_last_playing = -1;
    g_music.mini_last_pw = -1;
    g_music.browse.last_sy = -1;
    g_music.wps_last_hires = -1;
    g_music.wps_last_pw = -1;
    g_music.wps_last_pos_sec = (uint64_t) -1;
    g_music.wps_last_dur_sec = (uint64_t) -1;
    g_music.wps_last_playing = -1;
    g_music.wps_last_lyr_active = -3;
    g_music.wps_last_lyr_count = -1;
    g_music.wps_last_lyr_stopped = -1;
    g_music.wps_last_sleep_on = -1;
    g_music.queue_first = -1;
    g_music.queue_last_count = -1;
    g_music.queue_last_qpos = -1;
    g_music.queue_last_state = -1;
    g_music.queue_last_track = -1;
    g_music.track_sheet_idx = -1;
#ifdef HOST_PREVIEW
    g_music.preview_style = -1;
#endif
}

void shelf_music_ui_update(void)
{
    if (!g_music.home_page) return;

    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    bool have = shelf_svc_music_state(&st, false);

    if (have) {
        update_scan_pill(&st);
        if (g_music.was_scanning && !st.scanning) {
            g_music.list_state = 0;
            try_load_list();
            char msg[64];
            snprintf(msg, sizeof(msg), "曲库已更新 · 共 %d 首", g_music.track_count);
            shelf_svc_toast(msg);
        } else if (!st.scanning && st.total != g_music.loaded_total &&
                   (g_music.list_state == 2 || g_music.list_state == 3)) {
            g_music.list_state = 0;
            try_load_list();
        }
        g_music.was_scanning = st.scanning;
    } else {
        update_scan_pill(NULL);
    }

    try_load_list();

    if (!have) {
        g_music.duration_ms = 0;
        g_music.last_state = SHELF_AUDIO_STOPPED;
        music_cover_update(NULL);
        music_home_update_hero(NULL, false);
        music_mini_update(NULL, false);
        return;
    }

    g_music.duration_ms = st.duration_ms;
    g_music.last_state = st.state;
    if (st.mode[0] && strcmp(st.mode, g_music.last_mode) != 0) {
        snprintf(g_music.last_mode, sizeof(g_music.last_mode), "%s", st.mode);
    }

    const char * cur_path = NULL;
    if (st.state != SHELF_AUDIO_STOPPED && st.track >= 0 &&
        st.track < g_music.track_count && g_music.tracks) {
        cur_path = g_music.tracks[st.track].path;
    }
    music_lyrics_load_for(cur_path, st.title);
    music_cover_update(cur_path);

    bool have_track = (cur_path != NULL);
    music_home_update_hero(&st, have_track);
    music_mini_update(&st, have_track);
    if (g_music.wps_open) music_wps_update(&st, have_track);
    if (g_music.queue_sheet_open) {
        if (st.queue != g_music.queue_last_count || st.qpos != g_music.queue_last_qpos ||
            st.track != g_music.queue_last_track || st.state != g_music.queue_last_state) {
            music_queue_refresh();
        }
    }

    int want_highlight = (st.state == SHELF_AUDIO_STOPPED) ? -1 : st.track;
    if (want_highlight >= g_music.track_count) want_highlight = -1;
    if (want_highlight != g_music.highlight) {
        g_music.highlight = want_highlight;
        if (g_music.browse.tab != MUSIC_NAV_MUSIC && g_music.home_page &&
            g_music.browse.page &&
            !lv_obj_has_flag(g_music.home_page, LV_OBJ_FLAG_HIDDEN) &&
            !lv_obj_has_flag(g_music.browse.page, LV_OBJ_FLAG_HIDDEN)) {
            music_browse_render(true);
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

/* ----------------------------------------------------------- HOST_PREVIEW hooks */
#ifdef HOST_PREVIEW
void shelf_music_ui_preview_home_scroll(int y)
{
    if (!g_music.home_scroll) return;
    lv_obj_scroll_to_y(g_music.home_scroll, y, LV_ANIM_OFF);
    lv_obj_send_event(g_music.home_scroll, LV_EVENT_SCROLL, NULL);
    shelf_log("music UI: preview home scroll y=%d appbar=%d",
              (int) lv_obj_get_scroll_y(g_music.home_scroll),
              g_music.home_appbar_shown ? 1 : 0);
}

void shelf_music_ui_preview_scroll(int y)
{
    if (g_music.browse.tab == MUSIC_NAV_MUSIC) music_browse_select(MUSIC_NAV_LIBRARY);
    if (!g_music.browse.list) return;
    lv_obj_scroll_to_y(g_music.browse.list, y, LV_ANIM_OFF);
    shelf_ui_collapsible_sync(&g_music.browse.collapsible);
    music_browse_render(true);
    shelf_log("music UI: preview scroll y=%d", (int) lv_obj_get_scroll_y(g_music.browse.list));
}

void shelf_music_ui_preview_style(int style)
{
    g_music.preview_style = style;
}

void shelf_music_ui_preview_list(void)
{
    music_browse_select(MUSIC_NAV_LIBRARY);
    shelf_music_ui_update();
}

void shelf_music_ui_preview_wps(void)
{
    music_wps_open();
}

void shelf_music_ui_preview_wps_lyrics(void)
{
    if (!g_music.wps_open) music_wps_open();
    music_wps_set_lyrics_mode(true, false);
}

void shelf_music_ui_preview_wps_layout(int layout)
{
    g_music.wps_layout = layout;
    if (g_music.wps_root) music_wps_set_lyrics_mode(g_music.wps_lyrics_mode, false);
}

void shelf_music_ui_preview_queue(void)
{
    music_queue_open();
}

void shelf_music_ui_preview_browse_scroll(int y)
{
    if (g_music.browse.tab == MUSIC_NAV_MUSIC) music_browse_select(MUSIC_NAV_LIBRARY);
    if (!g_music.browse.list) return;
    lv_obj_scroll_to_y(g_music.browse.list, y, LV_ANIM_OFF);
    shelf_ui_collapsible_sync(&g_music.browse.collapsible);
    music_browse_render(true);
}

void shelf_music_ui_preview_hero_peek(int dx)
{
    if (g_music.browse.tab != MUSIC_NAV_MUSIC) music_browse_select(MUSIC_NAV_MUSIC);
    shelf_ui_swipe_deck_preview_offset(&g_music.hero_deck, dx);
}

void shelf_music_ui_preview_mini_peek(int dx)
{
    if (g_music.browse.tab == MUSIC_NAV_MUSIC) music_browse_select(MUSIC_NAV_LIBRARY);
    shelf_music_ui_update();
    shelf_ui_swipe_deck_preview_offset(&g_music.mini_deck, dx);
}

void shelf_music_ui_preview_wps_peek(int dx)
{
    if (!g_music.wps_open) music_wps_open();
    music_wps_set_lyrics_mode(false, false);
    shelf_ui_swipe_deck_preview_offset(&g_music.wps_deck, dx);
}

void shelf_music_ui_preview_artist_detail(int artist_idx)
{
    try_load_list();
    if (!g_music.artist_groups || g_music.artist_group_count <= 0) {
        music_browse_select(MUSIC_NAV_ARTISTS);
        return;
    }
    if (artist_idx < 0 || artist_idx >= g_music.artist_group_count) artist_idx = 0;
    music_browse_open_artist(g_music.artist_groups[artist_idx].name);
}
#endif
