#define _GNU_SOURCE
#include "music/music_internal.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

/* ----------------------------------------------------------- recents & favorites */

static bool save_recent(void)
{
    char path[768], tmp[780];
    if (!shelf_storage_app_file("music", "recent.txt", path, sizeof(path))) return false;
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE * f = fopen(tmp, "w");
    if (!f) return false;
    for (int i = 0; i < MUSIC_HOME_ITEMS && g_music.recent[i][0]; i++)
        fprintf(f, "%s\n", g_music.recent[i]);
    bool ok = !ferror(f);
    if (fclose(f) == 0 && ok && rename(tmp, path) == 0) return true;
    unlink(tmp);
    return false;
}

static void load_recent(void)
{
    memset(g_music.recent, 0, sizeof(g_music.recent));
    char path[768];
    if (!shelf_storage_app_file("music", "recent.txt", path, sizeof(path))) return;
    FILE * f = fopen(path, "r");
    if (!f) return;
    char line[SHELF_AUDIO_PATH_LEN + 2];
    int i = 0;
    while (i < MUSIC_HOME_ITEMS && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (!line[0]) continue;
        if (strlen(line) >= sizeof(g_music.recent[i])) continue;
        snprintf(g_music.recent[i], sizeof(g_music.recent[i]), "%s", line);
        i++;
    }
    fclose(f);
}

static bool remember_track(int id)
{
    if (!g_music.tracks || id < 0 || id >= g_music.track_count) return false;
    const char * path = g_music.tracks[id].path;
    if (!strcmp(path, g_music.recent[0])) return false;
    int i = 1;
    while (i < MUSIC_HOME_ITEMS - 1 && strcmp(path, g_music.recent[i])) i++;
    memmove(g_music.recent + 1, g_music.recent, (size_t) i * sizeof(g_music.recent[0]));
    snprintf(g_music.recent[0], sizeof(g_music.recent[0]), "%s", path);
    if (!save_recent()) shelf_log("music: unable to save recent tracks");
    return true;
}

bool music_artist_favorite(const char * artist, bool toggle)
{
    if (!artist || !artist[0]) return false;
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

void music_home_sync_like_icon(bool liked)
{
    if (!g_music.home_like) return;
    shelf_icon_set(g_music.home_like, liked ? "thumb_up_fill" : "thumb_up");
    lv_obj_set_style_image_recolor(g_music.home_like,
        lv_color_hex(liked ? music_dark_accent() : SHELF_DARK_ON_SURFACE), 0);
}

static void home_like_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (!g_music.tracks || g_music.home_current < 0 ||
        g_music.home_current >= g_music.track_count ||
        !g_music.tracks[g_music.home_current].artist[0])
        return;
    char artist[SHELF_ARTIST_NAME_MAX];
    music_primary_artist_name(g_music.home_current, artist);
    bool liked = music_artist_favorite(artist, true);
    music_home_sync_like_icon(liked);
    music_home_build_rows();
}

/* ----------------------------------------------------------- home card collection */

static void home_collect_cards(void)
{
    char path[768], name[SHELF_ARTIST_NAME_MAX + 2];
    FILE * favorites = g_music.track_count &&
                       shelf_storage_app_file("music", "artists.txt", path, sizeof(path))
                       ? fopen(path, "r") : NULL;
    while (favorites && g_music.home_artist_count < MUSIC_HOME_ITEMS &&
           fgets(name, sizeof(name), favorites)) {
        name[strcspn(name, "\r\n")] = '\0';
        for (int i = 0; i < g_music.track_count; i++) {
            if (!music_track_matches_artist(&g_music.tracks[i], name)) continue;
            g_music.artist_tracks[g_music.home_artist_count] = i;
            snprintf(g_music.home_artist_names[g_music.home_artist_count++],
                     SHELF_ARTIST_NAME_MAX, "%.*s", SHELF_ARTIST_NAME_MAX - 1, name);
            break;
        }
    }
    if (favorites) fclose(favorites);
    if (g_music.artist_heading)
        lv_label_set_text(g_music.artist_heading,
                          g_music.home_artist_count ? "喜欢的艺人" : "常听艺人");
    if (!g_music.home_artist_count) {
        for (int i = 0; i < g_music.track_count && g_music.home_artist_count < MUSIC_HOME_ITEMS; i++) {
            music_primary_artist_name(i, name);
            int j = 0;
            while (j < g_music.home_artist_count &&
                   strcasecmp(g_music.home_artist_names[j], name)) j++;
            if (j < g_music.home_artist_count) continue;
            g_music.artist_tracks[j] = i;
            strcpy(g_music.home_artist_names[g_music.home_artist_count++], name);
        }
    }

    int recent_count = 0;
    for (int j = 0; j < MUSIC_HOME_ITEMS && g_music.recent[j][0]; j++) {
        for (int i = 0; i < g_music.track_count; i++) {
            if (strcmp(g_music.tracks[i].path, g_music.recent[j])) continue;
            int slot = g_music.home_album_count++;
            g_music.album_tracks[slot] = i;
            g_music.home_album_is_recent[slot] = true;
            snprintf(g_music.home_album_names[slot], sizeof(g_music.home_album_names[slot]),
                     "%s", music_track_album_name(&g_music.tracks[i]));
            snprintf(g_music.home_album_artists[slot], sizeof(g_music.home_album_artists[slot]),
                     "%s", music_track_album_artist(&g_music.tracks[i]));
            recent_count++;
            break;
        }
    }
    g_music.showing_recent = (recent_count > 0);
    if (g_music.album_heading)
        lv_label_set_text(g_music.album_heading, g_music.showing_recent ? "最近播放" : "专辑");
    if (recent_count >= 3) return;

    /* When recent_count < 3 (including 0), pad remaining carousel slots with distinct albums */
    for (int i = 0; i < g_music.track_count && g_music.home_album_count < MUSIC_HOME_ITEMS; i++) {
        const char * al = music_track_album_name(&g_music.tracks[i]);
        const char * ar = music_track_album_artist(&g_music.tracks[i]);
        int j = 0;
        while (j < g_music.home_album_count &&
               (strcasecmp(g_music.home_album_names[j], al) ||
                strcasecmp(g_music.home_album_artists[j], ar))) j++;
        if (j < g_music.home_album_count) continue;
        g_music.album_tracks[j] = i;
        g_music.home_album_is_recent[j] = false;
        snprintf(g_music.home_album_names[j], sizeof(g_music.home_album_names[j]), "%s", al);
        snprintf(g_music.home_album_artists[j], sizeof(g_music.home_album_artists[j]), "%s", ar);
        g_music.home_album_count++;
    }
}

