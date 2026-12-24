#define _GNU_SOURCE
#include "music/music_internal.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ----------------------------------------------------------- Track Action Sheet & Detail */

void music_track_detail_close(void)
{
    if (g_music.track_detail_modal) {
        if (lv_obj_is_valid(g_music.track_detail_modal))
            lv_obj_delete(g_music.track_detail_modal);
        g_music.track_detail_modal = NULL;
    }
}

static void track_detail_close_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    music_track_detail_close();
}

static void track_detail_card_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
}

static void track_detail_open(int lib_idx)
{
    if (!g_music.parent_page || !g_music.tracks ||
        lib_idx < 0 || lib_idx >= g_music.track_count)
        return;
    music_track_detail_close();

    const shelf_audio_track_t * t = &g_music.tracks[lib_idx];

    g_music.track_detail_modal = shelf_ui_box(g_music.parent_page, 0, 0, SHELF_W, SHELF_H);
    lv_obj_add_style(g_music.track_detail_modal, &g_shelf_styles.scrim, 0);
    lv_obj_add_flag(g_music.track_detail_modal, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_music.track_detail_modal, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_music.track_detail_modal, track_detail_close_cb,
                        LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_move_foreground(g_music.track_detail_modal);

    const int cw = 416;
    const int ch = 396;
    lv_obj_t * card = shelf_ui_card_create(g_music.track_detail_modal,
                                           (SHELF_W - cw) / 2, (SHELF_H - ch) / 2, cw, ch);
    lv_obj_set_style_radius(card, SHELF_RAD_XXL, 0);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(card, track_detail_card_cb, LV_EVENT_SHORT_CLICKED, NULL);

    lv_obj_t * hdr = shelf_ui_label(card, "曲目详情", SHELF_FONT_TITLE_MD, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(hdr, 24, 22);
    shelf_ui_divider(card, 24, 58, cw - 48, false);

    char fmt_dur[80];
    char dur_s[24] = "--:--";
    if (t->duration_ms > 0) shelf_audio_format_time(t->duration_ms, dur_s, sizeof(dur_s));
    char fmt[16] = "AUDIO";
    if (t->format[0]) {
        size_t i = 0;
        for (; t->format[i] && i < sizeof(fmt) - 1; i++)
            fmt[i] = (char) toupper((unsigned char) t->format[i]);
        fmt[i] = '\0';
    }
    if (t->year > 0) snprintf(fmt_dur, sizeof(fmt_dur), "%s · %s · %d", fmt, dur_s, t->year);
    else snprintf(fmt_dur, sizeof(fmt_dur), "%s · %s", fmt, dur_s);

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
        music_track_artist_name(t),
        music_track_album_name(t),
        fmt_dur,
        rel[0] ? rel : t->path
    };

    int y = 72;
    for (int i = 0; i < 5; i++) {
        lv_obj_t * kl = shelf_ui_label(card, keys[i], SHELF_FONT_CAPTION,
                                       SHELF_COL_ON_SURFACE_MUTED);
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

void music_track_sheet_close(void)
{
    if (g_music.track_sheet) {
        if (lv_obj_is_valid(g_music.track_sheet)) lv_obj_delete(g_music.track_sheet);
        g_music.track_sheet = NULL;
    }
    g_music.track_sheet_idx = -1;
}

static void track_sheet_close_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    music_track_sheet_close();
}

static void track_action_next_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = g_music.track_sheet_idx;
    music_track_sheet_close();
    if (idx < 0) return;
    if (shelf_audio_queue_insert_next(idx) == 0) {
        shelf_svc_invalidate_states();
        shelf_svc_toast("已添加到下一首播放");
    } else {
        shelf_svc_toast("操作失败");
    }
}

static void track_action_append_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = g_music.track_sheet_idx;
    music_track_sheet_close();
    if (idx < 0) return;
    if (shelf_audio_queue_append(idx) == 0) {
        shelf_svc_invalidate_states();
        shelf_svc_toast("已加入播放队尾");
    } else {
        shelf_svc_toast("操作失败");
    }
}

static void track_action_detail_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    int idx = g_music.track_sheet_idx;
    music_track_sheet_close();
    if (idx >= 0) track_detail_open(idx);
}

