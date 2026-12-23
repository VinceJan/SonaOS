#include "shelf_ui_kit.h"
#include "shelf_ime.h"

#include <stdio.h>
#include <string.h>

#define IME_W 480
#define IME_H 438
#define IME_Y (SHELF_H - IME_H)
#define BAR_Y 8
#define BAR_H 48
#define KB_X  12
#define KB_Y  62
#define KB_W  (IME_W - 24)
#define KB_H  (IME_H - KB_Y - 10)

static lv_obj_t * g_root;
static lv_obj_t * g_kb_en;
static lv_obj_t * g_kb_cn;
static lv_obj_t * g_ime;
static lv_obj_t * g_cand_host;
static lv_obj_t * g_cand_panel;
static lv_obj_t * g_lang_btn;
static lv_obj_t * g_lang_label;
static lv_obj_t * g_hide_btn;
static lv_obj_t * g_target;
static bool g_cn;
static bool g_open;
static bool g_animating;
static lv_pinyin_dict_t * g_custom_dict;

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
    lv_obj_set_style_pad_column(kb, 5, 0);

    lv_font_t * key_font = g_font_18 ? g_font_18 : (g_font_14 ? g_font_14 : SHELF_FONT_BODY);
    if (key_font) lv_obj_set_style_text_font(kb, key_font, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(kb, lv_color_hex(SHELF_COL_SURFACE_CARD), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_text_color(kb, lv_color_hex(SHELF_COL_ON_SURFACE), LV_PART_ITEMS);
    lv_obj_set_style_radius(kb, 10, LV_PART_ITEMS);
    lv_obj_set_style_border_width(kb, 1, LV_PART_ITEMS);
    lv_obj_set_style_border_color(kb, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(kb, lv_color_hex(SHELF_COL_PRIMARY_CONTAINER),
                              LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_text_color(kb, lv_color_hex(SHELF_COL_ON_PRIMARY_CONTAINER),
                                LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_border_color(kb, lv_color_hex(SHELF_COL_PRIMARY),
                                  LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_keyboard_set_popovers(kb, false);
    lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_LOWER);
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

static void show_anim_done(lv_anim_t * a)
{
    (void) a;
    g_animating = false;
}

static void animate_to(bool open)
{
    if (!g_root) return;
    g_animating = true;
    shelf_anim_move_y(g_root, open ? IME_Y : SHELF_H,
                      open ? SHELF_ANIM_SHEET_MS : 150, show_anim_done);
}

static void apply_keyboard_target(lv_obj_t * ta)
{
    if (g_kb_en) lv_keyboard_set_textarea(g_kb_en, ta);
    if (g_kb_cn) lv_keyboard_set_textarea(g_kb_cn, ta);
}

static void switch_language(bool cn)
{
    g_cn = cn;
    if (g_kb_en) {
        if (cn) lv_obj_add_flag(g_kb_en, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(g_kb_en, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_kb_cn) {
        if (cn) lv_obj_remove_flag(g_kb_cn, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(g_kb_cn, LV_OBJ_FLAG_HIDDEN);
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
    bool was_open = g_open;
    g_target = textarea;
    apply_keyboard_target(textarea);
    lv_obj_remove_flag(g_root, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(g_root);
    g_open = true;
    switch_language(g_cn);
    if (g_animating) {
        animate_to(true);
    } else if (!was_open) {
        lv_obj_set_y(g_root, SHELF_H);
        animate_to(true);
    } else {
        lv_obj_set_y(g_root, IME_Y);
    }
}

void shelf_ime_hide(void)
{
    if (!g_root) return;
    g_open = false;
    if (g_cand_panel) lv_obj_add_flag(g_cand_panel, LV_OBJ_FLAG_HIDDEN);
    if (g_kb_en) lv_keyboard_set_textarea(g_kb_en, NULL);
    if (g_kb_cn) lv_keyboard_set_textarea(g_kb_cn, NULL);
    lv_obj_add_flag(g_root, LV_OBJ_FLAG_HIDDEN);
    g_target = NULL;
}

bool shelf_ime_is_open(void)
{
    return g_open;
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
            if (!txt || txt[0] != *p || txt[1] != '\0') continue;
            lv_buttonmatrix_set_selected_button(g_kb_cn, i);
            lv_obj_send_event(g_kb_cn, LV_EVENT_VALUE_CHANGED, NULL);
            break;
        }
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

    /* 48px Toolbar with >=44px hit targets */
    lv_obj_t * bar = shelf_ui_box(g_root, 0, BAR_Y, IME_W, BAR_H);
    lv_obj_clear_flag(bar, LV_OBJ_FLAG_CLICKABLE);

    g_lang_btn = shelf_ui_box(bar, 12, 2, 64, 44);
    lv_obj_add_flag(g_lang_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_lang_btn, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_radius(g_lang_btn, 14, 0);
    lv_obj_add_style(g_lang_btn, &g_shelf_styles.pressed_tonal, LV_STATE_PRESSED);
    lv_obj_add_event_cb(g_lang_btn, lang_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    g_lang_label = shelf_ui_label(g_lang_btn, "英", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_center(g_lang_label);

    g_cand_host = shelf_ui_box(bar, 84, 2, 316, 44);
    lv_obj_clear_flag(g_cand_host, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(g_cand_host, lv_color_hex(SHELF_COL_SURFACE_CARD), 0);
    lv_obj_set_style_bg_opa(g_cand_host, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_cand_host, 14, 0);
    lv_obj_set_style_border_width(g_cand_host, 1, 0);
    lv_obj_set_style_border_color(g_cand_host, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);

    g_hide_btn = shelf_ui_box(bar, 408, 2, 60, 44);
    lv_obj_add_flag(g_hide_btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(g_hide_btn, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_style_bg_color(g_hide_btn, lv_color_hex(SHELF_COL_SURFACE_CARD), 0);
    lv_obj_set_style_bg_opa(g_hide_btn, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(g_hide_btn, 14, 0);
    lv_obj_set_style_border_width(g_hide_btn, 1, 0);
    lv_obj_set_style_border_color(g_hide_btn, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);
    lv_obj_add_style(g_hide_btn, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
    lv_obj_add_event_cb(g_hide_btn, hide_clicked_cb, LV_EVENT_SHORT_CLICKED, NULL);
    lv_obj_t * hi = shelf_ui_icon(g_hide_btn, "keyboard_hide", 18, 10, 24,
                                  SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_center(hi);

    /* English keyboard */
    g_kb_en = lv_keyboard_create(g_root);
    style_keyboard(g_kb_en);
    lv_obj_add_event_cb(g_kb_en, kb_done_cb, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(g_kb_en, kb_done_cb, LV_EVENT_CANCEL, NULL);

    /* Chinese keyboard + LVGL pinyin IME */
    g_kb_cn = lv_keyboard_create(g_root);
    style_keyboard(g_kb_cn);
    lv_obj_add_event_cb(g_kb_cn, kb_done_cb, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(g_kb_cn, kb_done_cb, LV_EVENT_CANCEL, NULL);
    lv_obj_add_flag(g_kb_cn, LV_OBJ_FLAG_HIDDEN);

    g_ime = lv_ime_pinyin_create(g_root);
    lv_font_t * cand_font = g_font_18 ? g_font_18 : SHELF_FONT_BODY;
    if (cand_font) lv_obj_set_style_text_font(g_ime, cand_font, 0);
    lv_ime_pinyin_set_keyboard(g_ime, g_kb_cn);
    if (g_custom_dict) lv_ime_pinyin_set_dict(g_ime, g_custom_dict);
    g_cand_panel = lv_ime_pinyin_get_cand_panel(g_ime);
    if (g_cand_panel) {
        lv_obj_set_parent(g_cand_panel, g_cand_host);
        lv_obj_set_pos(g_cand_panel, 2, 2);
        lv_obj_set_size(g_cand_panel, 310, 38);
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
        lv_obj_add_flag(g_cand_panel, LV_OBJ_FLAG_HIDDEN);
    }

    g_cn = false;
    update_lang_button();
    lv_obj_add_flag(g_root, LV_OBJ_FLAG_HIDDEN);
    g_open = false;
}