static void home_album_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_music.home_album_count) return;
    if (g_music.home_album_is_recent[idx]) {
        if (g_music.tracks && g_music.album_tracks[idx] >= 0 &&
            g_music.album_tracks[idx] < g_music.track_count) {
            shelf_audio_command("play %d", g_music.album_tracks[idx]);
            shelf_svc_invalidate_states();
        }
        return;
    }
    music_browse_open_album(g_music.home_album_names[idx], g_music.home_album_artists[idx]);
}

static void home_artist_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = (int) (intptr_t) lv_event_get_user_data(e);
    if (idx < 0 || idx >= g_music.home_artist_count) return;
    music_browse_open_artist(g_music.home_artist_names[idx]);
}

/* ----------------------------------------------------------- Editorial Home & Hero */

static lv_obj_t * home_hscroll(lv_obj_t * parent, int y, int h)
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
    lv_obj_set_style_bg_color(b, lv_color_hex(SHELF_DARK_ON_SURFACE), 0);
    lv_obj_set_style_bg_opa(b, 0, 0);
    lv_obj_set_style_bg_opa(b, 28, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_radius(b, 22, 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_t * ic = shelf_ui_icon(b, icon, 0, 0, 22, SHELF_DARK_ON_SURFACE);
    lv_obj_center(ic);
    return ic;
}

void music_home_nav_scroll_top(void)
{
    if (g_music.home_scroll) lv_obj_scroll_to_y(g_music.home_scroll, 0, LV_ANIM_ON);
}

static void home_nav_home_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    music_home_nav_scroll_top();
}

static void home_hero_shuffle_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    shelf_svc_music_state(&st, false);
    const char * mode = st.mode[0] ? st.mode : "repeat_all";
    shelf_audio_command("set_mode %s",
                        strcmp(mode, "shuffle") == 0 ? "repeat_all" : "shuffle");
    shelf_svc_invalidate_states();
}

static void home_hero_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (shelf_ui_swipe_deck_consumed(&g_music.hero_deck)) return;
    music_wps_open();
}

static void home_appbar_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    music_wps_open();
}

static void mini_bar_clicked_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (shelf_ui_swipe_deck_consumed(&g_music.mini_deck)) return;
    music_wps_open();
}

static void browse_nav_cb(lv_event_t * e)
{
    int tab = (int) (intptr_t) lv_event_get_user_data(e);
    if (tab < 0 || tab >= MUSIC_NAV_COUNT) return;
    if (tab == MUSIC_NAV_MUSIC && g_music.browse.tab == tab) {
        music_home_nav_scroll_top();
    } else {
        music_browse_select(tab);
    }
}