void music_track_sheet_open(int lib_idx)
{
    if (!g_music.parent_page || !g_music.tracks ||
        lib_idx < 0 || lib_idx >= g_music.track_count)
        return;
    music_track_sheet_close();

    g_music.track_sheet_idx = lib_idx;
    const shelf_audio_track_t * t = &g_music.tracks[lib_idx];
    char sub[256];
    snprintf(sub, sizeof(sub), "%s · %s",
             music_track_artist_name(t), music_track_album_name(t));

    lv_obj_t * card = NULL;
    g_music.track_sheet = shelf_ui_bottom_sheet(g_music.parent_page, 316, false,
                                                t->title[0] ? t->title : "未知曲目",
                                                sub, track_sheet_close_cb, &card);
    if (!g_music.track_sheet || !card) return;
    lv_obj_move_foreground(g_music.track_sheet);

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

/* ----------------------------------------------------------- Virtualized Queue Sheet */

static int  s_queue_hdr_press_y;
static bool s_queue_hdr_dragging;
static int  s_queue_hdr_dy;

static void queue_swipe_peek_cb(shelf_swipe_deck_t * deck, int dir,
                                shelf_swipe_peek_t * out, void * ud)
{
    (void) deck;
    (void) dir;
    (void) ud;
    out->badge = "移除";
    out->title = "松手从队列移除";
    out->subtitle = NULL;
    out->icon = "delete";
    out->accent_color = SHELF_COL_ERROR;
    out->available = true;
}

static void queue_swipe_commit_cb(shelf_swipe_deck_t * deck, int dir, void * ud)
{
    (void) dir;
    music_queue_slot_t * slot = (music_queue_slot_t *) ud;
    int qpos = slot ? slot->bound_qpos : -1;
    shelf_ui_swipe_deck_reset(deck, false);
    if (qpos < 0) return;
    shelf_audio_command("queue_remove %d", qpos);
    shelf_svc_invalidate_states();
    shelf_svc_toast("已从队列移除");
}

static void queue_render_visible(bool force)
{
    if (!g_music.queue_list) return;
    if (g_music.queue_count <= 0 || !g_music.queue_items) {
        for (int i = 0; i < MUSIC_QUEUE_POOL_SIZE; i++) {
            if (g_music.queue_pool[i].wrap) {
                shelf_ui_swipe_deck_reset(&g_music.queue_pool[i].swipe, false);
                lv_obj_add_flag(g_music.queue_pool[i].wrap, LV_OBJ_FLAG_HIDDEN);
            }
            g_music.queue_pool[i].bound_qpos = -1;
        }
        g_music.queue_first = -1;
        return;
    }

    int sy = (int) lv_obj_get_scroll_y(g_music.queue_list);
    if (sy < 0) sy = 0;
    int first = sy / MUSIC_QUEUE_ROW_STEP;
    if (first > g_music.queue_count - 1) first = g_music.queue_count - 1;
    if (first < 0) first = 0;
    if (!force && first == g_music.queue_first) return;
    g_music.queue_first = first;

    uint32_t dacc = music_dark_accent();
    uint32_t dacc_bg = shelf_color_mix_hex(dacc, SHELF_DARK_SURFACE_LOW, 26);

    for (int i = 0; i < MUSIC_QUEUE_POOL_SIZE; i++) {
        music_queue_slot_t * slot = &g_music.queue_pool[i];
        int qpos = first + i;
        if (!slot->wrap || qpos >= g_music.queue_count) {
            if (slot->wrap) {
                shelf_ui_swipe_deck_reset(&slot->swipe, false);
                lv_obj_add_flag(slot->wrap, LV_OBJ_FLAG_HIDDEN);
            }
            slot->bound_qpos = -1;
            continue;
        }
        int idx = g_music.queue_items[qpos];
        if (!g_music.tracks || idx < 0 || idx >= g_music.track_count) {
            shelf_ui_swipe_deck_reset(&slot->swipe, false);
            lv_obj_add_flag(slot->wrap, LV_OBJ_FLAG_HIDDEN);
            slot->bound_qpos = -1;
            continue;
        }

        const shelf_audio_track_t * t = &g_music.tracks[idx];
        bool cur = (g_music.queue_last_state != SHELF_AUDIO_STOPPED &&
                    qpos == g_music.queue_last_qpos);

        lv_obj_remove_flag(slot->wrap, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_y(slot->wrap, qpos * MUSIC_QUEUE_ROW_STEP);
        lv_obj_set_style_bg_color(slot->row,
            lv_color_hex(cur ? dacc_bg : SHELF_DARK_SURFACE), 0);
        lv_obj_set_style_border_width(slot->row, 1, 0);
        lv_obj_set_style_border_color(slot->row,
            lv_color_hex(cur ? dacc : SHELF_DARK_OUTLINE), 0);

        if (cur) {
            lv_obj_remove_flag(slot->eq_icon, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_image_recolor(slot->eq_icon, lv_color_hex(dacc), 0);
            lv_obj_add_flag(slot->num, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(slot->eq_icon, LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(slot->num, LV_OBJ_FLAG_HIDDEN);
        }

        if (force || slot->bound_qpos != qpos) {
            shelf_ui_swipe_deck_reset(&slot->swipe, false);
            slot->bound_qpos = qpos;
            char nb[16];
            snprintf(nb, sizeof(nb), "%d", qpos + 1);
            lv_label_set_text(slot->num, nb);
            lv_label_set_text(slot->title, t->title[0] ? t->title : "未知曲目");
            lv_label_set_text(slot->artist, music_track_artist_name(t));
        }
        lv_obj_set_style_text_color(slot->title,
            lv_color_hex(cur ? dacc : SHELF_DARK_ON_SURFACE), 0);
    }
}

static void queue_scroll_cb(lv_event_t * e)
{
    (void) e;
    queue_render_visible(false);
}

void music_queue_refresh(void)
{
    if (!g_music.queue_list) return;
    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    bool have = shelf_svc_music_state(&st, false);

    int * buf = (int *) malloc(MUSIC_QUEUE_MAX_ITEMS * sizeof(int));
    int count = 0;
    if (buf && have && st.queue > 0) {
        shelf_audio_read_queue(buf, MUSIC_QUEUE_MAX_ITEMS, &count);
    }
    if (count > MUSIC_QUEUE_MAX_ITEMS) count = MUSIC_QUEUE_MAX_ITEMS;
    if (count < 0) count = 0;

    free(g_music.queue_items);
    if (count > 0 && buf) {
        int * shrunk = (int *) malloc((size_t) count * sizeof(int));
        if (shrunk) {
            memcpy(shrunk, buf, (size_t) count * sizeof(int));
            free(buf);
            g_music.queue_items = shrunk;
        } else {
            g_music.queue_items = buf;
        }
    } else {
        free(buf);
        g_music.queue_items = NULL;
        count = 0;
    }
    g_music.queue_count = count;

    if (g_music.queue_count_label) {
        char lbl[48];
        snprintf(lbl, sizeof(lbl), "%d 首 · 当前播放列表", count);
        lv_label_set_text(g_music.queue_count_label, lbl);
    }
    if (g_music.queue_clear_btn) {
        shelf_ui_set_disabled(g_music.queue_clear_btn, count == 0);
    }

    g_music.queue_last_count = have ? st.queue : 0;
    g_music.queue_last_qpos = have ? st.qpos : -1;
    g_music.queue_last_state = have ? st.state : -1;
    g_music.queue_last_track = have ? st.track : -1;

    if (g_music.queue_empty) {
        if (count == 0) lv_obj_remove_flag(g_music.queue_empty, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_music.queue_empty, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_music.queue_spacer) {
        lv_obj_set_height(g_music.queue_spacer, count > 0 ? count * MUSIC_QUEUE_ROW_STEP + 20 : 0);
    }
    for (int i = 0; i < MUSIC_QUEUE_POOL_SIZE; i++) g_music.queue_pool[i].bound_qpos = -1;
    g_music.queue_first = -1;
    queue_render_visible(true);
}

void music_queue_close(void)
{
    s_queue_hdr_dragging = false;
    s_queue_hdr_dy = 0;
    if (g_music.queue_confirm) {
        if (lv_obj_is_valid(g_music.queue_confirm)) lv_obj_delete(g_music.queue_confirm);
        g_music.queue_confirm = NULL;
    }
    for (int i = 0; i < MUSIC_QUEUE_POOL_SIZE; i++) {
        shelf_ui_swipe_deck_reset(&g_music.queue_pool[i].swipe, false);
    }
    if (g_music.queue_sheet) lv_obj_add_flag(g_music.queue_sheet, LV_OBJ_FLAG_HIDDEN);
    g_music.queue_sheet_open = false;
}

static void queue_backdrop_cb(lv_event_t * e)
{
    (void) e;
    music_queue_close();
}

static void queue_card_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
}

static void queue_close_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    music_queue_close();
}

void music_queue_open_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    music_queue_open();
}

static void queue_hdr_drag_cb(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (!g_music.queue_card) return;
    if (code == LV_EVENT_PRESSED) {
        lv_indev_t * indev = lv_indev_active();
        if (!indev) return;
        lv_point_t p;
        lv_indev_get_point(indev, &p);
        s_queue_hdr_press_y = (int) p.y;
        s_queue_hdr_dragging = true;
        s_queue_hdr_dy = 0;
        shelf_anim_cancel(g_music.queue_card);
    } else if (code == LV_EVENT_PRESSING && s_queue_hdr_dragging) {
        lv_indev_t * indev = lv_indev_active();
        if (!indev) return;
        lv_point_t p;
        lv_indev_get_point(indev, &p);
        int dy = (int) p.y - s_queue_hdr_press_y;
        if (dy < 0) dy = 0;
        if (dy > 320) dy = 320;
        s_queue_hdr_dy = dy;
        lv_obj_set_y(g_music.queue_card, 160 + dy);
    } else if ((code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) &&
               s_queue_hdr_dragging) {
        int dy = s_queue_hdr_dy;
        s_queue_hdr_dragging = false;
        s_queue_hdr_dy = 0;
        if (code == LV_EVENT_RELEASED && dy >= 110) {
            music_queue_close();
        } else {
            shelf_anim_spring_y(g_music.queue_card, 160, NULL);
        }
    }
}

static void queue_row_play_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    music_queue_slot_t * slot = (music_queue_slot_t *) lv_event_get_user_data(e);
    if (!slot || slot->bound_qpos < 0) return;
    if (shelf_ui_swipe_deck_consumed(&slot->swipe)) return;
    shelf_audio_command("queue_play %d", slot->bound_qpos);
    shelf_svc_invalidate_states();
}

static void queue_row_remove_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    music_queue_slot_t * slot = (music_queue_slot_t *) lv_event_get_user_data(e);
    if (!slot || slot->bound_qpos < 0) return;
    shelf_audio_command("queue_remove %d", slot->bound_qpos);
    shelf_svc_invalidate_states();
    shelf_svc_toast("已从队列移除");
}

static void queue_load_all_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_audio_state_t st;
    memset(&st, 0, sizeof(st));
    if (!shelf_svc_music_state(&st, false) || st.total <= 0) return;
    int total = st.total > MUSIC_QUEUE_MAX_ITEMS ? MUSIC_QUEUE_MAX_ITEMS : st.total;
    int * idx = (int *) malloc((size_t) total * sizeof(int));
    if (!idx) return;
    for (int i = 0; i < total; i++) idx[i] = i;
    if (shelf_audio_write_queue(idx, total) == 0) {
        shelf_audio_command("queue_load");
        if (st.state == SHELF_AUDIO_STOPPED || st.track < 0 || st.track >= total)
            shelf_audio_command("play");
        else
            shelf_audio_command("play %d", st.track);
        shelf_svc_invalidate_states();
    }
    free(idx);
}

