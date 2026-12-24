#include "shelf_ui_kit.h"
#include "shelf_ime.h"
#include "shelf_services.h"

#include <stdio.h>
#include <string.h>

/* Compact 10-column mobile QWERTY deck on 480x800 (3-inch display):
 * - 44px toolbar (Lang toggle + Pinyin candidates + single keyboard_hide btn)
 * - 4 rows x 62px key height, 43-45px key width, zero duplicate hide icons */
#define IME_W 480
#define IME_H 336
#define IME_Y (SHELF_H - IME_H)
#define BAR_Y 8
#define BAR_H 44
#define KB_X  6
#define KB_Y  58
#define KB_W  (IME_W - 12)
#define KB_H  (IME_H - KB_Y - 12)

#define KB_H_SPACER (LV_BUTTONMATRIX_CTRL_HIDDEN | 1)
#define KB_NR(w)    (LV_BUTTONMATRIX_CTRL_NO_REPEAT | (w))
#define KB_CHK(w)   (LV_BUTTONMATRIX_CTRL_NO_REPEAT | LV_BUTTONMATRIX_CTRL_CHECKED | (w))

/* Row 1: 10 keys (~43px)
 * Row 2: 9 keys (~44px), gently inset via 1-unit hidden side spacers
 * Row 3: Shift + 7 keys + Backspace (9 keys)
 * Row 4: 123, comma, Spacebar, period, Confirm (5 keys, no duplicate hide) */
static const char * const g_kb_map_en_lc[] = {
    "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "\n",
    " ", "a", "s", "d", "f", "g", "h", "j", "k", "l", " ", "\n",
    LV_SYMBOL_UP, "z", "x", "c", "v", "b", "n", "m", LV_SYMBOL_BACKSPACE, "\n",
    "123", ",", "Space", ".", "确认", ""
};

static const lv_buttonmatrix_ctrl_t g_kb_ctrl_lc[] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    KB_H_SPACER, 3, 3, 3, 3, 3, 3, 3, 3, 3, KB_H_SPACER,
    KB_NR(3), 2, 2, 2, 2, 2, 2, 2, 3,
    KB_NR(3), 2, 7, 2, KB_CHK(3)
};

static const char * const g_kb_map_en_uc[] = {
    "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "\n",
    " ", "A", "S", "D", "F", "G", "H", "J", "K", "L", " ", "\n",
    LV_SYMBOL_UP, "Z", "X", "C", "V", "B", "N", "M", LV_SYMBOL_BACKSPACE, "\n",
    "123", ",", "Space", ".", "确认", ""
};

static const lv_buttonmatrix_ctrl_t g_kb_ctrl_uc[] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    KB_H_SPACER, 3, 3, 3, 3, 3, 3, 3, 3, 3, KB_H_SPACER,
    KB_CHK(3), 2, 2, 2, 2, 2, 2, 2, 3,
    KB_NR(3), 2, 7, 2, KB_CHK(3)
};

static const char * const g_kb_map_cn_lc[] = {
    "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "\n",
    " ", "a", "s", "d", "f", "g", "h", "j", "k", "l", " ", "\n",
    LV_SYMBOL_UP, "z", "x", "c", "v", "b", "n", "m", LV_SYMBOL_BACKSPACE, "\n",
    "123", "，", "空格", "。", "确认", ""
};

/* Dedicated 10-column Numbers & Symbols layer */
static const char * const g_kb_map_spec[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "\n",
    "-", "_", ":", "/", "@", "#", "$", "%", "&", "*", "\n",
    "(", ")", "+", "=", "?", "!", "'", LV_SYMBOL_NEW_LINE, LV_SYMBOL_BACKSPACE, "\n",
    "abc", ",", "Space", ".", "确认", ""
};

static const lv_buttonmatrix_ctrl_t g_kb_ctrl_spec[] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    2, 2, 2, 2, 2, 2, 2, KB_NR(2), 3,
    KB_NR(3), 2, 7, 2, KB_CHK(3)
};

#define IME_ANIM_SHOW_MS 180
#define IME_ANIM_HIDE_MS 160

static lv_obj_t * g_root;
static lv_obj_t * g_kb_en;
static lv_obj_t * g_kb_cn;
static lv_obj_t * g_ime;
static lv_obj_t * g_cand_host;
static lv_obj_t * g_cand_panel;
static lv_obj_t * g_lang_btn;
static lv_obj_t * g_lang_label;
static lv_obj_t * g_hide_btn;
static lv_obj_t * g_hide_icon;
static lv_obj_t * g_target;
static shelf_drag_bubble_t g_key_popup;
static uint32_t g_popup_last_btn = LV_BUTTONMATRIX_BUTTON_NONE;
static lv_obj_t * g_popup_last_kb;
static bool g_cn;
static bool g_open;
static bool g_animating;
static bool g_ime_clearing;
static bool g_cn_composing;
static int g_cand_page;
static char g_cand_first[8];
static lv_pinyin_dict_t * g_custom_dict;
static shelf_ime_vis_cb_t g_vis_cb;

static void hide_key_popup(void)
{
    g_popup_last_btn = LV_BUTTONMATRIX_BUTTON_NONE;
    g_popup_last_kb = NULL;
    shelf_ui_drag_bubble_hide(&g_key_popup, false);
}