void music_home_sync_cover(void)
{
    if (!g_music.home_hero_img) return;
    char key[832];
    key[0] = '\0';
    if (g_music.cover_valid && g_music.cover_track[0]) {
        snprintf(key, sizeof(key), "1|%s", g_music.cover_track);
    }
    if (strcmp(key, g_music.home_hero_cover_key) == 0) return;

    if (key[0]) {
        if (g_music.hero_cover_pixels) {
            lv_image_set_src(g_music.home_hero_img, &g_music.hero_cover_dsc);
        } else if (g_music.cover_pixels) {
            lv_image_set_src(g_music.home_hero_img, &g_music.cover_dsc);
        }
        lv_obj_remove_flag(g_music.home_hero_img, LV_OBJ_FLAG_HIDDEN);
        if (g_music.home_hero_vinyl.root)
            lv_obj_add_flag(g_music.home_hero_vinyl.root, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(g_music.home_hero_img, LV_OBJ_FLAG_HIDDEN);
        if (g_music.home_hero_vinyl.root)
            lv_obj_remove_flag(g_music.home_hero_vinyl.root, LV_OBJ_FLAG_HIDDEN);
    }
    snprintf(g_music.home_hero_cover_key, sizeof(g_music.home_hero_cover_key), "%s", key);
}

void music_home_optimistic_meta(const char * title, const char * artist)
{
    if (title && title[0] && g_music.home_hero_title) {
        lv_label_set_text(g_music.home_hero_title, title);
    }
    if (artist && artist[0] && g_music.home_hero_artist) {
        lv_label_set_text(g_music.home_hero_artist, artist);
    }
}

void music_mini_optimistic_meta(const char * title, const char * artist)
{
    if (title && title[0] && g_music.mini_title) {
        lv_label_set_text(g_music.mini_title, title);
    }
    if (artist && artist[0] && g_music.mini_artist) {
        lv_label_set_text(g_music.mini_artist, artist);
    }
}

static void home_style_hero_surface(void)
{
    if (!g_music.home_hero) return;
    bool dark = shelf_theme_is_dark();
    uint32_t bg = dark ? SHELF_COL_SURFACE_CARD : SHELF_DARK_SURFACE_LOW;
    uint32_t border = dark ? SHELF_COL_OUTLINE_SUBTLE : SHELF_DARK_OUTLINE;
    uint32_t pill_bg = dark ? SHELF_COL_SURFACE_LOW : SHELF_DARK_SURFACE;

    lv_obj_set_style_bg_color(g_music.home_hero, lv_color_hex(bg), 0);
    lv_obj_set_style_border_color(g_music.home_hero, lv_color_hex(border), 0);
    if (g_music.home_hero_cover) {
        lv_obj_set_style_border_color(g_music.home_hero_cover, lv_color_hex(border), 0);
    }
    if (g_music.home_hero_pill) {
        lv_obj_set_style_bg_color(g_music.home_hero_pill, lv_color_hex(pill_bg), 0);
    }
}

static void home_build_hero(lv_obj_t * parent)
{
    /* Editorial Hero Card: Warm Obsidian on light themes, theme surface_card on dark themes */
    g_music.home_hero = shelf_ui_box(parent, MUSIC_HOME_HERO_X, MUSIC_HOME_HERO_Y,
                                     MUSIC_HOME_HERO_W, MUSIC_HOME_HERO_H);
    lv_obj_add_flag(g_music.home_hero, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(g_music.home_hero, SHELF_RAD_XL, 0);
    lv_obj_set_style_clip_corner(g_music.home_hero, true, 0);
    lv_obj_set_style_bg_opa(g_music.home_hero, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_music.home_hero, 1, 0);
    lv_obj_add_event_cb(g_music.home_hero, home_hero_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);

    /* Left crisp square cover container (112x112, r=16) */
    g_music.home_hero_cover = shelf_ui_box(g_music.home_hero, 16, 16,
                                           MUSIC_HOME_HERO_ART_SZ, MUSIC_HOME_HERO_ART_SZ);
    lv_obj_clear_flag(g_music.home_hero_cover, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(g_music.home_hero_cover, SHELF_RAD_MD, 0);
    lv_obj_set_style_clip_corner(g_music.home_hero_cover, true, 0);
    lv_obj_set_style_border_width(g_music.home_hero_cover, 1, 0);

    music_vinyl_create(&g_music.home_hero_vinyl, g_music.home_hero_cover, MUSIC_HOME_HERO_ART_SZ);

    g_music.home_hero_img = lv_image_create(g_music.home_hero_cover);
    lv_obj_clear_flag(g_music.home_hero_img, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(g_music.home_hero_img, 0, 0);
    lv_obj_set_size(g_music.home_hero_img, MUSIC_HOME_HERO_ART_SZ, MUSIC_HOME_HERO_ART_SZ);
    lv_image_set_inner_align(g_music.home_hero_img, LV_IMAGE_ALIGN_COVER);
    lv_obj_add_flag(g_music.home_hero_img, LV_OBJ_FLAG_HIDDEN);

    /* Right metadata: status badge + title + artist */
    lv_obj_t * live_pill = shelf_ui_box(g_music.home_hero, 142, 16, LV_SIZE_CONTENT, 22);
    g_music.home_hero_pill = live_pill;
    lv_obj_clear_flag(live_pill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(live_pill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(live_pill, SHELF_RAD_PILL, 0);
    lv_obj_set_style_pad_hor(live_pill, 9, 0);
    lv_obj_set_style_pad_ver(live_pill, 3, 0);
    lv_obj_set_flex_flow(live_pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(live_pill, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(live_pill, 6, 0);
    home_style_hero_surface();

    g_music.home_hero_badge_dot = shelf_ui_box(live_pill, 0, 0, 6, 6);
    lv_obj_set_style_radius(g_music.home_hero_badge_dot, 3, 0);
    lv_obj_set_style_bg_color(g_music.home_hero_badge_dot, lv_color_hex(SHELF_DARK_ON_MUTED), 0);
    lv_obj_set_style_bg_opa(g_music.home_hero_badge_dot, LV_OPA_COVER, 0);
    g_music.home_hero_badge_lbl = shelf_ui_label(live_pill, "待机", SHELF_FONT_CAPTION,
                                                 SHELF_DARK_ON_VARIANT);

    g_music.home_hero_title = shelf_ui_label(g_music.home_hero, "暂无播放",
                                             SHELF_FONT_BODY_LG, SHELF_DARK_ON_SURFACE);
    lv_label_set_long_mode(g_music.home_hero_title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(g_music.home_hero_title, 142, 46);
    lv_obj_set_size(g_music.home_hero_title, 208, 26);

    g_music.home_hero_artist = shelf_ui_label(g_music.home_hero, "从曲库选择音乐",
                                              SHELF_FONT_BODY, SHELF_DARK_ON_VARIANT);
    lv_label_set_long_mode(g_music.home_hero_artist, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(g_music.home_hero_artist, 142, 74);
    lv_obj_set_size(g_music.home_hero_artist, 208, 20);

    /* Accent Play/Pause pill CTA (64x52) */
    g_music.home_hero_play_btn = shelf_ui_box(g_music.home_hero, 360, 40, 64, 52);
    lv_obj_add_flag(g_music.home_hero_play_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_music.home_hero_play_btn, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_bg_color(g_music.home_hero_play_btn, lv_color_hex(SHELF_COL_PRIMARY), 0);
    lv_obj_set_style_bg_opa(g_music.home_hero_play_btn, LV_OPA_COVER, 0);
    lv_obj_add_style(g_music.home_hero_play_btn, &g_shelf_styles.pressed_primary, LV_STATE_PRESSED);
    lv_obj_set_style_radius(g_music.home_hero_play_btn, 18, 0);
    shelf_ui_add_tactile(g_music.home_hero_play_btn, SHELF_TACTILE_NUDGE);
    lv_obj_add_event_cb(g_music.home_hero_play_btn, music_play_clicked_cb,
                        LV_EVENT_SHORT_CLICKED, NULL);
    g_music.home_hero_play_icon = shelf_ui_icon(g_music.home_hero_play_btn,
                                                "play_arrow_fill", 19, 13, 26,
                                                SHELF_COL_ON_PRIMARY);

    /* Continuous drag scrubber + floating time loupe */
    lv_obj_t * hit = shelf_ui_box(g_music.home_hero, 142, 98, MUSIC_HOME_HERO_PROG_W, 32);
    music_bind_scrubber(hit, false);

    g_music.home_hero_track = shelf_ui_box(hit, 0, 14, MUSIC_HOME_HERO_PROG_W, 4);
    lv_obj_clear_flag(g_music.home_hero_track, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_music.home_hero_track, lv_color_hex(SHELF_DARK_SURFACE_HIGH), 0);
    lv_obj_set_style_bg_opa(g_music.home_hero_track, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_music.home_hero_track, 2, 0);

    g_music.home_hero_progress = shelf_ui_box(g_music.home_hero_track, 0, 0, 0, 4);
    lv_obj_clear_flag(g_music.home_hero_progress, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_music.home_hero_progress, lv_color_hex(music_dark_accent()), 0);
    lv_obj_set_style_bg_opa(g_music.home_hero_progress, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_music.home_hero_progress, 2, 0);

    g_music.home_hero_thumb = shelf_ui_box(hit, 0, 11, 10, 10);
    lv_obj_clear_flag(g_music.home_hero_thumb, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_music.home_hero_thumb, lv_color_hex(SHELF_DARK_ON_SURFACE), 0);
    lv_obj_set_style_bg_opa(g_music.home_hero_thumb, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_music.home_hero_thumb, 5, 0);

    g_music.home_hero_time = shelf_ui_label(g_music.home_hero, "--:--",
                                            SHELF_FONT_CAPTION, SHELF_DARK_ON_VARIANT);
    lv_obj_set_style_text_align(g_music.home_hero_time, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(g_music.home_hero_time, 356, 107);
    lv_obj_set_size(g_music.home_hero_time, 68, 16);

    shelf_ui_divider(g_music.home_hero, 16, 134, 408, true);

    /* Bottom transport bar: 5 balanced controls */
    g_music.home_shuffle = home_hero_icon_btn(g_music.home_hero, 16, 139, 48, "shuffle",
                                              home_hero_shuffle_cb);
    g_music.home_like = home_hero_icon_btn(g_music.home_hero, 92, 139, 48, "thumb_up",
                                           home_like_cb);
    home_hero_icon_btn(g_music.home_hero, 180, 139, 52, "skip_previous_fill", music_prev_clicked_cb);
    home_hero_icon_btn(g_music.home_hero, 256, 139, 52, "skip_next_fill", music_next_clicked_cb);
    home_hero_icon_btn(g_music.home_hero, 376, 139, 48, "queue_music", music_queue_open_cb);

    /* Attach Swipe-Deck for interactive left/right glass prev/next preview & Q-tan bounce */
    shelf_swipe_cfg_t scfg;
    memset(&scfg, 0, sizeof(scfg));
    scfg.host = parent;
    scfg.card = g_music.home_hero;
    scfg.scroll_parent = parent;
    scfg.style = SHELF_SWIPE_STYLE_GLASS_DARK;
    scfg.allow_left = true;
    scfg.allow_right = true;
    scfg.spring_in = true;
    scfg.compact = false;
    scfg.threshold_pct = 32;
    scfg.on_peek = music_track_deck_peek_cb;
    scfg.on_commit = music_track_deck_commit_cb;
    scfg.user_data = (void *) (intptr_t) 1;
    shelf_ui_swipe_deck_attach(&g_music.hero_deck, &scfg);
}

static void home_build_appbar(lv_obj_t * parent)
{
    g_music.home_appbar = shelf_ui_box(parent, 20, -72, 440, 64);
    lv_obj_add_style(g_music.home_appbar, &g_shelf_styles.card, 0);
    lv_obj_set_style_radius(g_music.home_appbar, 32, 0);
    lv_obj_add_flag(g_music.home_appbar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_music.home_appbar, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_music.home_appbar, home_appbar_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);

    g_music.home_bar_back_btn = shelf_ui_button(g_music.home_appbar, 8, 8, 48, 48,
                                                SHELF_BTN_ICON_TONAL, "expand_less", NULL,
                                                home_nav_home_cb, NULL);

    g_music.home_bar_title = shelf_ui_label(g_music.home_appbar, "音乐",
                                            SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_label_set_long_mode(g_music.home_bar_title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(g_music.home_bar_title, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_size(g_music.home_bar_title, 304, 24);
    lv_obj_center(g_music.home_bar_title);

    g_music.home_bar_play_btn = shelf_ui_box(g_music.home_appbar, 384, 8, 48, 48);
    lv_obj_add_flag(g_music.home_bar_play_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_music.home_bar_play_btn, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(g_music.home_bar_play_btn, &g_shelf_styles.btn_filled, 0);
    lv_obj_add_style(g_music.home_bar_play_btn, &g_shelf_styles.pressed_primary, LV_STATE_PRESSED);
    lv_obj_add_event_cb(g_music.home_bar_play_btn, music_play_clicked_cb,
                        LV_EVENT_SHORT_CLICKED, NULL);
    g_music.home_bar_play = shelf_ui_icon(g_music.home_bar_play_btn, "play_arrow_fill",
                                          12, 12, 24, SHELF_COL_ON_PRIMARY);
}

/* ----------------------------------------------------------- Floating Mini-Player */

void music_mini_sync_cover(void)
{
    if (!g_music.mini_cover_img) return;
    char key[832];
    key[0] = '\0';
    if (g_music.cover_valid && g_music.cover_track[0]) {
        snprintf(key, sizeof(key), "1|%s", g_music.cover_track);
    }
    if (strcmp(key, g_music.mini_cover_key) == 0) return;

    if (key[0]) {
        if (g_music.mini_cover_pixels) {
            lv_image_set_src(g_music.mini_cover_img, &g_music.mini_cover_dsc);
        } else if (g_music.hero_cover_pixels) {
            lv_image_set_src(g_music.mini_cover_img, &g_music.hero_cover_dsc);
        }
        lv_obj_remove_flag(g_music.mini_cover_img, LV_OBJ_FLAG_HIDDEN);
        if (g_music.mini_note_icon) lv_obj_add_flag(g_music.mini_note_icon, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(g_music.mini_cover_img, LV_OBJ_FLAG_HIDDEN);
        if (g_music.mini_note_icon) lv_obj_remove_flag(g_music.mini_note_icon, LV_OBJ_FLAG_HIDDEN);
    }
    snprintf(g_music.mini_cover_key, sizeof(g_music.mini_cover_key), "%s", key);
}

static void mini_build(lv_obj_t * parent)
{
    g_music.mini_bar = shelf_ui_box(parent, MUSIC_MINI_BAR_X, MUSIC_MINI_BAR_Y,
                                    MUSIC_MINI_BAR_W, MUSIC_MINI_BAR_H);
    lv_obj_add_style(g_music.mini_bar, &g_shelf_styles.card_md, 0);
    lv_obj_add_style(g_music.mini_bar, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_set_style_clip_corner(g_music.mini_bar, true, 0);
    lv_obj_add_flag(g_music.mini_bar, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(g_music.mini_bar, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_music.mini_bar, mini_bar_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);

    g_music.mini_cover_box = shelf_ui_box(g_music.mini_bar, 10, 9,
                                          MUSIC_MINI_ART_SZ, MUSIC_MINI_ART_SZ);
    lv_obj_clear_flag(g_music.mini_cover_box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(g_music.mini_cover_box, 10, 0);
    lv_obj_set_style_clip_corner(g_music.mini_cover_box, true, 0);
    lv_obj_set_style_bg_color(g_music.mini_cover_box,
                              lv_color_hex(SHELF_COL_PRIMARY_CONTAINER), 0);
    lv_obj_set_style_bg_opa(g_music.mini_cover_box, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_music.mini_cover_box, 1, 0);
    lv_obj_set_style_border_color(g_music.mini_cover_box,
                                  lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);

    g_music.mini_note_icon = shelf_ui_icon(g_music.mini_cover_box, "music_note",
                                           9, 9, 20, SHELF_COL_PRIMARY);

    g_music.mini_cover_img = lv_image_create(g_music.mini_cover_box);
    lv_obj_clear_flag(g_music.mini_cover_img, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(g_music.mini_cover_img, 0, 0);
    lv_obj_set_size(g_music.mini_cover_img, MUSIC_MINI_ART_SZ, MUSIC_MINI_ART_SZ);
    lv_image_set_inner_align(g_music.mini_cover_img, LV_IMAGE_ALIGN_COVER);
    lv_obj_add_flag(g_music.mini_cover_img, LV_OBJ_FLAG_HIDDEN);

    g_music.mini_title = shelf_ui_label(g_music.mini_bar, "",
                                        SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
    lv_label_set_long_mode(g_music.mini_title, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(g_music.mini_title, 60, 10);
    lv_obj_set_size(g_music.mini_title, 322, 20);

    g_music.mini_artist = shelf_ui_label(g_music.mini_bar, "",
                                         SHELF_FONT_CAPTION, SHELF_COL_ON_SURFACE_VARIANT);
    lv_label_set_long_mode(g_music.mini_artist, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(g_music.mini_artist, 60, 32);
    lv_obj_set_size(g_music.mini_artist, 322, 16);

    g_music.mini_play_btn = shelf_ui_box(g_music.mini_bar, MUSIC_MINI_BAR_W - 54, 7, 44, 44);
    lv_obj_add_flag(g_music.mini_play_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_music.mini_play_btn, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(g_music.mini_play_btn, &g_shelf_styles.btn_filled, 0);
    lv_obj_add_style(g_music.mini_play_btn, &g_shelf_styles.pressed_primary, LV_STATE_PRESSED);
    lv_obj_add_event_cb(g_music.mini_play_btn, music_play_clicked_cb,
                        LV_EVENT_SHORT_CLICKED, NULL);
    g_music.mini_play_icon = shelf_ui_icon(g_music.mini_play_btn, "play_arrow_fill",
                                           10, 10, 24, SHELF_COL_ON_PRIMARY);

    g_music.mini_prog_track = shelf_ui_box(g_music.mini_bar, 18, MUSIC_MINI_BAR_H - 3,
                                           MUSIC_MINI_PROG_W, 2);
    lv_obj_clear_flag(g_music.mini_prog_track, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_music.mini_prog_track, lv_color_hex(SHELF_COL_SURFACE_HIGH), 0);
    lv_obj_set_style_bg_opa(g_music.mini_prog_track, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_music.mini_prog_track, 1, 0);

    g_music.mini_prog_fill = shelf_ui_box(g_music.mini_prog_track, 0, 0, 0, 2);
    lv_obj_clear_flag(g_music.mini_prog_fill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_music.mini_prog_fill, lv_color_hex(SHELF_COL_PRIMARY), 0);
    lv_obj_set_style_bg_opa(g_music.mini_prog_fill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_music.mini_prog_fill, 1, 0);

    /* Attach compact Swipe-Deck to Mini-Player */
    shelf_swipe_cfg_t mcfg;
    memset(&mcfg, 0, sizeof(mcfg));
    mcfg.host = parent;
    mcfg.card = g_music.mini_bar;
    mcfg.scroll_parent = NULL;
    mcfg.style = shelf_theme_is_dark() ? SHELF_SWIPE_STYLE_GLASS_DARK
                                       : SHELF_SWIPE_STYLE_GLASS_LIGHT;
    mcfg.allow_left = true;
    mcfg.allow_right = true;
    mcfg.spring_in = true;
    mcfg.compact = true;
    mcfg.threshold_pct = 32;
    mcfg.on_peek = music_track_deck_peek_cb;
    mcfg.on_commit = music_track_deck_commit_cb;
    mcfg.user_data = (void *) (intptr_t) 2;
    shelf_ui_swipe_deck_attach(&g_music.mini_deck, &mcfg);
}

void music_mini_apply_theme(void)
{
    if (!g_music.mini_bar) return;
    if (g_music.mini_cover_box) {
        lv_obj_set_style_bg_color(g_music.mini_cover_box,
                                  lv_color_hex(SHELF_COL_PRIMARY_CONTAINER), 0);
        lv_obj_set_style_border_color(g_music.mini_cover_box,
                                      lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);
    }
    if (g_music.mini_note_icon) {
        lv_obj_set_style_image_recolor(g_music.mini_note_icon,
                                       lv_color_hex(SHELF_COL_PRIMARY), 0);
    }
    if (g_music.mini_title) {
        lv_obj_set_style_text_color(g_music.mini_title, lv_color_hex(SHELF_COL_ON_SURFACE), 0);
    }
    if (g_music.mini_artist) {
        lv_obj_set_style_text_color(g_music.mini_artist,
                                    lv_color_hex(SHELF_COL_ON_SURFACE_VARIANT), 0);
    }
    if (g_music.mini_play_icon) {
        lv_obj_set_style_image_recolor(g_music.mini_play_icon,
                                       lv_color_hex(SHELF_COL_ON_PRIMARY), 0);
    }
    if (g_music.mini_prog_track) {
        lv_obj_set_style_bg_color(g_music.mini_prog_track,
                                  lv_color_hex(SHELF_COL_SURFACE_HIGH), 0);
    }
    if (g_music.mini_prog_fill) {
        lv_obj_set_style_bg_color(g_music.mini_prog_fill,
                                  lv_color_hex(SHELF_COL_PRIMARY), 0);
    }
    if (g_music.mini_deck.peek_card && lv_obj_is_valid(g_music.mini_deck.peek_card)) {
        bool dark = shelf_theme_is_dark();
        g_music.mini_deck.cfg.style = dark ? SHELF_SWIPE_STYLE_GLASS_DARK
                                           : SHELF_SWIPE_STYLE_GLASS_LIGHT;
        lv_obj_remove_style(g_music.mini_deck.peek_card, &g_shelf_styles.glass_light, 0);
        lv_obj_remove_style(g_music.mini_deck.peek_card, &g_shelf_styles.glass_dark, 0);
        lv_obj_add_style(g_music.mini_deck.peek_card,
                         dark ? &g_shelf_styles.glass_dark : &g_shelf_styles.glass_light, 0);
    }
}

void music_mini_update(const shelf_audio_state_t * st, bool have_track)
{
    if (!g_music.mini_bar) return;
    bool show = (g_music.browse.tab != MUSIC_NAV_MUSIC) && have_track && st &&
                (st->state != SHELF_AUDIO_STOPPED);
    if (show != g_music.mini_visible) {
        g_music.mini_visible = show;
        if (show) {
            lv_obj_remove_flag(g_music.mini_bar, LV_OBJ_FLAG_HIDDEN);
            if (g_music.mini_deck.peek_card && lv_obj_is_valid(g_music.mini_deck.peek_card)) {
                lv_obj_move_foreground(g_music.mini_deck.peek_card);
            }
            lv_obj_move_foreground(g_music.mini_bar);
            if (g_music.bottom_nav.bar) lv_obj_move_foreground(g_music.bottom_nav.bar);
            if (g_music.scan_pill) lv_obj_move_foreground(g_music.scan_pill);
        } else {
            shelf_ui_swipe_deck_reset(&g_music.mini_deck, false);
            lv_obj_add_flag(g_music.mini_bar, LV_OBJ_FLAG_HIDDEN);
        }
        music_browse_update_layout_for_mini();
    }
    if (!show) return;

    int id = st->track;
    int playing = (st->state == SHELF_AUDIO_PLAYING) ? 1 : 0;
    const char * title = st->title[0] ? st->title : "未知曲目";
    if (id != g_music.mini_last_track || strcmp(title, g_music.mini_title_cache) != 0) {
        g_music.mini_last_track = id;
        snprintf(g_music.mini_title_cache, sizeof(g_music.mini_title_cache), "%s", title);
        lv_label_set_text(g_music.mini_title, title);
        const char * artist = st->artist[0] ? st->artist : "未知艺人";
        if (g_music.tracks && id >= 0 && id < g_music.track_count)
            artist = music_track_artist_name(&g_music.tracks[id]);
        lv_label_set_text(g_music.mini_artist, artist);
    }
    if (playing != g_music.mini_last_playing) {
        g_music.mini_last_playing = playing;
        shelf_icon_set(g_music.mini_play_icon, playing ? "pause_fill" : "play_arrow_fill");
    }
    music_mini_sync_cover();

    int pw = 0;
    if (st->duration_ms > 0) {
        uint64_t pos = st->position_ms > st->duration_ms ? st->duration_ms : st->position_ms;
        pw = (int) ((uint64_t) MUSIC_MINI_PROG_W * pos / st->duration_ms);
    }
    if (pw != g_music.mini_last_pw) {
        g_music.mini_last_pw = pw;
        lv_obj_set_width(g_music.mini_prog_fill, pw);
    }
}

/* ----------------------------------------------------------- Home scroll & build */

static void home_appbar_set(bool show)
{
    if (!g_music.home_appbar || g_music.home_appbar_shown == show) return;
    g_music.home_appbar_shown = show;
    shelf_anim_move_y(g_music.home_appbar, show ? 16 : -72, SHELF_ANIM_SHEET_MS, NULL);
}

static void home_scroll_cb(lv_event_t * e)
{
    if (lv_event_get_code(e) != LV_EVENT_SCROLL) return;
    if (!g_music.home_scroll || !g_music.home_appbar) return;
    int sy = (int) lv_obj_get_scroll_y(g_music.home_scroll);
    if (sy < 0) sy = 0;
    if (!g_music.home_appbar_shown && sy >= 110) home_appbar_set(true);
    else if (g_music.home_appbar_shown && sy <= 55) home_appbar_set(false);
}

void music_home_build(lv_obj_t * parent)
{
    g_music.home_page = shelf_ui_page_create(parent, false);
    lv_obj_clear_flag(g_music.home_page, LV_OBJ_FLAG_CLICKABLE);

    g_music.home_scroll = shelf_ui_scroll_col(g_music.home_page, 0, 0,
                                              SHELF_W, MUSIC_HOME_SCROLL_H);
    lv_obj_add_event_cb(g_music.home_scroll, home_scroll_cb, LV_EVENT_SCROLL, NULL);

    g_music.home_title = shelf_ui_label(g_music.home_scroll, "音乐",
                                        SHELF_FONT_DISPLAY, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(g_music.home_title, SHELF_MARGIN_X, 48);

    home_build_hero(g_music.home_scroll);

    g_music.artist_heading = shelf_ui_label(g_music.home_scroll, "常听艺人",
                                            SHELF_FONT_TITLE_MD, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(g_music.artist_heading, SHELF_MARGIN_X, 330);
    g_music.home_artists_row = home_hscroll(g_music.home_scroll, 370, 156);

    g_music.album_heading = shelf_ui_label(g_music.home_scroll, "专辑",
                                           SHELF_FONT_TITLE_MD, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(g_music.album_heading, SHELF_MARGIN_X, 542);
    g_music.home_albums_row = home_hscroll(g_music.home_scroll, 582, 188);

    lv_obj_t * spacer = shelf_ui_box(g_music.home_scroll, 0, 776, 1, 180);
    lv_obj_clear_flag(spacer, LV_OBJ_FLAG_CLICKABLE);

    /* Theme-aware floor apron behind bottom nav (zero corner bleed) */
    g_music.home_apron = shelf_ui_box(g_music.home_page, 0, 712, SHELF_W, 88);
    lv_obj_set_style_bg_color(g_music.home_apron, lv_color_hex(SHELF_COL_CANVAS), 0);
    lv_obj_set_style_bg_opa(g_music.home_apron, LV_OPA_COVER, 0);
    lv_obj_clear_flag(g_music.home_apron, LV_OBJ_FLAG_CLICKABLE);

    load_recent();
    music_browse_build(g_music.home_page);
    mini_build(g_music.home_page);

    static const char * const nav_icons[MUSIC_NAV_COUNT] = {
        "music_note", "groups", "list", "folder"
    };
    static const char * const nav_names[MUSIC_NAV_COUNT] = {
        "音乐", "艺人", "曲库", "文件夹"
    };
    shelf_ui_bottom_nav_create(&g_music.bottom_nav, g_music.home_page,
                               nav_icons, nav_names, MUSIC_NAV_COUNT,
                               MUSIC_NAV_MUSIC, browse_nav_cb);

    home_build_appbar(g_music.home_page);

    /* Floating time loupe for Hero scrubber */
    shelf_ui_drag_bubble_init(&g_music.hero_loupe, g_music.home_page,
                              SHELF_BUBBLE_VALUE, false);

    g_music.home_appbar_shown = false;
    g_music.home_hero_cover_key[0] = '\0';
    g_music.mini_cover_key[0] = '\0';
    lv_obj_scroll_to_y(g_music.home_scroll, 0, LV_ANIM_OFF);
    music_home_build_rows();
}

void music_home_build_rows(void)
{
    if (!g_music.home_artists_row || !g_music.home_albums_row) return;
    lv_obj_clean(g_music.home_artists_row);
    lv_obj_clean(g_music.home_albums_row);
    g_music.home_album_count = 0;
    g_music.home_artist_count = 0;

    home_collect_cards();

    if (g_music.home_artist_count == 0) {
        lv_obj_t * l = shelf_ui_label(g_music.home_artists_row, "暂无艺人",
                                      SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(l, 0, 44);
    }
    for (int i = 0; i < g_music.home_artist_count; i++) {
        lv_obj_t * card = shelf_ui_box(g_music.home_artists_row, i * 132, 0, 116, 152);
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(card, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_set_style_opa(card, 195, LV_STATE_PRESSED);
        lv_obj_add_event_cb(card, home_artist_cb, LV_EVENT_SHORT_CLICKED,
                            (void *) (intptr_t) i);

        uint32_t col = music_ceramic_color(g_music.home_artist_names[i], 3);
        lv_obj_t * av = shelf_ui_box(card, 0, 0, 116, 116);
        lv_obj_clear_flag(av, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_radius(av, 58, 0);
        lv_obj_set_style_clip_corner(av, true, 0);
        lv_obj_set_style_bg_color(av, lv_color_hex(col), 0);
        lv_obj_set_style_bg_opa(av, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(av, 1, 0);
        lv_obj_set_style_border_color(av, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);

        char g[8];
        if (shelf_utf8_first_char(g_music.home_artist_names[i], g, sizeof(g)) == 0) {
            g[0] = '?';
            g[1] = '\0';
        }
        lv_obj_t * glyph = shelf_ui_label(av, g, SHELF_FONT_METRIC, SHELF_COL_ON_PRIMARY);
        lv_obj_center(glyph);

        lv_obj_t * img = lv_image_create(av);
        lv_obj_clear_flag(img, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_pos(img, 0, 0);
        lv_obj_set_size(img, 116, 116);
        lv_image_set_inner_align(img, LV_IMAGE_ALIGN_COVER);
        lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
        music_cover_lru_request(img, glyph, g_music.artist_tracks[i]);

        lv_obj_t * name = shelf_ui_label(card, g_music.home_artist_names[i],
                                         SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
        lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(name, 0, 124);
        lv_obj_set_size(name, 116, 22);
    }

    if (g_music.home_album_count == 0) {
        lv_obj_t * l = shelf_ui_label(g_music.home_albums_row, "暂无专辑",
                                      SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(l, 0, 44);
    }
    for (int i = 0; i < g_music.home_album_count; i++) {
        lv_obj_t * card = shelf_ui_box(g_music.home_albums_row, i * 162, 0, 148, 184);
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(card, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_set_style_opa(card, 195, LV_STATE_PRESSED);
        lv_obj_add_event_cb(card, home_album_cb, LV_EVENT_SHORT_CLICKED,
                            (void *) (intptr_t) i);

        const char * caption = g_music.home_album_is_recent[i]
            ? g_music.tracks[g_music.album_tracks[i]].title
            : g_music.home_album_names[i];
        uint32_t col = music_ceramic_color(caption, 1);

        lv_obj_t * cover = shelf_ui_box(card, 0, 0, 148, 148);
        lv_obj_clear_flag(cover, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_radius(cover, SHELF_RAD_MD, 0);
        lv_obj_set_style_clip_corner(cover, true, 0);
        lv_obj_set_style_bg_color(cover, lv_color_hex(col), 0);
        lv_obj_set_style_bg_opa(cover, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(cover, 1, 0);
        lv_obj_set_style_border_color(cover, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);

        char g[8];
        if (shelf_utf8_first_char(caption, g, sizeof(g)) == 0) {
            g[0] = '?';
            g[1] = '\0';
        }
        lv_obj_t * glyph = shelf_ui_label(cover, g, SHELF_FONT_METRIC, SHELF_COL_ON_PRIMARY);
        lv_obj_center(glyph);

        lv_obj_t * img = lv_image_create(cover);
        lv_obj_clear_flag(img, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_pos(img, 0, 0);
        lv_obj_set_size(img, 148, 148);
        lv_image_set_inner_align(img, LV_IMAGE_ALIGN_COVER);
        lv_obj_add_flag(img, LV_OBJ_FLAG_HIDDEN);
        music_cover_lru_request(img, glyph, g_music.album_tracks[i]);

        lv_obj_t * title = shelf_ui_label(card, caption, SHELF_FONT_BODY, SHELF_COL_ON_SURFACE);
        lv_label_set_long_mode(title, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_pos(title, 2, 156);
        lv_obj_set_size(title, 144, 22);
    }

    lv_obj_scroll_to_x(g_music.home_artists_row, 0, LV_ANIM_OFF);
    lv_obj_scroll_to_x(g_music.home_albums_row, 0, LV_ANIM_OFF);
}

void music_home_apply_theme(void)
{
    if (!g_music.home_page) return;
    uint32_t dacc = music_dark_accent();

    lv_obj_set_style_bg_color(g_music.home_page, lv_color_hex(SHELF_COL_CANVAS), 0);
    home_style_hero_surface();
    if (g_music.home_apron)
        lv_obj_set_style_bg_color(g_music.home_apron, lv_color_hex(SHELF_COL_CANVAS), 0);
    if (g_music.home_title)
        lv_obj_set_style_text_color(g_music.home_title, lv_color_hex(SHELF_COL_ON_SURFACE), 0);
    if (g_music.artist_heading)
        lv_obj_set_style_text_color(g_music.artist_heading, lv_color_hex(SHELF_COL_ON_SURFACE), 0);
    if (g_music.album_heading)
        lv_obj_set_style_text_color(g_music.album_heading, lv_color_hex(SHELF_COL_ON_SURFACE), 0);
    if (g_music.home_bar_back_btn) {
        lv_obj_t * ic = lv_obj_get_child(g_music.home_bar_back_btn, 0);
        if (ic && lv_obj_check_type(ic, &lv_image_class)) {
            lv_obj_set_style_image_recolor(ic, lv_color_hex(SHELF_COL_ON_SURFACE), 0);
        }
    }
    if (g_music.home_bar_title)
        lv_obj_set_style_text_color(g_music.home_bar_title, lv_color_hex(SHELF_COL_ON_SURFACE), 0);
    if (g_music.home_bar_play)
        lv_obj_set_style_image_recolor(g_music.home_bar_play, lv_color_hex(SHELF_COL_ON_PRIMARY), 0);
    if (g_music.home_hero_play_btn)
        lv_obj_set_style_bg_color(g_music.home_hero_play_btn, lv_color_hex(SHELF_COL_PRIMARY), 0);
    if (g_music.home_hero_play_icon)
        lv_obj_set_style_image_recolor(g_music.home_hero_play_icon,
                                       lv_color_hex(SHELF_COL_ON_PRIMARY), 0);
    if (g_music.home_hero_progress)
        lv_obj_set_style_bg_color(g_music.home_hero_progress, lv_color_hex(dacc), 0);

    /* Refresh bottom nav colors */
    if (g_music.bottom_nav.indicator) {
        lv_obj_set_style_bg_color(g_music.bottom_nav.indicator,
                                  lv_color_hex(SHELF_COL_PRIMARY_CONTAINER), 0);
    }
    shelf_ui_bottom_nav_set_active_ex(&g_music.bottom_nav, g_music.browse.tab, false);

    /* Force hero status colors & rows to pick up new dynamic colors */
    g_music.home_last_shuffled = -1;
    g_music.home_current = -2;
    music_home_build_rows();
    music_mini_apply_theme();
}

void music_home_update_hero(const shelf_audio_state_t * st, bool have_track)
{
    if (!g_music.home_hero || !g_music.home_hero_title || !g_music.home_hero_artist) return;
    uint32_t dacc = music_dark_accent();

    const char * title = "暂无播放";
    const char * artist = "从曲库选择音乐";
    if (have_track && st) {
        title = st->title[0] ? st->title : "未知曲目";
        if (st->track >= 0 && st->track < g_music.track_count && g_music.tracks) {
            artist = music_track_artist_name(&g_music.tracks[st->track]);
        } else if (st->artist[0]) {
            artist = st->artist;
        } else {
            artist = "未知艺人";
        }
    }
    int id = have_track && st ? st->track : -1;
    bool playing = id >= 0 && st->state == SHELF_AUDIO_PLAYING;

    if (id != g_music.home_current || (int) playing != g_music.home_playing ||
        strcmp(title, g_music.home_title_cache) != 0) {
        snprintf(g_music.home_title_cache, sizeof(g_music.home_title_cache), "%s", title);
        g_music.home_current = id;
        g_music.home_playing = playing ? 1 : 0;
        lv_label_set_text(g_music.home_hero_title, title);
        lv_label_set_text(g_music.home_hero_artist, artist);
        shelf_icon_set(g_music.home_hero_play_icon, playing ? "pause_fill" : "play_arrow_fill");
        shelf_icon_set(g_music.home_bar_play, playing ? "pause_fill" : "play_arrow_fill");
        music_vinyl_set_theme(&g_music.home_hero_vinyl, have_track, title);

        if (g_music.home_hero_badge_dot && g_music.home_hero_badge_lbl) {
            lv_obj_set_style_bg_color(g_music.home_hero_badge_dot,
                lv_color_hex(playing ? dacc :
                             (id >= 0 ? SHELF_COL_WARNING : SHELF_DARK_ON_MUTED)), 0);
            lv_label_set_text(g_music.home_hero_badge_lbl,
                              playing ? "正在播放" : (id >= 0 ? "已暂停" : "待机"));
        }
        if (playing) lv_label_set_text_fmt(g_music.home_bar_title, "%s · %s", title, artist);
        else lv_label_set_text(g_music.home_bar_title, "音乐");

        bool liked = false;
        if (id >= 0 && g_music.tracks && id < g_music.track_count &&
            g_music.tracks[id].artist[0]) {
            char name[SHELF_ARTIST_NAME_MAX];
            music_primary_artist_name(id, name);
            liked = music_artist_favorite(name, false);
        }
        if (playing && remember_track(id)) music_home_build_rows();
        music_home_sync_like_icon(liked);
        lv_obj_set_style_opa(g_music.home_like,
            (id < 0 || !g_music.tracks || id >= g_music.track_count ||
             !g_music.tracks[id].artist[0])
            ? LV_OPA_50 : LV_OPA_COVER, 0);
    }

    int shuffled = (st && strcmp(st->mode, "shuffle") == 0) ? 1 : 0;
    if (g_music.home_shuffle && shuffled != g_music.home_last_shuffled) {
        g_music.home_last_shuffled = shuffled;
        lv_obj_set_style_image_recolor(g_music.home_shuffle,
            lv_color_hex(shuffled ? dacc : SHELF_DARK_ON_SURFACE), 0);
        lv_obj_set_style_bg_opa(lv_obj_get_parent(g_music.home_shuffle), shuffled ? 36 : 0, 0);
    }

    music_home_sync_cover();

    if (!(g_music.scrub_active && !g_music.scrub_is_wps) && g_music.home_hero_progress) {
        uint64_t dur = (have_track && st && st->state != SHELF_AUDIO_STOPPED)
                       ? st->duration_ms : 0;
        uint64_t pos = (dur > 0) ? (st->position_ms > dur ? dur : st->position_ms) : 0;
        int w = dur ? (int) ((pos * (uint64_t) MUSIC_HOME_HERO_PROG_W) / dur) : 0;
        if (w < 0) w = 0;
        if (w > MUSIC_HOME_HERO_PROG_W) w = MUSIC_HOME_HERO_PROG_W;
        if (w != g_music.home_last_prog_w) {
            g_music.home_last_prog_w = w;
            lv_obj_set_width(g_music.home_hero_progress, w);
            if (g_music.home_hero_thumb) {
                int kx = w - 5;
                if (kx < 0) kx = 0;
                if (kx > MUSIC_HOME_HERO_PROG_W - 10) kx = MUSIC_HOME_HERO_PROG_W - 10;
                lv_obj_set_x(g_music.home_hero_thumb, kx);
            }
        }
        uint64_t psec = dur ? (pos / 1000u) : (uint64_t) -2;
        if (psec != g_music.home_last_time_sec && g_music.home_hero_time) {
            g_music.home_last_time_sec = psec;
            if (dur == 0) {
                lv_label_set_text(g_music.home_hero_time, "--:--");
            } else {
                char tb[32];
                shelf_audio_format_time(pos, tb, sizeof(tb));
                lv_label_set_text(g_music.home_hero_time, tb);
            }
        }
    }
}