static void queue_clear_confirm_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    shelf_audio_command("queue_clear");
    shelf_svc_invalidate_states();
    if (g_music.queue_confirm) {
        lv_obj_delete(g_music.queue_confirm);
        g_music.queue_confirm = NULL;
    }
}

static void queue_confirm_cancel_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (g_music.queue_confirm) {
        lv_obj_delete(g_music.queue_confirm);
        g_music.queue_confirm = NULL;
    }
}

static void queue_clear_cb(lv_event_t * e)
{
    lv_event_stop_bubbling(e);
    if (!g_music.queue_sheet || g_music.queue_count <= 0) return;
    if (g_music.queue_confirm) {
        lv_obj_delete(g_music.queue_confirm);
        g_music.queue_confirm = NULL;
    }
    g_music.queue_confirm = shelf_ui_confirm_dialog(
        g_music.queue_sheet, "清空播放队列？", "将停止播放并清空当前队列",
        "清空", true, queue_clear_confirm_cb, queue_confirm_cancel_cb, NULL);
}

void music_queue_build(void)
{
    if (g_music.queue_sheet) return;
    uint32_t dacc = music_dark_accent();
    uint32_t err_muted = shelf_color_mix_hex(SHELF_COL_ERROR, SHELF_DARK_ON_SURFACE, 55);

    g_music.queue_sheet = shelf_ui_box(g_music.parent_page, 0, 0, SHELF_W, SHELF_H);
    lv_obj_add_style(g_music.queue_sheet, &g_shelf_styles.scrim, 0);
    lv_obj_add_flag(g_music.queue_sheet, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_music.queue_sheet, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_music.queue_sheet, queue_backdrop_cb, LV_EVENT_SHORT_CLICKED, NULL);

    g_music.queue_card = shelf_ui_box(g_music.queue_sheet, 0, 160, SHELF_W, 668);
    lv_obj_add_style(g_music.queue_card, &g_shelf_styles.card_dark, 0);
    lv_obj_set_style_bg_color(g_music.queue_card, lv_color_hex(SHELF_DARK_SURFACE_LOW), 0);
    lv_obj_set_style_radius(g_music.queue_card, SHELF_RAD_XXL, 0);
    lv_obj_add_flag(g_music.queue_card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_music.queue_card, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_music.queue_card, queue_card_cb, LV_EVENT_SHORT_CLICKED, NULL);

    /* Interactive pull-down header zone */
    g_music.queue_hdr = shelf_ui_box(g_music.queue_card, 0, 0, SHELF_W, 82);
    lv_obj_add_flag(g_music.queue_hdr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_music.queue_hdr, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(g_music.queue_hdr, queue_hdr_drag_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_music.queue_hdr, queue_hdr_drag_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(g_music.queue_hdr, queue_hdr_drag_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(g_music.queue_hdr, queue_hdr_drag_cb, LV_EVENT_PRESS_LOST, NULL);

    lv_obj_t * grab = shelf_ui_box(g_music.queue_hdr, (SHELF_W - 44) / 2, 10, 44, 4);
    lv_obj_clear_flag(grab, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(grab, lv_color_hex(SHELF_DARK_OUTLINE), 0);
    lv_obj_set_style_bg_opa(grab, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(grab, 2, 0);

    lv_obj_t * title = shelf_ui_label(g_music.queue_hdr, "当前播放队列",
                                      SHELF_FONT_TITLE_MD, SHELF_DARK_ON_SURFACE);
    lv_obj_set_pos(title, 20, 24);

    g_music.queue_count_label = shelf_ui_label(g_music.queue_hdr, "0 首 · 当前播放列表",
                                               SHELF_FONT_BODY, SHELF_DARK_ON_VARIANT);
    lv_obj_set_pos(g_music.queue_count_label, 20, 56);

    g_music.queue_clear_btn = shelf_ui_button(g_music.queue_hdr, 300, 24, 104, 44,
                                              SHELF_BTN_SECONDARY, "delete_sweep", "清空",
                                              queue_clear_cb, NULL);
    lv_obj_set_style_bg_color(g_music.queue_clear_btn, lv_color_hex(SHELF_DARK_SURFACE), 0);
    lv_obj_set_style_border_width(g_music.queue_clear_btn, 1, 0);
    lv_obj_set_style_border_color(g_music.queue_clear_btn, lv_color_hex(SHELF_DARK_OUTLINE), 0);
    lv_obj_add_style(g_music.queue_clear_btn, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
    uint32_t clr_cnt = lv_obj_get_child_count(g_music.queue_clear_btn);
    for (uint32_t i = 0; i < clr_cnt; i++) {
        lv_obj_t * ch = lv_obj_get_child(g_music.queue_clear_btn, (int32_t) i);
        if (lv_obj_check_type(ch, &lv_image_class)) {
            lv_obj_set_style_image_recolor(ch, lv_color_hex(err_muted), 0);
        } else if (lv_obj_check_type(ch, &lv_label_class)) {
            lv_obj_set_style_text_color(ch, lv_color_hex(err_muted), 0);
        }
    }

    shelf_ui_button(g_music.queue_hdr, 412, 24, 48, 44, SHELF_BTN_ICON_DARK,
                    "expand_more", NULL, queue_close_cb, NULL);

    shelf_ui_divider(g_music.queue_card, 20, 82, 440, true);

    g_music.queue_list = shelf_ui_scroll_col(g_music.queue_card, 20, 92, 440, 536);
    lv_obj_add_event_cb(g_music.queue_list, queue_scroll_cb, LV_EVENT_SCROLL, NULL);

    g_music.queue_spacer = shelf_ui_box(g_music.queue_list, 0, 0, 1, 0);
    lv_obj_clear_flag(g_music.queue_spacer, LV_OBJ_FLAG_CLICKABLE);

    for (int i = 0; i < MUSIC_QUEUE_POOL_SIZE; i++) {
        music_queue_slot_t * slot = &g_music.queue_pool[i];
        memset(slot, 0, sizeof(*slot));
        slot->bound_qpos = -1;

        slot->wrap = shelf_ui_box(g_music.queue_list, 0, 0, 440, MUSIC_QUEUE_ROW_H);
        lv_obj_set_style_radius(slot->wrap, SHELF_RAD_MD, 0);
        lv_obj_set_style_clip_corner(slot->wrap, true, 0);
        lv_obj_clear_flag(slot->wrap, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(slot->wrap, LV_OBJ_FLAG_HIDDEN);

        slot->row = shelf_ui_box(slot->wrap, 0, 0, 440, MUSIC_QUEUE_ROW_H);
        lv_obj_add_flag(slot->row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(slot->row, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_set_style_bg_opa(slot->row, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(slot->row, SHELF_RAD_MD, 0);
        lv_obj_add_style(slot->row, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
        lv_obj_add_event_cb(slot->row, queue_row_play_cb, LV_EVENT_SHORT_CLICKED, slot);

        slot->eq_icon = shelf_ui_icon(slot->row, "equalizer", 14, 19, 22, dacc);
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

        /* Left-swipe-to-remove with crimson backdrop & Q-tan spring-back */
        shelf_swipe_cfg_t qcfg;
        memset(&qcfg, 0, sizeof(qcfg));
        qcfg.host = slot->wrap;
        qcfg.card = slot->row;
        qcfg.scroll_parent = g_music.queue_list;
        qcfg.style = SHELF_SWIPE_STYLE_DISMISS;
        qcfg.allow_left = true;
        qcfg.allow_right = false;
        qcfg.spring_in = false;
        qcfg.compact = true;
        qcfg.threshold_pct = 32;
        qcfg.on_peek = queue_swipe_peek_cb;
        qcfg.on_commit = queue_swipe_commit_cb;
        qcfg.user_data = slot;
        shelf_ui_swipe_deck_attach(&slot->swipe, &qcfg);
    }

    g_music.queue_empty = shelf_ui_box(g_music.queue_card, 20, 180, 440, 200);
    lv_obj_add_flag(g_music.queue_empty, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t * emsg = shelf_ui_label(g_music.queue_empty,
        "当前没有播放队列\n从曲库 / 艺人列表点歌后会生成当前队列",
        SHELF_FONT_BODY, SHELF_DARK_ON_VARIANT);
    lv_obj_set_style_text_align(emsg, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(emsg, 0, 20);
    lv_obj_set_size(emsg, 440, 56);
    shelf_ui_button(g_music.queue_empty, 90, 100, 260, 48, SHELF_BTN_FILLED,
                    "play_arrow_fill", "使用全部歌曲作为队列", queue_load_all_cb, NULL);

    lv_obj_add_flag(g_music.queue_sheet, LV_OBJ_FLAG_HIDDEN);
}

void music_queue_apply_theme(void)
{
    if (g_music.queue_sheet_open) {
        queue_render_visible(true);
    }
}

void music_queue_open(void)
{
    if (!g_music.queue_sheet) music_queue_build();
    if (!g_music.queue_sheet) return;
    g_music.queue_sheet_open = true;
    lv_obj_remove_flag(g_music.queue_sheet, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_music.queue_sheet);
    if (g_music.queue_confirm) {
        lv_obj_delete(g_music.queue_confirm);
        g_music.queue_confirm = NULL;
    }
    if (g_music.queue_card) shelf_anim_sheet_enter(g_music.queue_card, SHELF_H, 160);
    music_queue_refresh();

    /* Auto-center currently playing row on open */
    if (g_music.queue_list && g_music.queue_count > 0 && g_music.queue_last_qpos >= 0) {
        int content_h = g_music.queue_count * MUSIC_QUEUE_ROW_STEP + 20;
        int max_sy = content_h - 536;
        if (max_sy < 0) max_sy = 0;
        int target_sy = g_music.queue_last_qpos * MUSIC_QUEUE_ROW_STEP + 30 - 268;
        if (target_sy < 0) target_sy = 0;
        if (target_sy > max_sy) target_sy = max_sy;
        lv_obj_scroll_to_y(g_music.queue_list, target_sy, LV_ANIM_OFF);
        queue_render_visible(true);
    }
    shelf_log("music UI: queue open");
}