static bool key_should_popup(lv_obj_t * kb, uint32_t btn_id, const char * txt)
{
    if (!kb || !txt || !txt[0]) return false;
    if (lv_buttonmatrix_has_button_ctrl(kb, btn_id, LV_BUTTONMATRIX_CTRL_HIDDEN)) return false;
    if (strcmp(txt, " ") == 0 || strcmp(txt, "Space") == 0 || strcmp(txt, "空格") == 0 ||
        strcmp(txt, "123") == 0 || strcmp(txt, "abc") == 0 || strcmp(txt, "确认") == 0 ||
        strcmp(txt, LV_SYMBOL_UP) == 0 || strcmp(txt, LV_SYMBOL_BACKSPACE) == 0 ||
        strcmp(txt, LV_SYMBOL_NEW_LINE) == 0) {
        return false;
    }
    return true;
}

static int kb_btn_width_units(lv_obj_t * kb, uint32_t btn_id)
{
    int w = 0;
    if (lv_buttonmatrix_has_button_ctrl(kb, btn_id, (lv_buttonmatrix_ctrl_t) 1)) w |= 1;
    if (lv_buttonmatrix_has_button_ctrl(kb, btn_id, (lv_buttonmatrix_ctrl_t) 2)) w |= 2;
    if (lv_buttonmatrix_has_button_ctrl(kb, btn_id, (lv_buttonmatrix_ctrl_t) 4)) w |= 4;
    if (lv_buttonmatrix_has_button_ctrl(kb, btn_id, (lv_buttonmatrix_ctrl_t) 8)) w |= 8;
    return w > 0 ? w : 1;
}

static bool kb_calc_key_anchor(lv_obj_t * kb, uint32_t target_id,
                               int32_t * out_cx, int32_t * out_y)
{
    const char * const * map = lv_buttonmatrix_get_map(kb);
    if (!map) return false;

    int num_rows = 1;
    int target_row = -1;
    int row = 0;
    uint32_t btn_id = 0;
    uint32_t row_start_id = 0;
    uint32_t target_row_start = 0;
    uint32_t target_row_end = 0;

    for (uint32_t m = 0; map[m] && map[m][0] != '\0'; m++) {
        if (strcmp(map[m], "\n") == 0) {
            if (target_row == row && target_row_end == 0) target_row_end = btn_id;
            row++;
            num_rows = row + 1;
            row_start_id = btn_id;
            continue;
        }
        if (btn_id == target_id) {
            target_row = row;
            target_row_start = row_start_id;
        }
        btn_id++;
    }
    if (target_row < 0) return false;
    if (target_row_end == 0) target_row_end = btn_id;

    int row_btn_cnt = (int) (target_row_end - target_row_start);
    if (row_btn_cnt <= 0 || num_rows <= 0) return false;

    int total_units = 0;
    int units_before = 0;
    int my_units = 1;
    int col_idx = (int) (target_id - target_row_start);
    for (uint32_t id = target_row_start; id < target_row_end; id++) {
        int u = kb_btn_width_units(kb, id);
        if (id < target_id) units_before += u;
        else if (id == target_id) my_units = u;
        total_units += u;
    }
    if (total_units <= 0) return false;

    lv_area_t a;
    lv_obj_get_coords(kb, &a);
    int32_t kb_w = lv_area_get_width(&a);
    int32_t kb_h = lv_area_get_height(&a);
    if (kb_w <= 0 || kb_h <= 0) return false;

    int32_t pad_top = lv_obj_get_style_pad_top(kb, 0);
    int32_t pad_bottom = lv_obj_get_style_pad_bottom(kb, 0);
    int32_t pad_left = lv_obj_get_style_pad_left(kb, 0);
    int32_t pad_right = lv_obj_get_style_pad_right(kb, 0);
    int32_t pad_row = lv_obj_get_style_pad_row(kb, 0);
    int32_t pad_col = lv_obj_get_style_pad_column(kb, 0);

    int32_t avail_h = kb_h - pad_top - pad_bottom - pad_row * (num_rows - 1);
    int32_t row_h = avail_h / num_rows;
    int32_t key_y = a.y1 + pad_top + target_row * (row_h + pad_row);

    int32_t avail_w = kb_w - pad_left - pad_right - pad_col * (row_btn_cnt - 1);
    int32_t key_x = a.x1 + pad_left + col_idx * pad_col + (units_before * avail_w) / total_units;
    int32_t key_w = (my_units * avail_w) / total_units;

    if (out_cx) *out_cx = key_x + key_w / 2;
    if (out_y) *out_y = key_y;
    return true;
}

static void show_key_popup_for(lv_obj_t * kb, uint32_t btn_id)
{
    if (!kb || btn_id == LV_BUTTONMATRIX_BUTTON_NONE) {
        hide_key_popup();
        return;
    }
    if (kb == g_popup_last_kb && btn_id == g_popup_last_btn && g_key_popup.visible) return;

    const char * txt = lv_buttonmatrix_get_button_text(kb, btn_id);
    if (!key_should_popup(kb, btn_id, txt)) {
        hide_key_popup();
        return;
    }

    int32_t cx = 0, ky = 0;
    if (!kb_calc_key_anchor(kb, btn_id, &cx, &ky)) {
        hide_key_popup();
        return;
    }

    g_popup_last_kb = kb;
    g_popup_last_btn = btn_id;
    shelf_ui_drag_bubble_show(&g_key_popup, cx, ky, txt, NULL, 0);
}

static void kb_popup_event_cb(lv_event_t * e)
{
    lv_obj_t * kb = lv_event_get_current_target(e);
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) {
        if (!g_open) return;
        uint32_t btn_id = lv_buttonmatrix_get_selected_button(kb);
        show_key_popup_for(kb, btn_id);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        hide_key_popup();
    }
}

static void notify_vis_cb(bool open)
{
    shelf_ime_vis_cb_t cb = g_vis_cb;
    if (cb) cb(open, open ? IME_H : 0);
}

static bool cand_slot_has_text(const char * txt)
{
    if (!txt || txt[0] == '\0') return false;
    if (txt[0] == ' ' && txt[1] == '\0') return false;
    return true;
}

static void sync_cand_visibility(bool hide_next_override)
{
    if (!g_cand_panel) return;
    int filled = 0;
    for (uint32_t i = 1; i <= LV_IME_PINYIN_CAND_TEXT_NUM; i++) {
        const char * txt = lv_buttonmatrix_get_button_text(g_cand_panel, i);
        if (cand_slot_has_text(txt)) {
            lv_buttonmatrix_clear_button_ctrl(g_cand_panel, i, LV_BUTTONMATRIX_CTRL_HIDDEN);
            filled++;
        } else {
            lv_buttonmatrix_set_button_ctrl(g_cand_panel, i, LV_BUTTONMATRIX_CTRL_HIDDEN);
        }
    }

    const char * first = lv_buttonmatrix_get_button_text(g_cand_panel, 1);
    if (cand_slot_has_text(first)) {
        snprintf(g_cand_first, sizeof(g_cand_first), "%s", first);
    } else {
        g_cand_first[0] = '\0';
    }

    /* Hide "<" on page 0; hide ">" when page is not full or at end */
    if (g_cand_page <= 0) {
        lv_buttonmatrix_set_button_ctrl(g_cand_panel, 0, LV_BUTTONMATRIX_CTRL_HIDDEN);
    } else {
        lv_buttonmatrix_clear_button_ctrl(g_cand_panel, 0, LV_BUTTONMATRIX_CTRL_HIDDEN);
    }
    if (hide_next_override || filled < LV_IME_PINYIN_CAND_TEXT_NUM) {
        lv_buttonmatrix_set_button_ctrl(g_cand_panel, LV_IME_PINYIN_CAND_TEXT_NUM + 1,
                                        LV_BUTTONMATRIX_CTRL_HIDDEN);
    } else {
        lv_buttonmatrix_clear_button_ctrl(g_cand_panel, LV_IME_PINYIN_CAND_TEXT_NUM + 1,
                                          LV_BUTTONMATRIX_CTRL_HIDDEN);
    }

    if (filled == 0) {
        lv_obj_add_flag(g_cand_panel, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_invalidate(g_cand_panel);
}

static void reset_pinyin_ime(void)
{
    g_cand_page = 0;
    g_cand_first[0] = '\0';
    if (!g_kb_cn || !g_ime) return;
    if (g_cn_composing) {
        lv_keyboard_mode_t prev = lv_keyboard_get_mode(g_kb_cn);
        g_ime_clearing = true;
        if (prev != LV_KEYBOARD_MODE_SPECIAL) {
            lv_keyboard_set_mode(g_kb_cn, LV_KEYBOARD_MODE_SPECIAL);
        }
        const char * const * map = lv_buttonmatrix_get_map(g_kb_cn);
        if (map) {
            uint32_t btn_i = 0;
            for (uint32_t m = 0; map[m] && map[m][0] != '\0'; m++) {
                if (strcmp(map[m], "\n") == 0) continue;
                if (strcmp(map[m], "abc") == 0) {
                    lv_buttonmatrix_set_selected_button(g_kb_cn, btn_i);
                    lv_obj_send_event(g_kb_cn, LV_EVENT_VALUE_CHANGED, NULL);
                    break;
                }
                btn_i++;
            }
        }
        if (prev != LV_KEYBOARD_MODE_SPECIAL) {
            lv_keyboard_set_mode(g_kb_cn, prev);
        }
        g_ime_clearing = false;
        g_cn_composing = false;
    }
    if (g_cand_panel) {
        lv_obj_add_flag(g_cand_panel, LV_OBJ_FLAG_HIDDEN);
        sync_cand_visibility(false);
    }
}

static void style_keyboard(lv_obj_t * kb)
{
    if (!kb) return;
    lv_obj_remove_style_all(kb);
    lv_obj_set_align(kb, LV_ALIGN_TOP_LEFT);
    lv_obj_set_pos(kb, KB_X, KB_Y);
    lv_obj_set_size(kb, KB_W, KB_H);
    lv_obj_clear_flag(kb, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_bg_opa(kb, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(kb, 0, 0);
    lv_obj_set_style_pad_all(kb, 0, 0);
    lv_obj_set_style_pad_row(kb, 6, 0);
    lv_obj_set_style_pad_column(kb, 4, 0);

    lv_font_t * key_font = g_font_18 ? g_font_18 : (g_font_14 ? g_font_14 : SHELF_FONT_BODY);
    if (key_font) lv_obj_set_style_text_font(kb, key_font, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(kb, lv_color_hex(SHELF_COL_SURFACE_CARD), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_text_color(kb, lv_color_hex(SHELF_COL_ON_SURFACE), LV_PART_ITEMS);
    lv_obj_set_style_radius(kb, 10, LV_PART_ITEMS);
    lv_obj_set_style_border_width(kb, 1, LV_PART_ITEMS);
    lv_obj_set_style_border_color(kb, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), LV_PART_ITEMS);

    /* Checked keys (Confirm CTA & active Shift) use tonal Acoustic Terracotta */
    lv_obj_set_style_bg_color(kb, lv_color_hex(SHELF_COL_PRIMARY_CONTAINER),
                              LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(kb, lv_color_hex(SHELF_COL_ON_PRIMARY_CONTAINER),
                                LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_color(kb, lv_color_hex(SHELF_COL_PRIMARY),
                                  LV_PART_ITEMS | LV_STATE_CHECKED);

    lv_obj_set_style_bg_color(kb, lv_color_hex(SHELF_COL_PRIMARY_CONTAINER),
                              LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_text_color(kb, lv_color_hex(SHELF_COL_ON_PRIMARY_CONTAINER),
                                LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_border_color(kb, lv_color_hex(SHELF_COL_PRIMARY),
                                  LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_keyboard_set_popovers(kb, false);
}

static void shelf_kb_pre_event_cb(lv_event_t * e)
{
    if (g_ime_clearing) return;
    lv_obj_t * kb = lv_event_get_current_target(e);
    uint32_t btn_id = lv_buttonmatrix_get_selected_button(kb);
    if (btn_id == LV_BUTTONMATRIX_BUTTON_NONE) return;

    const char * txt = lv_buttonmatrix_get_button_text(kb, btn_id);
    if (!txt || !txt[0]) return;

    bool is_cn = (kb == g_kb_cn);

    if (strcmp(txt, "123") == 0) {
        if (is_cn) reset_pinyin_ime();
        lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_SPECIAL);
        lv_event_stop_processing(e);
        return;
    }

    if (strcmp(txt, "abc") == 0) {
        if (is_cn) reset_pinyin_ime();
        lv_keyboard_set_mode(kb, is_cn ? LV_KEYBOARD_MODE_USER_1 : LV_KEYBOARD_MODE_TEXT_LOWER);
        lv_event_stop_processing(e);
        return;
    }

    if (strcmp(txt, LV_SYMBOL_UP) == 0) {
        if (is_cn) reset_pinyin_ime();
        lv_keyboard_mode_t cur = lv_keyboard_get_mode(kb);
        if (cur == LV_KEYBOARD_MODE_TEXT_UPPER) {
            lv_keyboard_set_mode(kb, is_cn ? LV_KEYBOARD_MODE_USER_1 : LV_KEYBOARD_MODE_TEXT_LOWER);
        } else {
            lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_UPPER);
        }
        lv_event_stop_processing(e);
        return;
    }

    if (strcmp(txt, "确认") == 0) {
        if (is_cn) reset_pinyin_ime();
        lv_obj_t * ta = lv_keyboard_get_textarea(kb);
        lv_event_stop_processing(e);
        lv_result_t res = lv_obj_send_event(kb, LV_EVENT_READY, NULL);
        if (res == LV_RESULT_OK && ta && lv_obj_is_valid(ta)) {
            lv_obj_send_event(ta, LV_EVENT_READY, NULL);
        }
        return;
    }

    lv_obj_t * ta = lv_keyboard_get_textarea(kb);
    if (!ta || !lv_obj_is_valid(ta)) {
        lv_event_stop_processing(e);
        return;
    }

    if (strcmp(txt, LV_SYMBOL_BACKSPACE) == 0) {
        lv_textarea_delete_char(ta);
        if (is_cn) g_cand_page = 0;
        /* Allow lv_ime_pinyin_kb_event to update pinyin buffer & candidates */
        return;
    }

    if (strcmp(txt, LV_SYMBOL_NEW_LINE) == 0) {
        if (is_cn) reset_pinyin_ime();
        lv_textarea_add_char(ta, '\n');
        if (lv_textarea_get_one_line(ta)) {
            lv_obj_send_event(ta, LV_EVENT_READY, NULL);
        }
        lv_event_stop_processing(e);
        return;
    }

    if (strcmp(txt, "Space") == 0 || strcmp(txt, "空格") == 0) {
        if (is_cn) reset_pinyin_ime();
        lv_textarea_add_char(ta, ' ');
        lv_event_stop_processing(e);
        return;
    }

    /* Regular character (letter, digit, punctuation) */
    if (is_cn) {
        bool is_pinyin_letter = (txt[0] >= 'a' && txt[0] <= 'z' && txt[1] == '\0');
        if (!is_pinyin_letter) {
            reset_pinyin_ime();
            lv_textarea_add_text(ta, txt);
            lv_event_stop_processing(e);
            return;
        }
        g_cn_composing = true;
        g_cand_page = 0;
    }
    lv_textarea_add_text(ta, txt);
}

static void shelf_kb_cn_post_event_cb(lv_event_t * e)
{
    (void) e;
    if (g_ime_clearing) return;
    if (g_cand_panel && !lv_obj_has_flag(g_cand_panel, LV_OBJ_FLAG_HIDDEN)) {
        sync_cand_visibility(false);
    }
}

static void cand_post_event_cb(lv_event_t * e)
{
    lv_obj_t * cp = lv_event_get_current_target(e);
    uint32_t id = lv_buttonmatrix_get_selected_button(cp);
    if (id == 0) {
        if (g_cand_page > 0) g_cand_page--;
        sync_cand_visibility(false);
    } else if (id == (LV_IME_PINYIN_CAND_TEXT_NUM + 1)) {
        const char * now_first = lv_buttonmatrix_get_button_text(cp, 1);
        bool moved = cand_slot_has_text(now_first) && strcmp(now_first, g_cand_first) != 0;
        if (moved) {
            g_cand_page++;
            sync_cand_visibility(false);
        } else {
            sync_cand_visibility(true);
        }
    } else if (id != LV_BUTTONMATRIX_BUTTON_NONE) {
        /* A candidate was committed */
        g_cand_page = 0;
        g_cn_composing = false;
        sync_cand_visibility(false);
    }
}

static void update_lang_button(void)
{
    if (!g_lang_label || !g_lang_btn) return;
    lv_label_set_text(g_lang_label, g_cn ? "中" : "英");
    if (g_cn) {
        lv_obj_set_style_bg_color(g_lang_btn, lv_color_hex(SHELF_COL_PRIMARY), 0);
        lv_obj_set_style_border_width(g_lang_btn, 0, 0);
        lv_obj_set_style_text_color(g_lang_label, lv_color_hex(SHELF_COL_ON_PRIMARY), 0);
    } else {
        lv_obj_set_style_bg_color(g_lang_btn, lv_color_hex(SHELF_COL_SURFACE_CARD), 0);
        lv_obj_set_style_border_width(g_lang_btn, 1, 0);
        lv_obj_set_style_border_color(g_lang_btn, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);
        lv_obj_set_style_text_color(g_lang_label, lv_color_hex(SHELF_COL_ON_SURFACE), 0);
    }
    lv_obj_set_style_bg_opa(g_lang_btn, LV_OPA_COVER, 0);
}

static void refresh_kb_colors(lv_obj_t * kb)
{
    if (!kb || !lv_obj_is_valid(kb)) return;
    lv_obj_set_style_bg_color(kb, lv_color_hex(SHELF_COL_SURFACE_CARD), LV_PART_ITEMS);
    lv_obj_set_style_text_color(kb, lv_color_hex(SHELF_COL_ON_SURFACE), LV_PART_ITEMS);
    lv_obj_set_style_border_color(kb, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), LV_PART_ITEMS);

    lv_obj_set_style_bg_color(kb, lv_color_hex(SHELF_COL_PRIMARY_CONTAINER),
                              LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(kb, lv_color_hex(SHELF_COL_ON_PRIMARY_CONTAINER),
                                LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_color(kb, lv_color_hex(SHELF_COL_PRIMARY),
                                  LV_PART_ITEMS | LV_STATE_CHECKED);

    lv_obj_set_style_bg_color(kb, lv_color_hex(SHELF_COL_PRIMARY_CONTAINER),
                              LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_text_color(kb, lv_color_hex(SHELF_COL_ON_PRIMARY_CONTAINER),
                                LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_border_color(kb, lv_color_hex(SHELF_COL_PRIMARY),
                                  LV_PART_ITEMS | LV_STATE_PRESSED);
}

static void apply_ime_theme(void * ud)
{
    (void) ud;
    if (!g_root || !lv_obj_is_valid(g_root)) return;

    lv_obj_set_style_bg_color(g_root, lv_color_hex(SHELF_COL_SURFACE_CONTAINER), 0);
    lv_obj_set_style_border_color(g_root, lv_color_hex(SHELF_COL_OUTLINE), 0);

    if (g_cand_host && lv_obj_is_valid(g_cand_host)) {
        lv_obj_set_style_bg_color(g_cand_host, lv_color_hex(SHELF_COL_SURFACE_CARD), 0);
        lv_obj_set_style_border_color(g_cand_host, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);
    }
    if (g_hide_btn && lv_obj_is_valid(g_hide_btn)) {
        lv_obj_set_style_bg_color(g_hide_btn, lv_color_hex(SHELF_COL_SURFACE_CARD), 0);
        lv_obj_set_style_border_color(g_hide_btn, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);
    }
    if (g_hide_icon && lv_obj_is_valid(g_hide_icon)) {
        lv_obj_set_style_image_recolor(g_hide_icon, lv_color_hex(SHELF_COL_ON_SURFACE_VARIANT), 0);
    }

    update_lang_button();
    refresh_kb_colors(g_kb_en);
    refresh_kb_colors(g_kb_cn);

    if (g_cand_panel && lv_obj_is_valid(g_cand_panel)) {
        lv_obj_set_style_text_color(g_cand_panel, lv_color_hex(SHELF_COL_ON_SURFACE), LV_PART_ITEMS);
        lv_obj_set_style_bg_color(g_cand_panel, lv_color_hex(SHELF_COL_SURFACE_LOW), LV_PART_ITEMS);
        lv_obj_set_style_bg_color(g_cand_panel, lv_color_hex(SHELF_COL_PRIMARY_CONTAINER),
                                  LV_PART_ITEMS | LV_STATE_PRESSED);
        lv_obj_set_style_text_color(g_cand_panel, lv_color_hex(SHELF_COL_ON_PRIMARY_CONTAINER),
                                    LV_PART_ITEMS | LV_STATE_PRESSED);
    }

    if (g_key_popup.box && lv_obj_is_valid(g_key_popup.box)) {
        g_key_popup.last_bg = SHELF_COL_SURFACE_CARD;
        lv_obj_set_style_bg_color(g_key_popup.box, lv_color_hex(SHELF_COL_SURFACE_CARD), 0);
        lv_obj_set_style_border_color(g_key_popup.box, lv_color_hex(SHELF_COL_PRIMARY), 0);
    }
    if (g_key_popup.lbl && lv_obj_is_valid(g_key_popup.lbl)) {
        lv_obj_set_style_text_color(g_key_popup.lbl, lv_color_hex(SHELF_COL_ON_SURFACE), 0);
    }

    if (g_open) lv_obj_invalidate(g_root);
}

static void show_anim_done(lv_anim_t * a)
{
    (void) a;
    g_animating = false;
    if (!g_open && g_root && lv_obj_is_valid(g_root)) {
        lv_obj_add_flag(g_root, LV_OBJ_FLAG_HIDDEN);
    }
}

static void animate_to(bool open)
{
    if (!g_root) return;
    g_animating = true;
    shelf_anim_move_y(g_root, open ? IME_Y : SHELF_H,
                      open ? IME_ANIM_SHOW_MS : IME_ANIM_HIDE_MS, show_anim_done);
}

static void apply_keyboard_target(lv_obj_t * ta)
{
    if (g_kb_en) lv_keyboard_set_textarea(g_kb_en, ta);
    if (g_kb_cn) lv_keyboard_set_textarea(g_kb_cn, ta);
}

static void switch_language(bool cn)
{
    hide_key_popup();
    if (g_cn != cn) reset_pinyin_ime();
    g_cn = cn;
    if (g_kb_en) {
        if (cn) {
            lv_obj_add_flag(g_kb_en, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_keyboard_set_mode(g_kb_en, LV_KEYBOARD_MODE_TEXT_LOWER);
            lv_obj_remove_flag(g_kb_en, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (g_kb_cn) {
        if (cn) {
            lv_keyboard_set_mode(g_kb_cn, LV_KEYBOARD_MODE_USER_1);
            lv_obj_remove_flag(g_kb_cn, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(g_kb_cn, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (!cn && g_cand_panel) lv_obj_add_flag(g_cand_panel, LV_OBJ_FLAG_HIDDEN);
    if (g_target) apply_keyboard_target(g_target);
    update_lang_button();
}

void shelf_ime_show(lv_obj_t * textarea)
{
    if (!g_root) return;
    if (!textarea) textarea = g_target;
    if (!textarea || !lv_obj_is_valid(textarea)) return;
    hide_key_popup();

    bool was_open = g_open;
    bool was_animating = g_animating;
    lv_anim_delete(g_root, NULL);
    g_animating = false;

    if (g_target != textarea) reset_pinyin_ime();
    g_target = textarea;
    apply_keyboard_target(textarea);
    lv_obj_remove_flag(g_root, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_root);
    g_open = true;
    switch_language(g_cn);
    if (was_animating) {
        /* Seamless reversal if interrupting an active slide-down */
        animate_to(true);
    } else if (!was_open) {
        lv_obj_set_y(g_root, SHELF_H);
        animate_to(true);
    } else {
        lv_obj_set_y(g_root, IME_Y);
    }
    notify_vis_cb(true);
}

void shelf_ime_hide(void)
{
    if (!g_root) return;
    hide_key_popup();
    bool was_open = g_open;
    reset_pinyin_ime();
    g_open = false;
    if (g_cand_panel) lv_obj_add_flag(g_cand_panel, LV_OBJ_FLAG_HIDDEN);
    if (g_kb_en) lv_keyboard_set_textarea(g_kb_en, NULL);
    if (g_kb_cn) lv_keyboard_set_textarea(g_kb_cn, NULL);
    g_target = NULL;
    if (was_open) {
        notify_vis_cb(false);
        animate_to(false);
    } else if (!g_animating) {
        lv_obj_add_flag(g_root, LV_OBJ_FLAG_HIDDEN);
    }
}

bool shelf_ime_is_open(void)
{
    return g_open;
}

int shelf_ime_panel_height(void)
{
    return g_open ? IME_H : 0;
}

void shelf_ime_set_vis_cb(shelf_ime_vis_cb_t cb)
{
    g_vis_cb = cb;
}

lv_obj_t * shelf_ime_target(void)
{
    return g_target;
}

void shelf_ime_set_dict(lv_pinyin_dict_t * dict)
{
    g_custom_dict = dict;
    if (g_ime && dict) lv_ime_pinyin_set_dict(g_ime, dict);
}

#ifdef HOST_PREVIEW
void shelf_ime_preview_set_cn(bool cn)
{
    switch_language(cn);
}

void shelf_ime_preview_type(const char * letters)
{
    if (!g_kb_cn || !letters) return;
    for (const char * p = letters; *p; p++) {
        for (uint32_t i = 0; i < 48; i++) {
            const char * txt = lv_buttonmatrix_get_button_text(g_kb_cn, i);
            if (!txt) break;
            if (txt[0] != *p || txt[1] != '\0') continue;
            lv_buttonmatrix_set_selected_button(g_kb_cn, i);
            lv_obj_send_event(g_kb_cn, LV_EVENT_VALUE_CHANGED, NULL);
            break;
        }
    }
}

void shelf_ime_preview_press_key(const char * key)
{
    if (!key || !key[0]) {
        hide_key_popup();
        return;
    }
    lv_obj_t * kb = g_cn ? g_kb_cn : g_kb_en;
    if (!kb || !g_root) return;
    lv_obj_update_layout(g_root);
    lv_obj_update_layout(kb);

    const char * const * map = lv_buttonmatrix_get_map(kb);
    if (!map) return;
    uint32_t btn_id = 0;
    for (uint32_t m = 0; map[m] && map[m][0] != '\0'; m++) {
        if (strcmp(map[m], "\n") == 0) continue;
        if (strcmp(map[m], key) == 0 &&
            !lv_buttonmatrix_has_button_ctrl(kb, btn_id, LV_BUTTONMATRIX_CTRL_HIDDEN)) {
            lv_buttonmatrix_set_selected_button(kb, btn_id);
            g_popup_last_btn = LV_BUTTONMATRIX_BUTTON_NONE;
            show_key_popup_for(kb, btn_id);
            return;
        }
        btn_id++;
    }
}
#endif

static void lang_clicked_cb(lv_event_t * e)
{
    (void) e;
    switch_language(!g_cn);
}

static void hide_clicked_cb(lv_event_t * e)
{
    (void) e;
    shelf_ime_hide();
}

static void ta_focus_cb(lv_event_t * e)
{
    lv_obj_t * ta = (lv_obj_t *) lv_event_get_user_data(e);
    shelf_ime_show(ta);
}

static void ta_delete_cb(lv_event_t * e)
{
    lv_obj_t * ta = (lv_obj_t *) lv_event_get_user_data(e);
    if (g_target == ta) {
        if (g_kb_en) lv_keyboard_set_textarea(g_kb_en, NULL);
        if (g_kb_cn) lv_keyboard_set_textarea(g_kb_cn, NULL);
        g_target = NULL;
        shelf_ime_hide();
    }
}

static void kb_done_cb(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_READY || code == LV_EVENT_CANCEL) {
        lv_obj_t * ta = g_target;
        shelf_ime_hide();
        if (ta && lv_obj_is_valid(ta)) lv_obj_clear_state(ta, LV_STATE_FOCUSED);
    }
}

void shelf_ime_attach(lv_obj_t * textarea)
{
    if (!textarea) return;
    lv_obj_add_event_cb(textarea, ta_focus_cb, LV_EVENT_CLICKED, textarea);
    lv_obj_add_event_cb(textarea, ta_focus_cb, LV_EVENT_FOCUSED, textarea);
    lv_obj_add_event_cb(textarea, ta_delete_cb, LV_EVENT_DELETE, textarea);
}

void shelf_ime_detach(lv_obj_t * textarea)
{
    if (!textarea || !lv_obj_is_valid(textarea)) return;
    lv_obj_remove_event_cb_with_user_data(textarea, ta_focus_cb, textarea);
    lv_obj_remove_event_cb_with_user_data(textarea, ta_delete_cb, textarea);
    if (g_target == textarea) shelf_ime_hide();
}

void shelf_ime_init(void)
{
    if (g_root) return;
    if (!g_shelf_styles.initialized) shelf_theme_init();

    /* Warm Stone deck (#EAE7E1) with crisp 1px #CBC6BC hairline border; extends
     * +24px below viewport so top corners are 24px rounded and bottom is flush. */
    g_root = shelf_ui_box(lv_layer_top(), 0, SHELF_H, IME_W, IME_H + 24);
    lv_obj_add_flag(g_root, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_root, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_bg_color(g_root, lv_color_hex(SHELF_COL_SURFACE_CONTAINER), 0);
    lv_obj_set_style_bg_opa(g_root, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_root, SHELF_RAD_XL, 0);
    lv_obj_set_style_border_width(g_root, 1, 0);
    lv_obj_set_style_border_color(g_root, lv_color_hex(SHELF_COL_OUTLINE), 0);
    lv_obj_set_style_border_opa(g_root, LV_OPA_COVER, 0);

    /* 44px Toolbar with >=44px hit targets and single keyboard_hide button */
    lv_obj_t * bar = shelf_ui_box(g_root, 0, BAR_Y, IME_W, BAR_H);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_CLICKABLE);

    g_lang_btn = shelf_ui_box(bar, 8, 0, 64, 44);
    lv_obj_add_flag(g_lang_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_lang_btn, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_radius(g_lang_btn, 14, 0);
    lv_obj_add_style(g_lang_btn, &g_shelf_styles.pressed_tonal, LV_STATE_PRESSED);
    lv_obj_add_event_cb(g_lang_btn, lang_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_lang_label = shelf_ui_label(g_lang_btn, "英", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_center(g_lang_label);

    g_cand_host = shelf_ui_box(bar, 78, 0, 330, 44);
    lv_obj_clear_flag(g_cand_host, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_cand_host, lv_color_hex(SHELF_COL_SURFACE_CARD), 0);
    lv_obj_set_style_bg_opa(g_cand_host, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_cand_host, 14, 0);
    lv_obj_set_style_border_width(g_cand_host, 1, 0);
    lv_obj_set_style_border_color(g_cand_host, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);

    g_hide_btn = shelf_ui_box(bar, 414, 0, 58, 44);
    lv_obj_add_flag(g_hide_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_hide_btn, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_bg_color(g_hide_btn, lv_color_hex(SHELF_COL_SURFACE_CARD), 0);
    lv_obj_set_style_bg_opa(g_hide_btn, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_hide_btn, 14, 0);
    lv_obj_set_style_border_width(g_hide_btn, 1, 0);
    lv_obj_set_style_border_color(g_hide_btn, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);
    lv_obj_add_style(g_hide_btn, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_event_cb(g_hide_btn, hide_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_hide_icon = shelf_ui_icon(g_hide_btn, "keyboard_hide", 0, 0, 24,
                                SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_center(g_hide_icon);

    /* English 10-column mobile keyboard */
    g_kb_en = lv_keyboard_create(g_root);
    lv_obj_remove_event_cb(g_kb_en, lv_keyboard_def_event_cb);
    lv_keyboard_set_map(g_kb_en, LV_KEYBOARD_MODE_TEXT_LOWER, g_kb_map_en_lc, g_kb_ctrl_lc);
    lv_keyboard_set_map(g_kb_en, LV_KEYBOARD_MODE_TEXT_UPPER, g_kb_map_en_uc, g_kb_ctrl_uc);
    lv_keyboard_set_map(g_kb_en, LV_KEYBOARD_MODE_SPECIAL, g_kb_map_spec, g_kb_ctrl_spec);
    lv_keyboard_set_map(g_kb_en, LV_KEYBOARD_MODE_USER_1, g_kb_map_cn_lc, g_kb_ctrl_lc);
    style_keyboard(g_kb_en);
    lv_obj_add_event_cb(g_kb_en, shelf_kb_pre_event_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(g_kb_en, kb_popup_event_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_kb_en, kb_popup_event_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(g_kb_en, kb_popup_event_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(g_kb_en, kb_popup_event_cb, LV_EVENT_PRESS_LOST, NULL);
    lv_obj_add_event_cb(g_kb_en, kb_done_cb, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(g_kb_en, kb_done_cb, LV_EVENT_CANCEL, NULL);

    /* Chinese 10-column mobile keyboard + LVGL pinyin IME */
    g_kb_cn = lv_keyboard_create(g_root);
    lv_obj_remove_event_cb(g_kb_cn, lv_keyboard_def_event_cb);
    style_keyboard(g_kb_cn);
    lv_keyboard_set_mode(g_kb_cn, LV_KEYBOARD_MODE_USER_1);
    lv_obj_add_event_cb(g_kb_cn, shelf_kb_pre_event_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(g_kb_cn, kb_popup_event_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(g_kb_cn, kb_popup_event_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(g_kb_cn, kb_popup_event_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(g_kb_cn, kb_popup_event_cb, LV_EVENT_PRESS_LOST, NULL);
    lv_obj_add_event_cb(g_kb_cn, kb_done_cb, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(g_kb_cn, kb_done_cb, LV_EVENT_CANCEL, NULL);
    lv_obj_add_flag(g_kb_cn, LV_OBJ_FLAG_HIDDEN);

    /* Floating Porcelain keycap preview bubble on lv_layer_top() so row-0 keys pop cleanly */
    shelf_ui_drag_bubble_init(&g_key_popup, lv_layer_top(), SHELF_BUBBLE_KEYCAP, false);

    g_ime = lv_ime_pinyin_create(g_root);
    lv_font_t * cand_font = g_font_18 ? g_font_18 : SHELF_FONT_BODY;
    if (cand_font) lv_obj_set_style_text_font(g_ime, cand_font, 0);
    lv_ime_pinyin_set_keyboard(g_ime, g_kb_cn);
    /* Register post-handler AFTER lv_ime_pinyin_set_keyboard so empty candidate slots
     * are hidden immediately after lv_ime_pinyin refreshes the candidate buffer. */
    lv_obj_add_event_cb(g_kb_cn, shelf_kb_cn_post_event_cb, LV_EVENT_VALUE_CHANGED, NULL);
    if (g_custom_dict) lv_ime_pinyin_set_dict(g_ime, g_custom_dict);

    g_cand_panel = lv_ime_pinyin_get_cand_panel(g_ime);
    if (g_cand_panel) {
        lv_obj_set_parent(g_cand_panel, g_cand_host);
        lv_obj_set_pos(g_cand_panel, 2, 2);
        lv_obj_set_size(g_cand_panel, 324, 38);
        lv_obj_set_style_bg_opa(g_cand_panel, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(g_cand_panel, 0, 0);
        lv_obj_set_style_pad_all(g_cand_panel, 2, 0);
        lv_obj_set_style_pad_column(g_cand_panel, 4, 0);
        if (cand_font) {
            lv_obj_set_style_text_font(g_cand_panel, cand_font, 0);
            lv_obj_set_style_text_font(g_cand_panel, cand_font, LV_PART_ITEMS);
        }
        lv_obj_set_style_text_color(g_cand_panel, lv_color_hex(SHELF_COL_ON_SURFACE), LV_PART_ITEMS);
        lv_obj_set_style_bg_color(g_cand_panel, lv_color_hex(SHELF_COL_SURFACE_LOW), LV_PART_ITEMS);
        lv_obj_set_style_bg_opa(g_cand_panel, LV_OPA_COVER, LV_PART_ITEMS);
        lv_obj_set_style_radius(g_cand_panel, 10, LV_PART_ITEMS);
        lv_obj_set_style_border_width(g_cand_panel, 0, LV_PART_ITEMS);
        lv_obj_set_style_bg_color(g_cand_panel, lv_color_hex(SHELF_COL_PRIMARY_CONTAINER),
                                  LV_PART_ITEMS | LV_STATE_PRESSED);
        lv_obj_set_style_text_color(g_cand_panel, lv_color_hex(SHELF_COL_ON_PRIMARY_CONTAINER),
                                    LV_PART_ITEMS | LV_STATE_PRESSED);
        lv_obj_add_event_cb(g_cand_panel, cand_post_event_cb, LV_EVENT_VALUE_CHANGED, NULL);
        lv_obj_add_flag(g_cand_panel, LV_OBJ_FLAG_HIDDEN);
        sync_cand_visibility(false);
    }

    g_cn = false;
    g_cn_composing = false;
    g_cand_page = 0;
    update_lang_button();
    lv_obj_add_flag(g_root, LV_OBJ_FLAG_HIDDEN);
    g_open = false;
    shelf_svc_add_theme_listener(apply_ime_theme, NULL);
}
