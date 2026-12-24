#include "shelf_ui_kit.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "shelf_pinyin_lut.inc"

static lv_style_t s_press_nudge_1px;
static bool s_kit_styles_ready;

static void ensure_theme(void)
{
    if (!g_shelf_styles.initialized) shelf_theme_init();
    if (!s_kit_styles_ready) {
        lv_style_init(&s_press_nudge_1px);
        lv_style_set_translate_y(&s_press_nudge_1px, 1);
        s_kit_styles_ready = true;
    }
}

/* ======================================================== 1. Core Primitives */

lv_obj_t * shelf_ui_box(lv_obj_t * parent, int x, int y, int w, int h)
{
    lv_obj_t * o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

lv_obj_t * shelf_ui_label(lv_obj_t * parent, const char * text, lv_font_t * font, uint32_t color)
{
    lv_obj_t * l = lv_label_create(parent);
    lv_label_set_text(l, text ? text : "");
    if (font) lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    return l;
}

lv_obj_t * shelf_ui_divider(lv_obj_t * parent, int x, int y, int w, bool dark)
{
    ensure_theme();
    lv_obj_t * d = shelf_ui_box(parent, x, y, w, 1);
    lv_obj_add_style(d, dark ? &g_shelf_styles.divider_dark : &g_shelf_styles.divider_light, 0);
    lv_obj_clear_flag(d, LV_OBJ_FLAG_CLICKABLE);
    return d;
}

lv_obj_t * shelf_ui_icon(lv_obj_t * parent, const char * name, int x, int y, int size, uint32_t color)
{
    lv_obj_t * img = shelf_icon_create(parent, name, x, y, size);
    lv_obj_set_style_image_recolor(img, lv_color_hex(color), 0);
    lv_obj_set_style_image_recolor_opa(img, LV_OPA_COVER, 0);
    return img;
}

lv_obj_t * shelf_ui_scroll_col(lv_obj_t * parent, int x, int y, int w, int h)
{
    lv_obj_t * sc = lv_obj_create(parent);
    lv_obj_remove_style_all(sc);
    lv_obj_set_pos(sc, x, y);
    lv_obj_set_size(sc, w, h);
    lv_obj_add_flag(sc, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(sc, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(sc, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_bg_opa(sc, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(sc, LV_OBJ_FLAG_GESTURE_BUBBLE);
    return sc;
}

void shelf_ui_apply_page(lv_obj_t * parent, bool dark)
{
    if (!parent) return;
    ensure_theme();
    /* Clear any local bg/gradient properties inherited from g_app_view so the
     * shared static page style takes effect cleanly without local overrides. */
    lv_obj_remove_local_style_prop(parent, LV_STYLE_BG_COLOR, 0);
    lv_obj_remove_local_style_prop(parent, LV_STYLE_BG_GRAD_COLOR, 0);
    lv_obj_remove_local_style_prop(parent, LV_STYLE_BG_GRAD_DIR, 0);
    lv_obj_remove_local_style_prop(parent, LV_STYLE_BG_OPA, 0);
    lv_obj_remove_local_style_prop(parent, LV_STYLE_RADIUS, 0);
    lv_obj_remove_style(parent, &g_shelf_styles.page_light, 0);
    lv_obj_remove_style(parent, &g_shelf_styles.page_dark, 0);
    lv_obj_add_style(parent, dark ? &g_shelf_styles.page_dark : &g_shelf_styles.page_light, 0);
}

lv_obj_t * shelf_ui_page_create(lv_obj_t * parent, bool dark)
{
    lv_obj_t * page = shelf_ui_box(parent, 0, 0, SHELF_W, SHELF_H);
    shelf_ui_apply_page(page, dark);
    return page;
}

size_t shelf_utf8_first_char(const char * s, char * out, size_t out_sz)
{
    if (!out || out_sz == 0) return 0;
    out[0] = '\0';
    if (!s) return 0;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return 0;

    unsigned char c = (unsigned char) s[0];
    size_t n = 1;
    if ((c & 0xE0u) == 0xC0u) n = 2;
    else if ((c & 0xF0u) == 0xE0u) n = 3;
    else if ((c & 0xF8u) == 0xF0u) n = 4;

    if (n >= out_sz) n = out_sz - 1;
    size_t i = 0;
    out[i++] = s[0];
    while (i < n && s[i] && (((unsigned char) s[i]) & 0xC0u) == 0x80u) {
        out[i] = s[i];
        i++;
    }
    out[i] = '\0';
    return i;
}

/* =================================================== 2. Headers & Home Bar */

shelf_header_t shelf_ui_header_large(lv_obj_t * parent, const char * title,
                                     const char * subtitle,
                                     const char * action_icon, const char * action_label,
                                     lv_event_cb_t action_cb, void * user_data)
{
    ensure_theme();
    shelf_header_t hdr = {0};

    hdr.box = shelf_ui_box(parent, 0, 0, SHELF_W, 130);
    lv_obj_clear_flag(hdr.box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(hdr.box, LV_OBJ_FLAG_OVERFLOW_VISIBLE);

    hdr.title = shelf_ui_label(hdr.box, title, SHELF_FONT_DISPLAY, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(hdr.title, SHELF_MARGIN_X, SHELF_HDR_LARGE_TITLE_Y);

    if (subtitle && subtitle[0]) {
        hdr.subtitle = shelf_ui_label(hdr.box, subtitle, SHELF_FONT_BODY,
                                      SHELF_COL_ON_SURFACE_VARIANT);
        lv_obj_set_pos(hdr.subtitle, SHELF_MARGIN_X, SHELF_HDR_LARGE_TITLE_Y + 56);
    }

    if (action_label && action_label[0]) {
        lv_obj_t * btn = shelf_ui_button(hdr.box, 0, 0, LV_SIZE_CONTENT, SHELF_TOUCH_MIN,
                                         SHELF_BTN_FILLED, action_icon, action_label,
                                         action_cb, user_data);
        lv_obj_set_style_pad_hor(btn, 18, 0);
        lv_obj_align(btn, LV_ALIGN_TOP_RIGHT, -SHELF_MARGIN_X, SHELF_HDR_LARGE_TITLE_Y + 4);
        hdr.action_btn = btn;
    } else if (action_icon && action_icon[0]) {
        hdr.action_btn = shelf_ui_button(hdr.box,
                                         SHELF_W - SHELF_MARGIN_X - SHELF_TOUCH_MIN,
                                         SHELF_HDR_LARGE_TITLE_Y + 4,
                                         SHELF_TOUCH_MIN, SHELF_TOUCH_MIN,
                                         SHELF_BTN_ICON_CIRCLE, action_icon, NULL,
                                         action_cb, user_data);
    }

    return hdr;
}

shelf_header_t shelf_ui_header_sub(lv_obj_t * parent, const char * title,
                                   const char * subtitle,
                                   lv_event_cb_t back_cb, void * back_ud)
{
    ensure_theme();
    shelf_header_t hdr = {0};

    hdr.action_btn = shelf_ui_button(parent, SHELF_MARGIN_X, SHELF_HDR_SUB_Y,
                                     SHELF_TOUCH_MIN, SHELF_TOUCH_MIN,
                                     SHELF_BTN_ICON_CIRCLE, "arrow_back", NULL,
                                     back_cb, back_ud);

    int tx = SHELF_MARGIN_X + SHELF_TOUCH_MIN + 12; /* 80 */
    int tw = SHELF_W - tx - SHELF_MARGIN_X;         /* 380 */
    bool has_sub = subtitle && subtitle[0];

    hdr.title = shelf_ui_label(parent, title, SHELF_FONT_TITLE_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(hdr.title, tx, has_sub ? SHELF_HDR_SUB_Y + 2 : SHELF_HDR_SUB_Y + 8);
    lv_obj_set_width(hdr.title, tw);
    lv_label_set_long_mode(hdr.title, LV_LABEL_LONG_DOT);

    if (has_sub) {
        hdr.subtitle = shelf_ui_label(parent, subtitle, SHELF_FONT_BODY,
                                      SHELF_COL_ON_SURFACE_VARIANT);
        lv_obj_set_pos(hdr.subtitle, tx, SHELF_HDR_SUB_Y + 40);
        lv_obj_set_width(hdr.subtitle, tw);
        lv_label_set_long_mode(hdr.subtitle, LV_LABEL_LONG_DOT);
    }

    return hdr;
}

lv_obj_t * shelf_ui_home_indicator(lv_obj_t * parent, bool dark,
                                   lv_event_cb_t click_cb, lv_event_cb_t gesture_cb)
{
    (void) click_cb; /* Tap-to-close intentionally removed to prevent accidental app exits */
    lv_obj_t * hit = shelf_ui_box(parent, 0, SHELF_HOME_HIT_Y,
                                  SHELF_W, SHELF_H - SHELF_HOME_HIT_Y);
    lv_obj_clear_flag(hit, LV_OBJ_FLAG_CLICKABLE);
    if (gesture_cb) {
        lv_obj_add_flag(hit, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(hit, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_event_cb(hit, gesture_cb, LV_EVENT_GESTURE, NULL);
    }

    uint32_t pill_col = dark ? SHELF_DARK_ON_SURFACE : SHELF_COL_HOME_INDICATOR;
    bool use_dark_opa = dark || shelf_theme_is_dark();
    lv_obj_t * pill = shelf_ui_box(hit, (SHELF_W - 120) / 2,
                                   SHELF_HOME_PILL_Y - SHELF_HOME_HIT_Y, 120, 5);
    lv_obj_set_style_bg_color(pill, lv_color_hex(pill_col), 0);
    lv_obj_set_style_bg_opa(pill, use_dark_opa ? 185 : 95, 0);
    lv_obj_set_style_radius(pill, 3, 0);
    lv_obj_clear_flag(pill, LV_OBJ_FLAG_CLICKABLE);
    return hit;
}

/* =========================================================== 3. Navigation */

void shelf_ui_seg_tabs_create(shelf_seg_tabs_t * out, lv_obj_t * parent,
                              int x, int y, int w, int h,
                              const char * const * labels, int count,
                              int initial, bool dark_pill,
                              lv_event_cb_t on_select)
{
    if (!out || !parent || count <= 0) return;
    ensure_theme();
    memset(out, 0, sizeof(*out));
    if (count > 5) count = 5;
    if (initial < 0 || initial >= count) initial = 0;

    out->count = count;
    out->active = initial;
    out->dark_pill = dark_pill;

    int pad = 4;
    int inner_w = w - pad * 2;
    int item_h = h - pad * 2;
    out->item_w = inner_w / count;

    out->container = shelf_ui_box(parent, x, y, w, h);
    lv_obj_add_style(out->container, &g_shelf_styles.container_low, 0);
    lv_obj_set_style_radius(out->container, SHELF_RAD_PILL, 0);

    out->indicator = shelf_ui_box(out->container, pad + initial * out->item_w, pad,
                                  out->item_w, item_h);
    lv_obj_set_style_bg_color(out->indicator,
                              lv_color_hex(dark_pill ? SHELF_COL_INK_PILL : SHELF_COL_SURFACE_CARD), 0);
    lv_obj_set_style_bg_opa(out->indicator, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(out->indicator, SHELF_RAD_PILL, 0);
    if (!dark_pill) {
        lv_obj_set_style_border_width(out->indicator, 1, 0);
        lv_obj_set_style_border_color(out->indicator, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);
    }
    lv_obj_clear_flag(out->indicator, LV_OBJ_FLAG_CLICKABLE);

    uint32_t act_col = dark_pill ? SHELF_COL_ON_INK_PILL : SHELF_COL_ON_SURFACE;
    lv_font_t * font = (h >= 44 && count <= 4) ? SHELF_FONT_BODY : SHELF_FONT_BODY;

    for (int i = 0; i < count; i++) {
        int ix = pad + i * out->item_w;
        int iw = (i == count - 1) ? (w - pad - ix) : out->item_w;
        lv_obj_t * item = shelf_ui_box(out->container, ix, pad, iw, item_h);
        lv_obj_add_flag(item, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(item, LV_OBJ_FLAG_GESTURE_BUBBLE);
        if (on_select) {
            lv_obj_add_event_cb(item, on_select, LV_EVENT_SHORT_CLICKED, (void *) (intptr_t) i);
        }

        lv_obj_t * lbl = shelf_ui_label(item, labels ? labels[i] : "", font,
                                        i == initial ? act_col : SHELF_COL_ON_SURFACE_VARIANT);
        lv_obj_center(lbl);

        out->items[i] = item;
        out->labels[i] = lbl;
    }
}

void shelf_ui_seg_tabs_set_active(shelf_seg_tabs_t * tabs, int index, bool animate)
{
    if (!tabs || !tabs->indicator || index < 0 || index >= tabs->count) return;
    tabs->active = index;

    int target_x = 4 + index * tabs->item_w;
    if (animate) {
        shelf_anim_move_x_ex(tabs->indicator, target_x, SHELF_ANIM_SLIDE_MS,
                             SHELF_CURVE_SPRING_SOFT, NULL);
    } else {
        lv_anim_delete(tabs->indicator, NULL);
        lv_obj_set_x(tabs->indicator, target_x);
    }

    uint32_t act_col = tabs->dark_pill ? SHELF_COL_ON_INK_PILL : SHELF_COL_ON_SURFACE;
    for (int i = 0; i < tabs->count; i++) {
        if (!tabs->labels[i]) continue;
        lv_obj_set_style_text_color(tabs->labels[i],
                                    lv_color_hex(i == index ? act_col : SHELF_COL_ON_SURFACE_VARIANT), 0);
    }
}

void shelf_ui_bottom_nav_create(shelf_bottom_nav_t * out, lv_obj_t * parent,
                                const char * const * icons, const char * const * labels,
                                int count, int initial, lv_event_cb_t on_select)
{
    if (!out || !parent || count <= 0) return;
    ensure_theme();
    memset(out, 0, sizeof(*out));
    if (count > 4) count = 4;
    if (initial < 0 || initial >= count) initial = 0;

    out->count = count;
    out->active = initial;

    /* Floating porcelain pill at x=16, y=674, w=448, h=76, r=38 (clears y=756 home strip). */
    const int bar_w = 448;
    const int bar_h = 76;
    out->bar = shelf_ui_box(parent, 16, 674, bar_w, bar_h);
    lv_obj_add_style(out->bar, &g_shelf_styles.card, 0);
    lv_obj_set_style_radius(out->bar, 38, 0);
    lv_obj_add_flag(out->bar, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(out->bar, LV_OBJ_FLAG_GESTURE_BUBBLE);

    int slot_w = (bar_w - 24) / count;
    int pill_w = slot_w > 80 ? 74 : (slot_w - 8);
    out->slot_w = slot_w;
    out->pill_w = pill_w;

    /* Single shared sliding indicator pill behind the hit slots (minimal dirty-rect) */
    int ind_x = 12 + initial * slot_w + (slot_w - pill_w) / 2;
    out->indicator = shelf_ui_box(out->bar, ind_x, 10, pill_w, 34);
    lv_obj_set_style_radius(out->indicator, 17, 0);
    lv_obj_set_style_bg_color(out->indicator, lv_color_hex(SHELF_COL_PRIMARY_CONTAINER), 0);
    lv_obj_set_style_bg_opa(out->indicator, LV_OPA_COVER, 0);
    lv_obj_clear_flag(out->indicator, LV_OBJ_FLAG_CLICKABLE);

    for (int i = 0; i < count; i++) {
        int sx = 12 + i * slot_w;
        lv_obj_t * hit = shelf_ui_box(out->bar, sx, 4, slot_w, bar_h - 8);
        lv_obj_add_flag(hit, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(hit, LV_OBJ_FLAG_GESTURE_BUBBLE);
        if (on_select) {
            lv_obj_add_event_cb(hit, on_select, LV_EVENT_SHORT_CLICKED, (void *) (intptr_t) i);
        }

        uint32_t col = (i == initial) ? SHELF_COL_PRIMARY : SHELF_COL_ON_SURFACE_VARIANT;
        lv_obj_t * ic = shelf_ui_icon(hit, (icons && icons[i]) ? icons[i] : "music_note",
                                      (slot_w - 22) / 2, 12, 22, col);
        lv_obj_t * lbl = shelf_ui_label(hit, (labels && labels[i]) ? labels[i] : "",
                                        SHELF_FONT_CAPTION, col);
        lv_obj_set_width(lbl, slot_w);
        lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(lbl, 0, 44);

        out->pills[i] = NULL;
        out->icons[i] = ic;
        out->labels[i] = lbl;
    }
}

void shelf_ui_bottom_nav_set_active_ex(shelf_bottom_nav_t * nav, int index, bool animate)
{
    if (!nav || index < 0 || index >= nav->count) return;
    int prev = nav->active;
    nav->active = index;

    if (nav->indicator && nav->slot_w > 0) {
        int target_x = 12 + index * nav->slot_w + (nav->slot_w - nav->pill_w) / 2;
        if (animate && index != prev) {
            shelf_anim_move_x_ex(nav->indicator, target_x, SHELF_ANIM_SLIDE_MS,
                                 SHELF_CURVE_SPRING_SOFT, NULL);
        } else {
            lv_anim_delete(nav->indicator, NULL);
            lv_obj_set_x(nav->indicator, target_x);
        }
    }

    for (int i = 0; i < nav->count; i++) {
        bool act = (i == index);
        uint32_t col = act ? SHELF_COL_PRIMARY : SHELF_COL_ON_SURFACE_VARIANT;
        if (nav->pills[i]) {
            lv_obj_set_style_bg_opa(nav->pills[i], act ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        }
        if (nav->icons[i]) {
            lv_obj_set_style_image_recolor(nav->icons[i], lv_color_hex(col), 0);
        }
        if (nav->labels[i]) {
            lv_obj_set_style_text_color(nav->labels[i], lv_color_hex(col), 0);
        }
    }
}

void shelf_ui_bottom_nav_set_active(shelf_bottom_nav_t * nav, int index)
{
    if (!nav) return;
    shelf_ui_bottom_nav_set_active_ex(nav, index, index != nav->active);
}

/* ============================================================= 4. Controls */

static void switch_apply_visual(shelf_switch_t * sw, bool animate)
{
    if (!sw || !sw->track || !sw->thumb) return;
    uint32_t on_col = sw->on_color ? sw->on_color : SHELF_COL_PRIMARY;
    if (sw->checked) {
        lv_obj_set_style_bg_color(sw->track, lv_color_hex(on_col), 0);
        lv_obj_set_style_border_width(sw->track, 0, 0);
        lv_obj_set_style_bg_color(sw->thumb, lv_color_hex(SHELF_COL_ON_PRIMARY), 0);
    } else {
        lv_obj_set_style_bg_color(sw->track, lv_color_hex(SHELF_COL_SURFACE_HIGH), 0);
        lv_obj_set_style_border_width(sw->track, 2, 0);
        lv_obj_set_style_border_color(sw->track, lv_color_hex(SHELF_COL_OUTLINE), 0);
        lv_obj_set_style_bg_color(sw->thumb, lv_color_hex(SHELF_COL_SURFACE_CARD), 0);
    }
    int32_t target_x = sw->checked ? 26 : 4;
    int32_t target_y = sw->checked ? 4 : 2; /* account for 2px border in off-state */
    lv_obj_set_y(sw->thumb, target_y);
    if (animate) {
        shelf_anim_move_x(sw->thumb, target_x, SHELF_ANIM_MICRO_MS, NULL);
    } else {
        lv_anim_delete(sw->thumb, NULL);
        lv_obj_set_x(sw->thumb, target_x);
    }
}

void shelf_ui_switch_create(shelf_switch_t * sw, lv_obj_t * parent,
                            int x, int y, bool checked, uint32_t on_color,
                            lv_event_cb_t on_toggle, void * user_data)
{
    if (!sw || !parent) return;
    memset(sw, 0, sizeof(*sw));
    sw->checked = checked;
    sw->on_color = on_color ? on_color : SHELF_COL_PRIMARY;

    sw->hit = shelf_ui_box(parent, x, y, 56, 48);
    lv_obj_add_flag(sw->hit, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(sw->hit, LV_OBJ_FLAG_GESTURE_BUBBLE);
    if (on_toggle) {
        lv_obj_add_event_cb(sw->hit, on_toggle, LV_EVENT_SHORT_CLICKED, user_data);
    }

    sw->track = shelf_ui_box(sw->hit, 2, 9, 52, 30);
    lv_obj_set_style_bg_opa(sw->track, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(sw->track, 15, 0);
    lv_obj_clear_flag(sw->track, LV_OBJ_FLAG_CLICKABLE);

    sw->thumb = shelf_ui_box(sw->track, 4, 4, 22, 22);
    lv_obj_set_style_bg_opa(sw->thumb, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(sw->thumb, 11, 0);
    lv_obj_clear_flag(sw->thumb, LV_OBJ_FLAG_CLICKABLE);

    switch_apply_visual(sw, false);
}

void shelf_ui_switch_set(shelf_switch_t * sw, bool checked, bool animate)
{
    if (!sw) return;
    sw->checked = checked;
    switch_apply_visual(sw, animate);
}

bool shelf_ui_switch_get(const shelf_switch_t * sw)
{
    return sw ? sw->checked : false;
}

lv_obj_t * shelf_ui_button(lv_obj_t * parent, int x, int y, int w, int h,
                           shelf_btn_variant_t variant,
                           const char * icon_name, const char * text,
                           lv_event_cb_t cb, void * user_data)
{
    ensure_theme();
    lv_obj_t * btn = shelf_ui_box(parent, x, y, w, h);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_GESTURE_BUBBLE);

    uint32_t fg = SHELF_COL_ON_SURFACE;
    switch (variant) {
    case SHELF_BTN_FILLED:
        lv_obj_add_style(btn, &g_shelf_styles.btn_filled, 0);
        lv_obj_add_style(btn, &g_shelf_styles.pressed_primary, LV_STATE_PRESSED);
        fg = SHELF_COL_ON_PRIMARY;
        break;
    case SHELF_BTN_TONAL:
        lv_obj_add_style(btn, &g_shelf_styles.btn_tonal, 0);
        lv_obj_add_style(btn, &g_shelf_styles.pressed_tonal, LV_STATE_PRESSED);
        fg = SHELF_COL_ON_PRIMARY_CONTAINER;
        break;
    case SHELF_BTN_SECONDARY:
        lv_obj_add_style(btn, &g_shelf_styles.btn_secondary, 0);
        lv_obj_add_style(btn, &g_shelf_styles.pressed_tonal, LV_STATE_PRESSED);
        fg = SHELF_COL_ON_SURFACE;
        break;
    case SHELF_BTN_OUTLINED:
        lv_obj_add_style(btn, &g_shelf_styles.btn_outlined, 0);
        lv_obj_add_style(btn, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        fg = SHELF_COL_ON_SURFACE;
        break;
    case SHELF_BTN_DESTRUCTIVE:
        lv_obj_add_style(btn, &g_shelf_styles.btn_destructive, 0);
        lv_obj_add_style(btn, &g_shelf_styles.pressed_primary, LV_STATE_PRESSED);
        fg = SHELF_COL_ON_PRIMARY;
        break;
    case SHELF_BTN_ICON_CIRCLE:
        lv_obj_add_style(btn, &g_shelf_styles.btn_icon_circle, 0);
        lv_obj_add_style(btn, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        fg = SHELF_COL_ON_SURFACE;
        break;
    case SHELF_BTN_ICON_TONAL:
        lv_obj_add_style(btn, &g_shelf_styles.btn_icon_tonal, 0);
        lv_obj_add_style(btn, &g_shelf_styles.pressed_tonal, LV_STATE_PRESSED);
        fg = SHELF_COL_ON_SURFACE_VARIANT;
        break;
    case SHELF_BTN_ICON_DARK:
        lv_obj_add_style(btn, &g_shelf_styles.btn_icon_dark, 0);
        lv_obj_add_style(btn, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
        fg = SHELF_DARK_ON_SURFACE;
        break;
    }

    if (variant == SHELF_BTN_ICON_CIRCLE || variant == SHELF_BTN_ICON_TONAL) {
        shelf_ui_add_tactile(btn, SHELF_TACTILE_ICON_RING);
    } else {
        shelf_ui_add_tactile(btn, SHELF_TACTILE_NUDGE);
    }

    if (cb) lv_obj_add_event_cb(btn, cb, LV_EVENT_SHORT_CLICKED, user_data);

    bool has_icon = icon_name && icon_name[0];
    bool has_text = text && text[0];

    if (has_icon && has_text) {
        lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(btn, 6, 0);
        shelf_ui_icon(btn, icon_name, 0, 0, 20, fg);
        shelf_ui_label(btn, text, SHELF_FONT_BODY, fg);
    } else if (has_icon) {
        int isz = (h >= 44) ? 24 : 20;
        lv_obj_t * ic = shelf_ui_icon(btn, icon_name, 0, 0, isz, fg);
        lv_obj_center(ic);
    } else if (has_text) {
        lv_font_t * f = (h >= 48) ? SHELF_FONT_BODY_LG : SHELF_FONT_BODY;
        lv_obj_t * lbl = shelf_ui_label(btn, text, f, fg);
        lv_obj_center(lbl);
    }

    return btn;
}

lv_obj_t * shelf_ui_chip(lv_obj_t * parent, int x, int y, int w, int h,
                         const char * text, bool selected,
                         lv_event_cb_t cb, void * user_data)
{
    ensure_theme();
    lv_obj_t * chip = shelf_ui_box(parent, x, y, w, h);
    lv_obj_add_flag(chip, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(chip, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_style(chip, selected ? &g_shelf_styles.chip_selected : &g_shelf_styles.chip_idle, 0);
    lv_obj_add_style(chip, &g_shelf_styles.pressed_tonal, LV_STATE_PRESSED);
    shelf_ui_add_tactile(chip, SHELF_TACTILE_NUDGE);
    /* Disabled chip loses terracotta highlight tint cleanly and restores on re-enable */
    lv_obj_set_style_bg_color(chip, lv_color_hex(SHELF_COL_SURFACE_LOW), LV_STATE_DISABLED);
    lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, LV_STATE_DISABLED);
    lv_obj_set_style_border_color(chip, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), LV_STATE_DISABLED);
    lv_obj_set_style_border_width(chip, 1, LV_STATE_DISABLED);
    if (cb) lv_obj_add_event_cb(chip, cb, LV_EVENT_SHORT_CLICKED, user_data);

    lv_obj_t * lbl = shelf_ui_label(chip, text, SHELF_FONT_BODY,
                                    selected ? SHELF_COL_ON_PRIMARY_CONTAINER : SHELF_COL_ON_SURFACE);
    lv_obj_set_style_text_color(lbl, lv_color_hex(SHELF_COL_ON_SURFACE_MUTED), LV_STATE_DISABLED);
    lv_obj_center(lbl);
    return chip;
}

void shelf_ui_chip_set_selected(lv_obj_t * chip, bool selected)
{
    if (!chip) return;
    ensure_theme();
    lv_obj_remove_style(chip, &g_shelf_styles.chip_idle, 0);
    lv_obj_remove_style(chip, &g_shelf_styles.chip_selected, 0);
    lv_obj_add_style(chip, selected ? &g_shelf_styles.chip_selected : &g_shelf_styles.chip_idle, 0);

    uint32_t col = selected ? SHELF_COL_ON_PRIMARY_CONTAINER : SHELF_COL_ON_SURFACE;
    uint32_t n = lv_obj_get_child_count(chip);
    for (uint32_t i = 0; i < n; i++) {
        lv_obj_t * ch = lv_obj_get_child(chip, (int32_t) i);
        if (lv_obj_check_type(ch, &lv_label_class)) {
            lv_obj_set_style_text_color(ch, lv_color_hex(col), 0);
        }
    }
}

static void apply_disabled_recursive(lv_obj_t * obj, bool disabled)
{
    if (!obj) return;
    if (disabled) lv_obj_add_state(obj, LV_STATE_DISABLED);
    else lv_obj_remove_state(obj, LV_STATE_DISABLED);

    if (lv_obj_check_type(obj, &lv_slider_class)) {
        if (disabled) {
            bool is_vert = lv_obj_get_height(obj) > lv_obj_get_width(obj);
            bool has_knob = lv_obj_get_style_bg_opa(obj, LV_PART_KNOB) != LV_OPA_TRANSP;
            lv_obj_set_style_bg_color(obj, lv_color_hex(SHELF_COL_SURFACE_CONTAINER),
                                      LV_PART_MAIN | LV_STATE_DISABLED);
            lv_obj_set_style_bg_color(obj, lv_color_hex(SHELF_COL_OUTLINE),
                                      LV_PART_INDICATOR | LV_STATE_DISABLED);
            if (has_knob) {
                lv_obj_set_style_bg_color(obj,
                                          lv_color_hex(is_vert ? SHELF_COL_OUTLINE : SHELF_COL_SURFACE_LOW),
                                          LV_PART_KNOB | LV_STATE_DISABLED);
                lv_obj_set_style_border_color(obj,
                                              lv_color_hex(is_vert ? SHELF_COL_SURFACE_CARD : SHELF_COL_OUTLINE),
                                              LV_PART_KNOB | LV_STATE_DISABLED);
            }
            lv_obj_set_style_opa(obj, 155, LV_PART_MAIN | LV_STATE_DISABLED);
        }
    } else if (lv_obj_check_type(obj, &lv_label_class)) {
        if (disabled) {
            lv_obj_set_style_text_color(obj, lv_color_hex(SHELF_COL_ON_SURFACE_MUTED),
                                        LV_STATE_DISABLED);
            lv_obj_set_style_text_opa(obj, 165, LV_STATE_DISABLED);
        }
    } else if (lv_obj_check_type(obj, &lv_image_class)) {
        if (disabled) {
            lv_obj_set_style_image_opa(obj, 130, LV_STATE_DISABLED);
        }
    } else {
        if (disabled) {
            lv_obj_set_style_opa(obj, 155, LV_STATE_DISABLED);
        }
    }

    uint32_t n = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        apply_disabled_recursive(lv_obj_get_child(obj, (int32_t) i), disabled);
    }
}

void shelf_ui_set_disabled(lv_obj_t * obj, bool disabled)
{
    apply_disabled_recursive(obj, disabled);
}

int32_t shelf_ui_slider_snap_zero(int32_t v, int32_t threshold)
{
    if (threshold < 0) threshold = -threshold;
    if (v >= -threshold && v <= threshold) return 0;
    return v;
}

lv_obj_t * shelf_ui_slider(lv_obj_t * parent, int x, int y, int w, int h,
                           shelf_slider_kind_t kind, int min, int max, int value,
                           uint32_t accent, lv_event_cb_t on_change, void * user_data)
{
    uint32_t acc = accent ? accent : SHELF_COL_PRIMARY;
    lv_obj_t * s = lv_slider_create(parent);
    lv_obj_remove_style_all(s);
    lv_obj_clear_flag(s, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_slider_set_range(s, min, max);

    if (kind == SHELF_SLIDER_BIPOLAR || kind == SHELF_SLIDER_VERTICAL_EQ) {
        lv_slider_set_mode(s, LV_SLIDER_MODE_SYMMETRICAL);
    }

    if (kind == SHELF_SLIDER_PILL) {
        lv_obj_set_pos(s, x, y);
        lv_obj_set_size(s, w, h);
        int r = h / 2;
        lv_obj_set_style_bg_color(s, lv_color_hex(SHELF_COL_SURFACE_CONTAINER), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_radius(s, r, LV_PART_MAIN);
        lv_obj_set_style_border_width(s, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(s, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), LV_PART_MAIN);

        lv_obj_set_style_bg_color(s, lv_color_hex(acc), LV_PART_INDICATOR);
        lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_INDICATOR);
        lv_obj_set_style_radius(s, r, LV_PART_INDICATOR);

        lv_obj_set_style_bg_opa(s, LV_OPA_TRANSP, LV_PART_KNOB);
        lv_obj_set_style_pad_all(s, 0, LV_PART_KNOB);

        lv_obj_set_style_bg_color(s, lv_color_hex(SHELF_COL_OUTLINE),
                                  LV_PART_INDICATOR | LV_STATE_DISABLED);
        lv_obj_set_style_bg_opa(s, LV_OPA_TRANSP, LV_PART_KNOB | LV_STATE_DISABLED);
    } else if (kind == SHELF_SLIDER_VERTICAL_EQ) {
        /* 6px precision vertical studio rail + symmetrical bipolar fill + 24x12 solid cap */
        int track_w = 6;
        int sx = x + (w - track_w) / 2;
        lv_obj_set_pos(s, sx, y);
        lv_obj_set_size(s, track_w, h);
        lv_obj_set_ext_click_area(s, w > track_w ? (w - track_w) / 2 : 16);

        lv_obj_set_style_bg_color(s, lv_color_hex(SHELF_COL_SURFACE_HIGH), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_radius(s, 3, LV_PART_MAIN);

        lv_obj_set_style_bg_color(s, lv_color_hex(acc), LV_PART_INDICATOR);
        lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_INDICATOR);
        lv_obj_set_style_radius(s, 3, LV_PART_INDICATOR);

        /* Crisp solid terracotta cap (6 + 9 + 9 = 24px wide, 6 + 3 + 3 = 12px tall) */
        lv_obj_set_style_bg_color(s, lv_color_hex(acc), LV_PART_KNOB);
        lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_KNOB);
        lv_obj_set_style_border_width(s, 1, LV_PART_KNOB);
        lv_obj_set_style_border_color(s, lv_color_hex(SHELF_COL_SURFACE_CARD), LV_PART_KNOB);
        lv_obj_set_style_radius(s, 6, LV_PART_KNOB);
        lv_obj_set_style_pad_left(s, 9, LV_PART_KNOB);
        lv_obj_set_style_pad_right(s, 9, LV_PART_KNOB);
        lv_obj_set_style_pad_top(s, 3, LV_PART_KNOB);
        lv_obj_set_style_pad_bottom(s, 3, LV_PART_KNOB);

        lv_obj_set_style_bg_color(s, lv_color_hex(SHELF_COL_SURFACE_CONTAINER),
                                  LV_PART_MAIN | LV_STATE_DISABLED);
        lv_obj_set_style_bg_color(s, lv_color_hex(SHELF_COL_OUTLINE),
                                  LV_PART_INDICATOR | LV_STATE_DISABLED);
        lv_obj_set_style_bg_color(s, lv_color_hex(SHELF_COL_OUTLINE),
                                  LV_PART_KNOB | LV_STATE_DISABLED);
        lv_obj_set_style_border_color(s, lv_color_hex(SHELF_COL_SURFACE_CARD),
                                      LV_PART_KNOB | LV_STATE_DISABLED);
    } else {
        /* SHELF_SLIDER_PRECISION / SHELF_SLIDER_BIPOLAR: 8px track + 24px ringed thumb */
        int track_h = 8;
        int sy = y + (h - track_h) / 2;
        lv_obj_set_pos(s, x, sy);
        lv_obj_set_size(s, w, track_h);
        lv_obj_set_ext_click_area(s, h > track_h ? (h - track_h) / 2 : 16);

        lv_obj_set_style_bg_color(s, lv_color_hex(SHELF_COL_SURFACE_HIGH), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_radius(s, 4, LV_PART_MAIN);

        lv_obj_set_style_bg_color(s, lv_color_hex(acc), LV_PART_INDICATOR);
        lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_INDICATOR);
        lv_obj_set_style_radius(s, 4, LV_PART_INDICATOR);

        lv_obj_set_style_bg_color(s, lv_color_hex(SHELF_COL_SURFACE_CARD), LV_PART_KNOB);
        lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_KNOB);
        lv_obj_set_style_border_width(s, 3, LV_PART_KNOB);
        lv_obj_set_style_border_color(s, lv_color_hex(acc), LV_PART_KNOB);
        lv_obj_set_style_radius(s, SHELF_RAD_PILL, LV_PART_KNOB);
        lv_obj_set_style_pad_all(s, 8, LV_PART_KNOB);

        lv_obj_set_style_bg_color(s, lv_color_hex(SHELF_COL_SURFACE_CONTAINER),
                                  LV_PART_MAIN | LV_STATE_DISABLED);
        lv_obj_set_style_bg_color(s, lv_color_hex(SHELF_COL_OUTLINE),
                                  LV_PART_INDICATOR | LV_STATE_DISABLED);
        lv_obj_set_style_bg_color(s, lv_color_hex(SHELF_COL_SURFACE_LOW),
                                  LV_PART_KNOB | LV_STATE_DISABLED);
        lv_obj_set_style_border_color(s, lv_color_hex(SHELF_COL_OUTLINE),
                                      LV_PART_KNOB | LV_STATE_DISABLED);
    }

    lv_slider_set_value(s, value, LV_ANIM_OFF);
    if (on_change) lv_obj_add_event_cb(s, on_change, LV_EVENT_VALUE_CHANGED, user_data);
    return s;
}

static void search_ta_sync_clear_cb(lv_event_t * e)
{
    lv_obj_t * ta = lv_event_get_target_obj(e);
    lv_obj_t * clr = (lv_obj_t *) lv_event_get_user_data(e);
    if (!ta || !clr || !lv_obj_is_valid(clr)) return;
    const char * txt = lv_textarea_get_text(ta);
    if (txt && txt[0]) {
        lv_obj_remove_flag(clr, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(clr);
    } else {
        lv_obj_add_flag(clr, LV_OBJ_FLAG_HIDDEN);
    }
}

static void search_clear_click_cb(lv_event_t * e)
{
    lv_obj_t * ta = (lv_obj_t *) lv_event_get_user_data(e);
    if (!ta || !lv_obj_is_valid(ta)) return;
    lv_textarea_set_text(ta, "");
}

lv_obj_t * shelf_ui_search_bar(lv_obj_t * parent, int y, const char * placeholder,
                               int max_len, lv_event_cb_t on_change)
{
    ensure_theme();
    lv_obj_t * wrap = shelf_ui_box(parent, SHELF_MARGIN_X, y, SHELF_CONTENT_W, 52);
    lv_obj_clear_flag(wrap, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(wrap, 26, 0);

    lv_obj_t * ta = lv_textarea_create(wrap);
    lv_textarea_set_one_line(ta, true);
    lv_textarea_set_placeholder_text(ta, placeholder ? placeholder : "搜索");
    if (max_len > 0) lv_textarea_set_max_length(ta, (uint32_t) max_len);

    lv_obj_add_style(ta, &g_shelf_styles.input_field, 0);
    lv_obj_add_style(ta, &g_shelf_styles.input_focused, LV_STATE_FOCUSED);
    lv_obj_set_style_radius(ta, 26, 0);
    if (SHELF_FONT_BODY_LG) lv_obj_set_style_text_font(ta, SHELF_FONT_BODY_LG, 0);
    lv_obj_set_style_text_color(ta, lv_color_hex(SHELF_COL_ON_SURFACE_MUTED),
                                LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_border_color(ta, lv_color_hex(SHELF_COL_PRIMARY), LV_PART_CURSOR);
    lv_obj_set_style_pad_left(ta, 48, 0);
    lv_obj_set_style_pad_right(ta, 50, 0);
    lv_obj_set_style_pad_ver(ta, 14, 0);
    lv_obj_set_pos(ta, 0, 0);
    lv_obj_set_size(ta, SHELF_CONTENT_W, 52);
    lv_obj_clear_flag(ta, LV_OBJ_FLAG_GESTURE_BUBBLE);
    shelf_ime_attach(ta);

    shelf_ui_icon(wrap, "search", 16, 15, 22, SHELF_COL_ON_SURFACE_MUTED);

    /* Right-aligned 36x36 clear button with 44x44 hit pad (ext_click_area = 4) */
    lv_obj_t * clr = shelf_ui_box(wrap, SHELF_CONTENT_W - 44, 8, 36, 36);
    lv_obj_add_flag(clr, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(clr, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_ext_click_area(clr, 4);
    lv_obj_set_style_bg_color(clr, lv_color_hex(SHELF_COL_SURFACE_HIGH), 0);
    lv_obj_set_style_bg_opa(clr, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(clr, 18, 0);
    lv_obj_add_style(clr, &g_shelf_styles.pressed_tonal, LV_STATE_PRESSED);
    lv_obj_add_event_cb(clr, search_clear_click_cb, LV_EVENT_SHORT_CLICKED, ta);
    lv_obj_t * clr_ic = shelf_ui_icon(clr, "close", 0, 0, 18, SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_center(clr_ic);
    lv_obj_add_flag(clr, LV_OBJ_FLAG_HIDDEN);

    lv_obj_add_event_cb(ta, search_ta_sync_clear_cb, LV_EVENT_VALUE_CHANGED, clr);
    if (on_change) lv_obj_add_event_cb(ta, on_change, LV_EVENT_VALUE_CHANGED, NULL);

    return ta;
}

lv_obj_t * shelf_ui_search_container(lv_obj_t * search_ta)
{
    if (!search_ta || !lv_obj_is_valid(search_ta)) return NULL;
    return lv_obj_get_parent(search_ta);
}

lv_obj_t * shelf_ui_badge(lv_obj_t * parent, const char * text, uint32_t bg, uint32_t fg)
{
    lv_obj_t * pill = shelf_ui_box(parent, 0, 0, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(pill, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(pill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(pill, SHELF_RAD_PILL, 0);
    lv_obj_set_style_pad_hor(pill, 10, 0);
    lv_obj_set_style_pad_ver(pill, 4, 0);
    lv_obj_clear_flag(pill, LV_OBJ_FLAG_CLICKABLE);

    shelf_ui_label(pill, text, SHELF_FONT_CAPTION, fg);
    return pill;
}

void shelf_ui_style_roller(lv_obj_t * roller)
{
    if (!roller) return;
    lv_obj_set_style_bg_color(roller, lv_color_hex(SHELF_COL_SURFACE_LOW), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(roller, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(roller, SHELF_RAD_MD, LV_PART_MAIN);
    lv_obj_set_style_border_width(roller, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(roller, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), LV_PART_MAIN);
    lv_obj_set_style_text_color(roller, lv_color_hex(SHELF_COL_ON_SURFACE_MUTED), LV_PART_MAIN);
    lv_obj_set_style_text_line_space(roller, 10, LV_PART_MAIN);
    if (SHELF_FONT_TITLE_MD) lv_obj_set_style_text_font(roller, SHELF_FONT_TITLE_MD, LV_PART_MAIN);

    lv_obj_set_style_bg_color(roller, lv_color_hex(SHELF_COL_PRIMARY_CONTAINER), LV_PART_SELECTED);
    lv_obj_set_style_bg_opa(roller, LV_OPA_COVER, LV_PART_SELECTED);
    lv_obj_set_style_text_color(roller, lv_color_hex(SHELF_COL_ON_PRIMARY_CONTAINER), LV_PART_SELECTED);
    lv_obj_set_style_radius(roller, SHELF_RAD_SM, LV_PART_SELECTED);
    if (SHELF_FONT_TITLE_MD) lv_obj_set_style_text_font(roller, SHELF_FONT_TITLE_MD, LV_PART_SELECTED);
}

/* ======================================= 5. A-Z / # Alphabet & Pinyin Bar */

int shelf_index_slot_for_char(char letter)
{
    if (letter >= 'a' && letter <= 'z') letter = (char) (letter - 'a' + 'A');
    if (letter >= 'A' && letter <= 'Z') return letter - 'A';
    return 26;
}

static uint32_t utf8_decode_first(const char * s)
{
    if (!s || !s[0]) return 0;
    const unsigned char * u = (const unsigned char *) s;
    if (u[0] < 0x80) return u[0];
    if ((u[0] & 0xE0) == 0xC0 && (u[1] & 0xC0) == 0x80) {
        return ((uint32_t) (u[0] & 0x1F) << 6) | (uint32_t) (u[1] & 0x3F);
    }
    if ((u[0] & 0xF0) == 0xE0 && (u[1] & 0xC0) == 0x80 && (u[2] & 0xC0) == 0x80) {
        return ((uint32_t) (u[0] & 0x0F) << 12) |
               ((uint32_t) (u[1] & 0x3F) << 6) |
               (uint32_t) (u[2] & 0x3F);
    }
    if ((u[0] & 0xF8) == 0xF0 && (u[1] & 0xC0) == 0x80 &&
        (u[2] & 0xC0) == 0x80 && (u[3] & 0xC0) == 0x80) {
        return ((uint32_t) (u[0] & 0x07) << 18) |
               ((uint32_t) (u[1] & 0x3F) << 12) |
               ((uint32_t) (u[2] & 0x3F) << 6) |
               (uint32_t) (u[3] & 0x3F);
    }
    return 0;
}

static char latin1_fold(uint32_t cp)
{
    if ((cp >= 0xC0 && cp <= 0xC5) || (cp >= 0xE0 && cp <= 0xE5)) return 'A';
    if (cp == 0xC7 || cp == 0xE7) return 'C';
    if ((cp >= 0xC8 && cp <= 0xCB) || (cp >= 0xE8 && cp <= 0xEB)) return 'E';
    if ((cp >= 0xCC && cp <= 0xCF) || (cp >= 0xEC && cp <= 0xEF)) return 'I';
    if (cp == 0xD1 || cp == 0xF1) return 'N';
    if ((cp >= 0xD2 && cp <= 0xD6) || cp == 0xD8 || (cp >= 0xF2 && cp <= 0xF6) || cp == 0xF8) return 'O';
    if ((cp >= 0xD9 && cp <= 0xDC) || (cp >= 0xF9 && cp <= 0xFC)) return 'U';
    if (cp == 0xDD || cp == 0xFD || cp == 0xFF) return 'Y';
    return '#';
}

char shelf_pinyin_initial(const char * utf8)
{
    if (!utf8) return '#';
    while (*utf8 == ' ' || *utf8 == '\t') utf8++;
    if (!*utf8) return '#';

    uint32_t cp = utf8_decode_first(utf8);
    if (cp >= 'a' && cp <= 'z') return (char) (cp - 'a' + 'A');
    if (cp >= 'A' && cp <= 'Z') return (char) cp;
    if (cp >= 0x00C0 && cp <= 0x00FF) return latin1_fold(cp);
    if (cp >= 0xFF21 && cp <= 0xFF3A) return (char) ('A' + (cp - 0xFF21)); /* Fullwidth A-Z */
    if (cp >= 0xFF41 && cp <= 0xFF5A) return (char) ('A' + (cp - 0xFF41)); /* Fullwidth a-z */
    if (cp >= 0x4E00 && cp <= 0x9FA5) {
        return k_cjk_pinyin_lut[cp - 0x4E00];
    }
    return '#';
}

static void index_bar_refresh_colors(shelf_index_bar_t * bar)
{
    if (!bar) return;
    for (int i = 0; i < 27; i++) {
        if (!bar->letters[i]) continue;
        bool is_cur = (i == bar->current_slot);
        bool is_act = (bar->active_mask == 0) || ((bar->active_mask & (1u << i)) != 0);
        uint32_t col = is_cur ? SHELF_COL_PRIMARY :
                       is_act ? SHELF_COL_ON_SURFACE_VARIANT : SHELF_COL_OUTLINE;
        lv_obj_set_style_text_color(bar->letters[i], lv_color_hex(col), 0);
        lv_obj_set_style_text_opa(bar->letters[i],
                                  is_cur ? LV_OPA_COVER : (is_act ? LV_OPA_COVER : 150), 0);
    }
}

static void index_bar_bubble_hide_done(lv_anim_t * a)
{
    lv_obj_t * bub = (lv_obj_t *) a->var;
    if (bub && lv_obj_is_valid(bub)) {
        lv_obj_add_flag(bub, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_opa(bub, LV_OPA_COVER, 0);
    }
}

static void index_bar_handle_point(shelf_index_bar_t * bar, bool is_press)
{
    if (!bar || !bar->strip) return;
    lv_indev_t * indev = lv_indev_active();
    if (!indev) return;

    lv_point_t pt;
    lv_indev_get_point(indev, &pt);

    lv_area_t coords;
    lv_obj_get_coords(bar->strip, &coords);
    int sh = lv_area_get_height(&coords);
    if (sh <= 0) return;

    int rel_y = pt.y - coords.y1;
    if (rel_y < 0) rel_y = 0;
    if (rel_y >= sh) rel_y = sh - 1;

    int slot = (rel_y * 27) / sh;
    if (slot < 0) slot = 0;
    if (slot > 26) slot = 26;

    char letter = (slot < 26) ? (char) ('A' + slot) : '#';

    if (bar->bubble && bar->bubble_lbl) {
        char buf[2] = {letter, '\0'};
        const char * cur_txt = lv_label_get_text(bar->bubble_lbl);
        if (!cur_txt || cur_txt[0] != buf[0] || cur_txt[1] != '\0') {
            lv_label_set_text(bar->bubble_lbl, buf);
        }
        int strip_y = lv_obj_get_y(bar->strip);
        int by = strip_y + rel_y - 32;
        int max_by = strip_y + sh - 64;
        if (max_by < strip_y) max_by = strip_y;
        if (by < strip_y) by = strip_y;
        if (by > max_by) by = max_by;
        lv_obj_set_pos(bar->bubble, SHELF_W - 36 - 76, by);

        bool was_hidden = lv_obj_has_flag(bar->bubble, LV_OBJ_FLAG_HIDDEN);
        if (is_press || was_hidden) {
            lv_opa_t from_opa = was_hidden ? LV_OPA_TRANSP : lv_obj_get_style_opa(bar->bubble, 0);
            lv_obj_remove_flag(bar->bubble, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(bar->bubble);
            shelf_anim_opa(bar->bubble, from_opa, LV_OPA_COVER, 100, NULL);
        }
    }

    if (slot != bar->current_slot || is_press) {
        bar->current_slot = slot;
        index_bar_refresh_colors(bar);
        if (bar->cb) bar->cb(letter, slot, bar->user_data);
    }
}

static void index_bar_event_cb(lv_event_t * e)
{
    shelf_index_bar_t * bar = (shelf_index_bar_t *) lv_event_get_user_data(e);
    if (!bar) return;
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        index_bar_handle_point(bar, true);
    } else if (code == LV_EVENT_PRESSING) {
        index_bar_handle_point(bar, false);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (bar->bubble && lv_obj_is_valid(bar->bubble) &&
            !lv_obj_has_flag(bar->bubble, LV_OBJ_FLAG_HIDDEN)) {
            lv_opa_t cur = lv_obj_get_style_opa(bar->bubble, 0);
            shelf_anim_opa(bar->bubble, cur, LV_OPA_TRANSP, 180, index_bar_bubble_hide_done);
        }
    } else if (code == LV_EVENT_DELETE) {
        if (bar->bubble) lv_anim_delete(bar->bubble, NULL);
        bar->strip = NULL;
        bar->bubble = NULL;
        bar->bubble_lbl = NULL;
    }
}

void shelf_ui_index_bar_create(shelf_index_bar_t * bar, lv_obj_t * parent,
                               int y, int h, shelf_index_cb_t cb, void * user_data)
{
    if (!bar || !parent) return;
    memset(bar, 0, sizeof(*bar));
    bar->current_slot = -1;
    bar->cb = cb;
    bar->user_data = user_data;

    bar->strip = shelf_ui_box(parent, SHELF_W - 36, y, 36, h);
    lv_obj_add_flag(bar->strip, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(bar->strip, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_clear_flag(bar->strip, LV_OBJ_FLAG_SCROLL_CHAIN_VER);
    lv_obj_add_event_cb(bar->strip, index_bar_event_cb, LV_EVENT_PRESSED, bar);
    lv_obj_add_event_cb(bar->strip, index_bar_event_cb, LV_EVENT_PRESSING, bar);
    lv_obj_add_event_cb(bar->strip, index_bar_event_cb, LV_EVENT_RELEASED, bar);
    lv_obj_add_event_cb(bar->strip, index_bar_event_cb, LV_EVENT_PRESS_LOST, bar);
    lv_obj_add_event_cb(bar->strip, index_bar_event_cb, LV_EVENT_DELETE, bar);

    for (int i = 0; i < 27; i++) {
        char buf[2] = { (i < 26) ? (char) ('A' + i) : '#', '\0' };
        int ly = (i * h) / 27;
        int lh = ((i + 1) * h) / 27 - ly;
        lv_obj_t * lbl = shelf_ui_label(bar->strip, buf, SHELF_FONT_CAPTION,
                                        SHELF_COL_ON_SURFACE_VARIANT);
        lv_obj_set_pos(lbl, 14, ly + (lh - 13) / 2);
        lv_obj_set_width(lbl, 20);
        lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_clear_flag(lbl, LV_OBJ_FLAG_CLICKABLE);
        bar->letters[i] = lbl;
    }

    /* 64x64 floating Acoustic Terracotta scrub bubble */
    bar->bubble = shelf_ui_box(parent, SHELF_W - 36 - 76, y, 64, 64);
    lv_obj_set_style_bg_color(bar->bubble, lv_color_hex(SHELF_COL_PRIMARY), 0);
    lv_obj_set_style_bg_opa(bar->bubble, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(bar->bubble, 32, 0);
    lv_obj_clear_flag(bar->bubble, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(bar->bubble, LV_OBJ_FLAG_HIDDEN);

    bar->bubble_lbl = shelf_ui_label(bar->bubble, "A", SHELF_FONT_TITLE_LG, SHELF_COL_ON_PRIMARY);
    lv_obj_center(bar->bubble_lbl);
}

void shelf_ui_index_bar_set_bounds(shelf_index_bar_t * bar, int y, int h)
{
    if (!bar || !bar->strip || !lv_obj_is_valid(bar->strip) || h <= 0) return;
    lv_obj_set_pos(bar->strip, SHELF_W - 36, y);
    lv_obj_set_size(bar->strip, 36, h);
    for (int i = 0; i < 27; i++) {
        if (!bar->letters[i] || !lv_obj_is_valid(bar->letters[i])) continue;
        int ly = (i * h) / 27;
        int lh = ((i + 1) * h) / 27 - ly;
        lv_obj_set_pos(bar->letters[i], 14, ly + (lh - 13) / 2);
    }
}

void shelf_ui_index_bar_set_mask(shelf_index_bar_t * bar, uint32_t mask)
{
    if (!bar) return;
    bar->active_mask = mask;
    index_bar_refresh_colors(bar);
}

void shelf_ui_index_bar_set_current(shelf_index_bar_t * bar, char letter)
{
    if (!bar) return;
    bar->current_slot = shelf_index_slot_for_char(letter);
    index_bar_refresh_colors(bar);
}

void shelf_ui_index_bar_set_visible(shelf_index_bar_t * bar, bool visible)
{
    if (!bar) return;
    if (bar->strip && lv_obj_is_valid(bar->strip)) {
        if (visible) lv_obj_remove_flag(bar->strip, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(bar->strip, LV_OBJ_FLAG_HIDDEN);
    }
    if (!visible && bar->bubble && lv_obj_is_valid(bar->bubble)) {
        lv_anim_delete(bar->bubble, NULL);
        lv_obj_add_flag(bar->bubble, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_opa(bar->bubble, LV_OPA_COVER, 0);
    }
}

/* =================================== 6. Cards, Rows, Empty, Modals & Sheets */

lv_obj_t * shelf_ui_card_create(lv_obj_t * parent, int x, int y, int w, int h)
{
    ensure_theme();
    lv_obj_t * card = shelf_ui_box(parent, x, y, w, h);
    lv_obj_add_style(card, &g_shelf_styles.card, 0);
    lv_obj_set_style_clip_corner(card, true, 0);
    return card;
}

lv_obj_t * shelf_ui_card_group(lv_obj_t * parent, int y, int h)
{
    return shelf_ui_card_create(parent, SHELF_MARGIN_X, y, SHELF_CONTENT_W, h);
}

shelf_row_t shelf_ui_list_row(lv_obj_t * card, int y, int h, bool last,
                              const char * icon, uint32_t icon_bg, uint32_t icon_fg,
                              const char * title, const char * subtitle,
                              const char * value_text, bool show_chevron,
                              lv_event_cb_t cb, void * user_data)
{
    ensure_theme();
    shelf_row_t r = {0};
    int cw = lv_obj_get_width(card);
    if (cw <= 0) cw = SHELF_CONTENT_W;

    r.row = shelf_ui_box(card, 0, y, cw, h);
    if (cb) {
        lv_obj_add_flag(r.row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_style(r.row, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        lv_obj_add_event_cb(r.row, cb, LV_EVENT_SHORT_CLICKED, user_data);
    }

    int tx = 20;
    if (icon && icon[0]) {
        lv_obj_t * badge = shelf_ui_box(r.row, 16, (h - 40) / 2, 40, 40);
        lv_obj_set_style_bg_color(badge, lv_color_hex(icon_bg ? icon_bg : SHELF_COL_SURFACE_LOW), 0);
        lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(badge, 20, 0);
        lv_obj_clear_flag(badge, LV_OBJ_FLAG_CLICKABLE);
        shelf_ui_icon(badge, icon, 9, 9, 22, icon_fg ? icon_fg : SHELF_COL_ON_SURFACE_VARIANT);
        tx = 68;
    }

    int right_pad = show_chevron ? 42 : 20;
    int val_reserve = (value_text && value_text[0]) ? 116 : 0;
    int title_w = cw - tx - right_pad - val_reserve;
    if (title_w < 80) title_w = 80;

    bool has_sub = subtitle && subtitle[0];
    r.title = shelf_ui_label(r.row, title, SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(r.title, tx, has_sub ? (h / 2 - 20) : (h / 2 - 11));
    lv_obj_set_width(r.title, title_w);
    lv_label_set_long_mode(r.title, LV_LABEL_LONG_DOT);

    if (has_sub) {
        r.subtitle = shelf_ui_label(r.row, subtitle, SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(r.subtitle, tx, h / 2 + 4);
        lv_obj_set_width(r.subtitle, title_w);
        lv_label_set_long_mode(r.subtitle, LV_LABEL_LONG_DOT);
    }

    if (value_text && value_text[0]) {
        r.value = shelf_ui_label(r.row, value_text, SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_VARIANT);
        lv_obj_set_width(r.value, 112);
        lv_obj_set_style_text_align(r.value, LV_TEXT_ALIGN_RIGHT, 0);
        lv_label_set_long_mode(r.value, LV_LABEL_LONG_DOT);
        lv_obj_set_pos(r.value, cw - right_pad - 112, (h - 18) / 2);
    }

    if (show_chevron) {
        r.trailing = shelf_ui_icon(r.row, "chevron_right", cw - 34, (h - 20) / 2, 20,
                                   SHELF_COL_ON_SURFACE_MUTED);
    }

    if (!last) {
        shelf_ui_divider(r.row, tx, h - 1, cw - tx - 16, false);
    }

    return r;
}

lv_obj_t * shelf_ui_section_header(lv_obj_t * parent, int y, int w, const char * letter_or_title)
{
    lv_obj_t * row = shelf_ui_box(parent, 0, y, w, 28);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t * lbl = shelf_ui_label(row, letter_or_title, SHELF_FONT_BODY, SHELF_COL_PRIMARY);
    lv_obj_set_pos(lbl, 4, 5);

    int line_x = (letter_or_title && strlen(letter_or_title) <= 2) ? 28 : 88;
    if (w > line_x + 8) {
        shelf_ui_divider(row, line_x, 14, w - line_x - 4, false);
    }
    return row;
}

lv_obj_t * shelf_ui_empty_state(lv_obj_t * parent, int y, const char * icon,
                                const char * title, const char * hint)
{
    ensure_theme();
    lv_obj_t * box = shelf_ui_box(parent, SHELF_MARGIN_X, y, SHELF_CONTENT_W, 180);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t * badge = shelf_ui_box(box, (SHELF_CONTENT_W - 72) / 2, 8, 72, 72);
    lv_obj_add_style(badge, &g_shelf_styles.container_low, 0);
    lv_obj_set_style_radius(badge, 36, 0);
    shelf_ui_icon(badge, (icon && icon[0]) ? icon : "info", 19, 19, 34, SHELF_COL_ON_SURFACE_MUTED);

    lv_obj_t * tl = shelf_ui_label(box, title ? title : "", SHELF_FONT_BODY_LG, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(tl, 16, 94);
    lv_obj_set_width(tl, SHELF_CONTENT_W - 32);
    lv_obj_set_style_text_align(tl, LV_TEXT_ALIGN_CENTER, 0);

    if (hint && hint[0]) {
        lv_obj_t * hl = shelf_ui_label(box, hint, SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_MUTED);
        lv_obj_set_pos(hl, 24, 124);
        lv_obj_set_width(hl, SHELF_CONTENT_W - 48);
        lv_obj_set_style_text_align(hl, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_long_mode(hl, LV_LABEL_LONG_WRAP);
    }
    return box;
}

lv_obj_t * shelf_ui_confirm_dialog(lv_obj_t * parent, const char * title, const char * body,
                                   const char * confirm_text, bool destructive,
                                   lv_event_cb_t on_confirm, lv_event_cb_t on_cancel, void * ud)
{
    ensure_theme();
    lv_obj_t * scrim = shelf_ui_box(parent, 0, 0, SHELF_W, SHELF_H);
    lv_obj_add_style(scrim, &g_shelf_styles.scrim, 0);
    lv_obj_add_flag(scrim, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(scrim, LV_OBJ_FLAG_GESTURE_BUBBLE);
    if (on_cancel) lv_obj_add_event_cb(scrim, on_cancel, LV_EVENT_SHORT_CLICKED, ud);

    const int cw = 392;
    const int ch = 224;
    lv_obj_t * card = shelf_ui_card_create(scrim, (SHELF_W - cw) / 2, (SHELF_H - ch) / 2, cw, ch);
    lv_obj_set_style_radius(card, SHELF_RAD_XXL, 0);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t * tl = shelf_ui_label(card, title ? title : "", SHELF_FONT_TITLE_MD, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(tl, 24, 24);
    lv_obj_set_width(tl, cw - 48);
    lv_label_set_long_mode(tl, LV_LABEL_LONG_DOT);

    lv_obj_t * bl = shelf_ui_label(card, body ? body : "", SHELF_FONT_BODY, SHELF_COL_ON_SURFACE_VARIANT);
    lv_obj_set_pos(bl, 24, 68);
    lv_obj_set_width(bl, cw - 48);
    lv_label_set_long_mode(bl, LV_LABEL_LONG_WRAP);

    /* Distinct warm-stone Cancel button (never invisible on porcelain card!) */
    shelf_ui_button(card, 24, ch - 72, 166, SHELF_TOUCH_MIN,
                    SHELF_BTN_SECONDARY, NULL, "取消", on_cancel, ud);
    shelf_ui_button(card, 202, ch - 72, 166, SHELF_TOUCH_MIN,
                    destructive ? SHELF_BTN_DESTRUCTIVE : SHELF_BTN_FILLED,
                    NULL, (confirm_text && confirm_text[0]) ? confirm_text : "确定",
                    on_confirm, ud);

    return scrim;
}

lv_obj_t * shelf_ui_input_dialog(lv_obj_t * parent, const char * title, const char * placeholder,
                                 const char * initial, int max_len, lv_obj_t ** out_ta,
                                 lv_event_cb_t on_confirm, lv_event_cb_t on_cancel, void * ud)
{
    ensure_theme();
    lv_obj_t * scrim = shelf_ui_box(parent, 0, 0, SHELF_W, SHELF_H);
    lv_obj_add_style(scrim, &g_shelf_styles.scrim, 0);
    lv_obj_add_flag(scrim, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(scrim, LV_OBJ_FLAG_GESTURE_BUBBLE);
    if (on_cancel) lv_obj_add_event_cb(scrim, on_cancel, LV_EVENT_SHORT_CLICKED, ud);

    /* Positioned in upper viewport (y=112..332) to stay clear of the 438px IME deck */
    const int cw = 408;
    const int ch = 224;
    lv_obj_t * card = shelf_ui_card_create(scrim, (SHELF_W - cw) / 2, 112, cw, ch);
    lv_obj_set_style_radius(card, SHELF_RAD_XXL, 0);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t * tl = shelf_ui_label(card, title ? title : "", SHELF_FONT_TITLE_MD, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(tl, 24, 24);
    lv_obj_set_width(tl, cw - 48);

    lv_obj_t * ta = lv_textarea_create(card);
    lv_textarea_set_one_line(ta, true);
    if (placeholder) lv_textarea_set_placeholder_text(ta, placeholder);
    if (max_len > 0) lv_textarea_set_max_length(ta, (uint32_t) max_len);
    if (initial && initial[0]) lv_textarea_set_text(ta, initial);
    lv_obj_add_style(ta, &g_shelf_styles.input_field, 0);
    lv_obj_add_style(ta, &g_shelf_styles.input_focused, LV_STATE_FOCUSED);
    lv_obj_set_style_radius(ta, 16, 0);
    if (SHELF_FONT_BODY_LG) lv_obj_set_style_text_font(ta, SHELF_FONT_BODY_LG, 0);
    lv_obj_set_style_text_color(ta, lv_color_hex(SHELF_COL_ON_SURFACE_MUTED),
                                LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_border_color(ta, lv_color_hex(SHELF_COL_PRIMARY), LV_PART_CURSOR);
    lv_obj_set_style_pad_hor(ta, 16, 0);
    lv_obj_set_style_pad_ver(ta, 14, 0);
    lv_obj_set_pos(ta, 24, 72);
    lv_obj_set_size(ta, cw - 48, 52);
    lv_obj_clear_flag(ta, LV_OBJ_FLAG_GESTURE_BUBBLE);
    shelf_ime_attach(ta);
    if (out_ta) *out_ta = ta;

    shelf_ui_button(card, 24, ch - 72, 174, SHELF_TOUCH_MIN,
                    SHELF_BTN_SECONDARY, NULL, "取消", on_cancel, ud);
    shelf_ui_button(card, 210, ch - 72, 174, SHELF_TOUCH_MIN,
                    SHELF_BTN_FILLED, NULL, "确定", on_confirm, ud);

    return scrim;
}

lv_obj_t * shelf_ui_bottom_sheet(lv_obj_t * parent, int sheet_h, bool dark,
                                 const char * title, const char * subtitle,
                                 lv_event_cb_t on_close, lv_obj_t ** out_card)
{
    ensure_theme();
    if (sheet_h < 180) sheet_h = 180;
    if (sheet_h > SHELF_H - 48) sheet_h = SHELF_H - 48;

    lv_obj_t * scrim = shelf_ui_box(parent, 0, 0, SHELF_W, SHELF_H);
    lv_obj_add_style(scrim, &g_shelf_styles.scrim, 0);
    lv_obj_add_flag(scrim, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(scrim, LV_OBJ_FLAG_GESTURE_BUBBLE);
    if (on_close) lv_obj_add_event_cb(scrim, on_close, LV_EVENT_SHORT_CLICKED, NULL);

    int to_y = SHELF_H - sheet_h;
    /* Extend +28px below bottom edge so top corners are 28px rounded and bottom sits flush */
    lv_obj_t * card = shelf_ui_box(scrim, 0, to_y, SHELF_W, sheet_h + 28);
    lv_obj_add_style(card, dark ? &g_shelf_styles.card_dark : &g_shelf_styles.card, 0);
    lv_obj_set_style_radius(card, SHELF_RAD_XXL, 0);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_GESTURE_BUBBLE);

    /* Grab handle */
    lv_obj_t * grab = shelf_ui_box(card, (SHELF_W - 44) / 2, 10, 44, 4);
    lv_obj_set_style_bg_color(grab, lv_color_hex(dark ? SHELF_DARK_OUTLINE : SHELF_COL_OUTLINE), 0);
    lv_obj_set_style_bg_opa(grab, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(grab, 2, 0);
    lv_obj_clear_flag(grab, LV_OBJ_FLAG_CLICKABLE);

    uint32_t fg = dark ? SHELF_DARK_ON_SURFACE : SHELF_COL_ON_SURFACE;
    uint32_t sub_fg = dark ? SHELF_DARK_ON_VARIANT : SHELF_COL_ON_SURFACE_VARIANT;

    if (title && title[0]) {
        lv_obj_t * tl = shelf_ui_label(card, title, SHELF_FONT_TITLE_MD, fg);
        lv_obj_set_pos(tl, SHELF_MARGIN_X, 24);
        lv_obj_set_width(tl, SHELF_W - 96);
        lv_label_set_long_mode(tl, LV_LABEL_LONG_DOT);
    }
    if (subtitle && subtitle[0]) {
        lv_obj_t * sl = shelf_ui_label(card, subtitle, SHELF_FONT_BODY, sub_fg);
        lv_obj_set_pos(sl, SHELF_MARGIN_X, 56);
        lv_obj_set_width(sl, SHELF_W - 96);
        lv_label_set_long_mode(sl, LV_LABEL_LONG_DOT);
    }

    shelf_ui_button(card, SHELF_W - SHELF_MARGIN_X - 44, 20, 44, 44,
                    dark ? SHELF_BTN_ICON_DARK : SHELF_BTN_ICON_TONAL,
                    "close", NULL, on_close, NULL);

    shelf_ui_divider(card, SHELF_MARGIN_X, (subtitle && subtitle[0]) ? 82 : 72,
                     SHELF_CONTENT_W, dark);

    shelf_anim_sheet_enter(card, SHELF_H, to_y);
    if (out_card) *out_card = card;
    return scrim;
}

/* =================================================== 7. Animation Helpers */

static void anim_exec_x(void * var, int32_t v)
{
    lv_obj_set_x((lv_obj_t *) var, v);
}

static void anim_exec_y(void * var, int32_t v)
{
    lv_obj_set_y((lv_obj_t *) var, v);
}

static void anim_exec_tx(void * var, int32_t v)
{
    lv_obj_set_style_translate_x((lv_obj_t *) var, v, 0);
}

static void anim_exec_ty(void * var, int32_t v)
{
    lv_obj_set_style_translate_y((lv_obj_t *) var, v, 0);
}

static void anim_exec_slider(void * var, int32_t v)
{
    lv_slider_set_value((lv_obj_t *) var, v, LV_ANIM_OFF);
}

static void anim_exec_arc(void * var, int32_t v)
{
    lv_arc_set_value((lv_obj_t *) var, v);
}

static void anim_exec_opa(void * var, int32_t v)
{
    if (v < 0) v = 0;
    if (v > 255) v = 255;
    lv_obj_set_style_opa((lv_obj_t *) var, (lv_opa_t) v, 0);
}

static void anim_apply_curve(lv_anim_t * a, shelf_anim_curve_t curve)
{
    switch (curve) {
    case SHELF_CURVE_EASE_IN_OUT:
        lv_anim_set_path_cb(a, lv_anim_path_ease_in_out);
        break;
    case SHELF_CURVE_SPRING:
        lv_anim_set_path_cb(a, lv_anim_path_overshoot);
        break;
    case SHELF_CURVE_SPRING_SOFT:
        /* Custom cubic bezier (0.28, 1.18, 0.60, 1.06) -> crisp ~4% spring settle */
        lv_anim_set_bezier3_param(a, 287, 1208, 614, 1085);
        lv_anim_set_path_cb(a, lv_anim_path_custom_bezier3);
        break;
    case SHELF_CURVE_EASE_OUT:
    default:
        lv_anim_set_path_cb(a, lv_anim_path_ease_out);
        break;
    }
}

void shelf_anim_move_x_ex(lv_obj_t * obj, int32_t to_x, uint32_t ms,
                          shelf_anim_curve_t curve, lv_anim_completed_cb_t done)
{
    if (!obj) return;
    lv_anim_delete(obj, anim_exec_x);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_values(&a, lv_obj_get_x(obj), to_x);
    lv_anim_set_duration(&a, ms);
    anim_apply_curve(&a, curve);
    lv_anim_set_exec_cb(&a, anim_exec_x);
    if (done) lv_anim_set_completed_cb(&a, done);
    lv_anim_start(&a);
}

void shelf_anim_move_y_ex(lv_obj_t * obj, int32_t to_y, uint32_t ms,
                          shelf_anim_curve_t curve, lv_anim_completed_cb_t done)
{
    if (!obj) return;
    lv_anim_delete(obj, anim_exec_y);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_values(&a, lv_obj_get_y(obj), to_y);
    lv_anim_set_duration(&a, ms);
    anim_apply_curve(&a, curve);
    lv_anim_set_exec_cb(&a, anim_exec_y);
    if (done) lv_anim_set_completed_cb(&a, done);
    lv_anim_start(&a);
}

void shelf_anim_move_x(lv_obj_t * obj, int32_t to_x, uint32_t ms, lv_anim_completed_cb_t done)
{
    shelf_anim_move_x_ex(obj, to_x, ms, SHELF_CURVE_EASE_OUT, done);
}

void shelf_anim_move_y(lv_obj_t * obj, int32_t to_y, uint32_t ms, lv_anim_completed_cb_t done)
{
    shelf_anim_move_y_ex(obj, to_y, ms, SHELF_CURVE_EASE_OUT, done);
}

void shelf_anim_translate_x(lv_obj_t * obj, int32_t from_dx, int32_t to_dx, uint32_t ms,
                            shelf_anim_curve_t curve, lv_anim_completed_cb_t done)
{
    if (!obj) return;
    lv_anim_delete(obj, anim_exec_tx);
    lv_obj_set_style_translate_x(obj, from_dx, 0);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_values(&a, from_dx, to_dx);
    lv_anim_set_duration(&a, ms);
    anim_apply_curve(&a, curve);
    lv_anim_set_exec_cb(&a, anim_exec_tx);
    if (done) lv_anim_set_completed_cb(&a, done);
    lv_anim_start(&a);
}

void shelf_anim_translate_y(lv_obj_t * obj, int32_t from_dy, int32_t to_dy, uint32_t ms,
                            shelf_anim_curve_t curve, lv_anim_completed_cb_t done)
{
    if (!obj) return;
    lv_anim_delete(obj, anim_exec_ty);
    lv_obj_set_style_translate_y(obj, from_dy, 0);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_values(&a, from_dy, to_dy);
    lv_anim_set_duration(&a, ms);
    anim_apply_curve(&a, curve);
    lv_anim_set_exec_cb(&a, anim_exec_ty);
    if (done) lv_anim_set_completed_cb(&a, done);
    lv_anim_start(&a);
}

void shelf_anim_spring_x(lv_obj_t * obj, int32_t to_x, lv_anim_completed_cb_t done)
{
    shelf_anim_move_x_ex(obj, to_x, SHELF_ANIM_SPRING_MS, SHELF_CURVE_SPRING, done);
}

void shelf_anim_spring_y(lv_obj_t * obj, int32_t to_y, lv_anim_completed_cb_t done)
{
    shelf_anim_move_y_ex(obj, to_y, SHELF_ANIM_SPRING_MS, SHELF_CURVE_SPRING, done);
}

void shelf_anim_spring_reset(lv_obj_t * obj, lv_anim_completed_cb_t done)
{
    if (!obj) return;
    int32_t cur_tx = lv_obj_get_style_translate_x(obj, 0);
    int32_t cur_ty = lv_obj_get_style_translate_y(obj, 0);
    lv_anim_delete(obj, anim_exec_tx);
    lv_anim_delete(obj, anim_exec_ty);

    if (cur_tx != 0 && cur_ty != 0) {
        shelf_anim_translate_x(obj, cur_tx, 0, SHELF_ANIM_SPRING_MS, SHELF_CURVE_SPRING, NULL);
        shelf_anim_translate_y(obj, cur_ty, 0, SHELF_ANIM_SPRING_MS, SHELF_CURVE_SPRING, done);
    } else if (cur_tx != 0) {
        shelf_anim_translate_x(obj, cur_tx, 0, SHELF_ANIM_SPRING_MS, SHELF_CURVE_SPRING, done);
    } else if (cur_ty != 0) {
        shelf_anim_translate_y(obj, cur_ty, 0, SHELF_ANIM_SPRING_MS, SHELF_CURVE_SPRING, done);
    } else if (done) {
        shelf_anim_translate_x(obj, 0, 0, 1, SHELF_CURVE_EASE_OUT, done);
    }
}

void shelf_anim_slider_to(lv_obj_t * slider, int32_t target, uint32_t ms, shelf_anim_curve_t curve)
{
    if (!slider) return;
    lv_anim_delete(slider, anim_exec_slider);
    int32_t cur = lv_slider_get_value(slider);
    if (cur == target || ms == 0) {
        lv_slider_set_value(slider, target, LV_ANIM_OFF);
        return;
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, slider);
    lv_anim_set_values(&a, cur, target);
    lv_anim_set_duration(&a, ms);
    anim_apply_curve(&a, curve);
    lv_anim_set_exec_cb(&a, anim_exec_slider);
    lv_anim_start(&a);
}

void shelf_anim_arc_to(lv_obj_t * arc, int32_t target, uint32_t ms)
{
    if (!arc) return;
    lv_anim_delete(arc, anim_exec_arc);
    int32_t cur = lv_arc_get_value(arc);
    if (cur == target || ms == 0) {
        lv_arc_set_value(arc, target);
        return;
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, arc);
    lv_anim_set_values(&a, cur, target);
    lv_anim_set_duration(&a, ms);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, anim_exec_arc);
    lv_anim_start(&a);
}

void shelf_anim_cancel(lv_obj_t * obj)
{
    if (!obj) return;
    lv_anim_delete(obj, NULL);
}

void shelf_anim_opa(lv_obj_t * obj, lv_opa_t from, lv_opa_t to, uint32_t ms, lv_anim_completed_cb_t done)
{
    if (!obj) return;
    lv_anim_delete(obj, anim_exec_opa);
    lv_obj_set_style_opa(obj, from, 0);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_values(&a, (int32_t) from, (int32_t) to);
    lv_anim_set_duration(&a, ms);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, anim_exec_opa);
    if (done) lv_anim_set_completed_cb(&a, done);
    lv_anim_start(&a);
}

void shelf_anim_page_fade(lv_obj_t * page)
{
    if (!page) return;
    shelf_anim_opa(page, LV_OPA_30, LV_OPA_COVER, SHELF_ANIM_TAB_MS, NULL);
}

void shelf_anim_sheet_enter(lv_obj_t * card, int32_t from_y, int32_t to_y)
{
    if (!card) return;
    lv_obj_set_y(card, from_y);
    shelf_anim_move_y(card, to_y, SHELF_ANIM_SHEET_MS, NULL);
}

void shelf_anim_page_slide(lv_obj_t * incoming, int dir, int32_t dist)
{
    if (!incoming) return;
    if (dir == 0) {
        lv_anim_delete(incoming, anim_exec_tx);
        lv_obj_set_style_translate_x(incoming, 0, 0);
        return;
    }
    if (dist <= 0) dist = 120;
    int32_t from = (dir > 0) ? dist : -dist;
    shelf_anim_translate_x(incoming, from, 0, SHELF_ANIM_SLIDE_MS, SHELF_CURVE_EASE_OUT, NULL);
}

void shelf_anim_slide_out(lv_obj_t * outgoing, int dir, int32_t dist, lv_anim_completed_cb_t done)
{
    if (!outgoing) return;
    if (dist <= 0) dist = 120;
    int32_t cur = lv_obj_get_style_translate_x(outgoing, 0);
    int32_t to = (dir >= 0) ? -dist : dist;
    shelf_anim_translate_x(outgoing, cur, to, 150, SHELF_CURVE_EASE_OUT, done);
}

void shelf_anim_push_in(lv_obj_t * incoming)
{
    shelf_anim_page_slide(incoming, +1, 140);
}

void shelf_anim_pop_out(lv_obj_t * incoming)
{
    shelf_anim_page_slide(incoming, -1, 110);
}

int32_t shelf_motion_rubber_band(int32_t delta, int32_t linear_zone, int32_t max_px)
{
    int32_t sign = (delta < 0) ? -1 : 1;
    int32_t mag = (delta < 0) ? -delta : delta;
    if (linear_zone < 0) linear_zone = 0;

    int32_t out;
    if (mag <= linear_zone) {
        out = mag;
    } else {
        int32_t over = mag - linear_zone;
        out = linear_zone + (over * 3) / 4;
    }
    if (max_px > 0 && out > max_px) out = max_px;
    return sign * out;
}

bool shelf_motion_lock_axis(int32_t dx, int32_t dy, int32_t deadzone_px, int * out_axis)
{
    int32_t adx = (dx < 0) ? -dx : dx;
    int32_t ady = (dy < 0) ? -dy : dy;
    if (deadzone_px <= 0) deadzone_px = 12;

    if (adx < deadzone_px && ady < deadzone_px) return false;

    if (adx >= deadzone_px && adx * 10 > ady * 14) {
        if (out_axis) *out_axis = 1;
        return true;
    }
    if (ady >= deadzone_px || adx >= deadzone_px + 8) {
        if (out_axis) *out_axis = 2;
        return true;
    }
    return false;
}

/* ======================================= 8. Collapsible Header + Floating Chrome */

static lv_obj_t * collapsible_rim_target(lv_obj_t * floating_bar)
{
    if (!floating_bar || !lv_obj_is_valid(floating_bar)) return NULL;
    if (lv_obj_get_child_count(floating_bar) > 0) {
        lv_obj_t * ch0 = lv_obj_get_child(floating_bar, 0);
        if (ch0 && lv_obj_check_type(ch0, &lv_textarea_class)) {
            return ch0;
        }
    }
    return floating_bar;
}

static void collapsible_scroll_cb(lv_event_t * e)
{
    shelf_collapsible_header_t * ctrl = (shelf_collapsible_header_t *) lv_event_get_user_data(e);
    shelf_ui_collapsible_sync(ctrl);
}

static void collapsible_tap_top_cb(lv_event_t * e)
{
    shelf_collapsible_header_t * ctrl = (shelf_collapsible_header_t *) lv_event_get_user_data(e);
    shelf_ui_collapsible_scroll_to_top(ctrl);
}

static void collapsible_delete_cb(lv_event_t * e)
{
    shelf_collapsible_header_t * ctrl = (shelf_collapsible_header_t *) lv_event_get_user_data(e);
    if (!ctrl) return;
    ctrl->scroll = NULL;
    ctrl->header = NULL;
    ctrl->floating_bar = NULL;
    ctrl->backdrop = NULL;
    ctrl->hairline = NULL;
    ctrl->tap_top_zone = NULL;
    ctrl->pinned = false;
    ctrl->last_offset = -1;
}

void shelf_ui_collapsible_init(shelf_collapsible_header_t * ctrl, const shelf_collapsible_cfg_t * cfg)
{
    if (!ctrl || !cfg || !cfg->parent || !cfg->scroll) return;
    ensure_theme();
    memset(ctrl, 0, sizeof(*ctrl));

    ctrl->scroll = cfg->scroll;
    ctrl->header = cfg->header;
    ctrl->floating_bar = cfg->floating_bar;
    ctrl->collapse_px = (cfg->collapse_px > 0) ? cfg->collapse_px : 108;
    ctrl->last_offset = -1;
    ctrl->dark = cfg->dark;
    ctrl->use_pinned_rim = cfg->use_pinned_rim;
    ctrl->on_change = cfg->on_change;
    ctrl->user_data = cfg->user_data;

    int32_t apron_h = cfg->pinned_apron_h > 0 ? cfg->pinned_apron_h
                                              : (cfg->floating_bar ? 74 : 44);
    ctrl->backdrop = shelf_ui_box(cfg->parent, 0, 0, SHELF_W, apron_h);
    lv_obj_set_style_bg_color(ctrl->backdrop,
                              lv_color_hex(cfg->dark ? SHELF_DARK_CANVAS : SHELF_COL_CANVAS), 0);
    lv_obj_set_style_bg_opa(ctrl->backdrop, LV_OPA_TRANSP, 0);
    lv_obj_clear_flag(ctrl->backdrop, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(ctrl->backdrop, LV_OBJ_FLAG_HIDDEN);

    ctrl->hairline = shelf_ui_divider(ctrl->backdrop, 0, apron_h - 1, SHELF_W, cfg->dark);
    lv_obj_set_style_bg_opa(ctrl->hairline, LV_OPA_TRANSP, 0);

    if (cfg->tap_top_to_scroll) {
        ctrl->tap_top_zone = shelf_ui_box(cfg->parent, 0, 0, SHELF_W, apron_h);
        lv_obj_add_flag(ctrl->tap_top_zone, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(ctrl->tap_top_zone, LV_OBJ_FLAG_GESTURE_BUBBLE);
        lv_obj_add_flag(ctrl->tap_top_zone, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_event_cb(ctrl->tap_top_zone, collapsible_tap_top_cb,
                            LV_EVENT_SHORT_CLICKED, ctrl);
    }

    /* Z-order: scroll < backdrop < tap_top_zone < header < floating_bar */
    lv_obj_move_foreground(ctrl->backdrop);
    if (ctrl->tap_top_zone) lv_obj_move_foreground(ctrl->tap_top_zone);
    if (ctrl->header && lv_obj_get_parent(ctrl->header) == cfg->parent) {
        lv_obj_move_foreground(ctrl->header);
    }
    if (ctrl->floating_bar && lv_obj_get_parent(ctrl->floating_bar) == cfg->parent) {
        lv_obj_move_foreground(ctrl->floating_bar);
    }

    lv_obj_add_event_cb(ctrl->scroll, collapsible_scroll_cb, LV_EVENT_SCROLL, ctrl);
    lv_obj_add_event_cb(ctrl->scroll, collapsible_delete_cb, LV_EVENT_DELETE, ctrl);

    shelf_ui_collapsible_sync(ctrl);
}

void shelf_ui_collapsible_sync(shelf_collapsible_header_t * ctrl)
{
    if (!ctrl || !ctrl->scroll || !lv_obj_is_valid(ctrl->scroll)) return;

    int32_t sy = lv_obj_get_scroll_y(ctrl->scroll);
    int32_t off = sy;
    if (off < 0) off = 0;
    if (off > ctrl->collapse_px) off = ctrl->collapse_px;

    /* Integer dirty-guard: 0 work and 0 flushes when scroll stays past collapse_px or at rest */
    if (off == ctrl->last_offset) return;
    ctrl->last_offset = off;

    int32_t progress = (ctrl->collapse_px > 0) ? (off * 1000) / ctrl->collapse_px : 1000;
    if (progress < 0) progress = 0;
    if (progress > 1000) progress = 1000;

    if (ctrl->header && lv_obj_is_valid(ctrl->header)) {
        lv_obj_set_style_translate_y(ctrl->header, -off, 0);
        if (progress >= 680) {
            lv_obj_add_flag(ctrl->header, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_remove_flag(ctrl->header, LV_OBJ_FLAG_HIDDEN);
            lv_opa_t hopa = (lv_opa_t) (255 - (progress * 255) / 680);
            lv_obj_set_style_opa(ctrl->header, hopa, 0);
        }
    }

    if (ctrl->floating_bar && lv_obj_is_valid(ctrl->floating_bar)) {
        lv_obj_set_style_translate_y(ctrl->floating_bar, -off, 0);
    }

    if (ctrl->backdrop && lv_obj_is_valid(ctrl->backdrop)) {
        if (progress <= 550) {
            lv_obj_add_flag(ctrl->backdrop, LV_OBJ_FLAG_HIDDEN);
        } else {
            int32_t bp = ((progress - 550) * 255) / 450;
            if (bp < 0) bp = 0;
            if (bp > 255) bp = 255;
            lv_obj_remove_flag(ctrl->backdrop, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_bg_opa(ctrl->backdrop, (lv_opa_t) bp, 0);
            if (ctrl->hairline && lv_obj_is_valid(ctrl->hairline)) {
                lv_obj_set_style_bg_opa(ctrl->hairline, (lv_opa_t) bp, 0);
            }
        }
    }

    bool now_pinned = (progress >= 900);
    if (now_pinned != ctrl->pinned) {
        ctrl->pinned = now_pinned;
        if (ctrl->tap_top_zone && lv_obj_is_valid(ctrl->tap_top_zone)) {
            if (now_pinned) lv_obj_remove_flag(ctrl->tap_top_zone, LV_OBJ_FLAG_HIDDEN);
            else lv_obj_add_flag(ctrl->tap_top_zone, LV_OBJ_FLAG_HIDDEN);
        }
        if (ctrl->use_pinned_rim && !ctrl->dark && ctrl->floating_bar) {
            lv_obj_t * rim_tgt = collapsible_rim_target(ctrl->floating_bar);
            if (rim_tgt) {
                if (now_pinned) lv_obj_add_style(rim_tgt, &g_shelf_styles.pinned_bar_light, 0);
                else lv_obj_remove_style(rim_tgt, &g_shelf_styles.pinned_bar_light, 0);
            }
        }
    }

    if (ctrl->on_change) {
        ctrl->on_change(ctrl, progress, ctrl->pinned, ctrl->user_data);
    }
}

void shelf_ui_collapsible_reset(shelf_collapsible_header_t * ctrl, bool animate)
{
    if (!ctrl || !ctrl->scroll || !lv_obj_is_valid(ctrl->scroll)) return;
    lv_obj_scroll_to_y(ctrl->scroll, 0, animate ? LV_ANIM_ON : LV_ANIM_OFF);
    if (!animate) {
        ctrl->last_offset = -1;
        shelf_ui_collapsible_sync(ctrl);
    }
}

void shelf_ui_collapsible_scroll_to_top(shelf_collapsible_header_t * ctrl)
{
    if (!ctrl || !ctrl->scroll || !lv_obj_is_valid(ctrl->scroll)) return;
    lv_obj_scroll_to_y(ctrl->scroll, 0, LV_ANIM_ON);
}

/* ======================================= 9. Swipe-Deck & Frosted Peek-Glass */

static void swipe_sync_peek_geometry(shelf_swipe_deck_t * deck)
{
    if (!deck || !deck->cfg.card || !deck->peek_card) return;
    if (!lv_obj_is_valid(deck->cfg.card) || !lv_obj_is_valid(deck->peek_card)) return;

    lv_obj_update_layout(deck->cfg.card);
    int32_t cx = lv_obj_get_x(deck->cfg.card);
    int32_t cy = lv_obj_get_y(deck->cfg.card);
    int32_t cw = lv_obj_get_width(deck->cfg.card);
    int32_t ch = lv_obj_get_height(deck->cfg.card);
    if (cw <= 0) cw = SHELF_CONTENT_W;
    if (ch <= 0) ch = 80;

    deck->card_w = cw;
    lv_obj_set_pos(deck->peek_card, cx, cy);
    lv_obj_set_size(deck->peek_card, cw, ch);

    int32_t r = lv_obj_get_style_radius(deck->cfg.card, 0);
    if (r > 0) lv_obj_set_style_radius(deck->peek_card, r, 0);

    if (deck->peek_bar) {
        lv_obj_set_y(deck->peek_bar, ch - 3);
    }
}

static void swipe_layout_peek_content(shelf_swipe_deck_t * deck, int dir)
{
    if (!deck || !deck->peek_card) return;
    int32_t cw = deck->card_w > 0 ? deck->card_w : lv_obj_get_width(deck->peek_card);
    int32_t ch = lv_obj_get_height(deck->peek_card);
    if (cw <= 0) cw = SHELF_CONTENT_W;
    if (ch <= 0) ch = 80;

    bool right_edge = (dir > 0); /* dir=+1 (left drag) exposes right side */
    lv_text_align_t align = right_edge ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_LEFT;
    bool compact = deck->cfg.compact || (ch <= 68);
    int32_t text_w = cw - 60;
    if (text_w < 80) text_w = 80;
    int32_t text_x = right_edge ? 16 : 44;

    if (compact) {
        int32_t avail_h = (ch > 4) ? (ch - 4) : ch;
        int32_t y0 = (avail_h - 34) / 2;
        if (y0 < 6) y0 = 6;
        int32_t ic_y = (avail_h - 20) / 2;
        if (ic_y < 4) ic_y = 4;
        int32_t ic_x = right_edge ? (cw - 34) : 14;
        if (deck->peek_icon) lv_obj_set_pos(deck->peek_icon, ic_x, ic_y);
        if (deck->peek_badge) {
            lv_obj_set_pos(deck->peek_badge, text_x, y0);
            lv_obj_set_width(deck->peek_badge, text_w);
            lv_obj_set_style_text_align(deck->peek_badge, align, 0);
        }
        if (deck->peek_title) {
            lv_obj_set_pos(deck->peek_title, text_x, y0 + 18);
            lv_obj_set_width(deck->peek_title, text_w);
            lv_obj_set_style_text_align(deck->peek_title, align, 0);
        }
        if (deck->peek_sub) lv_obj_add_flag(deck->peek_sub, LV_OBJ_FLAG_HIDDEN);
    } else if (ch <= 84) {
        /* Compact 3-line decks (69..84px: Lockscreen 80px, Drawer 84px):
         * center kicker/title/artist above the 3px bottom readiness bar. */
        int32_t avail_h = (ch > 4) ? (ch - 4) : ch;
        bool has_sub = deck->peek_sub && !lv_obj_has_flag(deck->peek_sub, LV_OBJ_FLAG_HIDDEN);
        int32_t block_h = has_sub ? 52 : 35;
        int32_t y0 = (avail_h - block_h) / 2;
        if (y0 < 6) y0 = 6;
        int32_t ic_y = y0 - 3;
        if (ic_y < 2) ic_y = 2;
        int32_t ic_x = right_edge ? (cw - 36) : 16;
        if (deck->peek_icon) lv_obj_set_pos(deck->peek_icon, ic_x, ic_y);
        if (deck->peek_badge) {
            lv_obj_set_pos(deck->peek_badge, right_edge ? 16 : 42, y0);
            lv_obj_set_width(deck->peek_badge, cw - 58);
            lv_obj_set_style_text_align(deck->peek_badge, align, 0);
        }
        if (deck->peek_title) {
            lv_obj_set_pos(deck->peek_title, 16, y0 + 18);
            lv_obj_set_width(deck->peek_title, cw - 32);
            lv_obj_set_style_text_align(deck->peek_title, align, 0);
        }
        if (deck->peek_sub) {
            lv_obj_set_pos(deck->peek_sub, 16, y0 + 40);
            lv_obj_set_width(deck->peek_sub, cw - 32);
            lv_obj_set_style_text_align(deck->peek_sub, align, 0);
        }
    } else if (ch >= 116) {
        int32_t y0 = (ch - 76) / 2;
        int32_t ic_x = right_edge ? (cw - 40) : 18;
        if (deck->peek_icon) lv_obj_set_pos(deck->peek_icon, ic_x, y0);
        if (deck->peek_badge) {
            lv_obj_set_pos(deck->peek_badge, right_edge ? 18 : 48, y0 + 2);
            lv_obj_set_width(deck->peek_badge, cw - 66);
            lv_obj_set_style_text_align(deck->peek_badge, align, 0);
        }
        if (deck->peek_title) {
            lv_obj_set_pos(deck->peek_title, 18, y0 + 26);
            lv_obj_set_width(deck->peek_title, cw - 36);
            lv_obj_set_style_text_align(deck->peek_title, align, 0);
        }
        if (deck->peek_sub) {
            lv_obj_set_pos(deck->peek_sub, 18, y0 + 52);
            lv_obj_set_width(deck->peek_sub, cw - 36);
            lv_obj_set_style_text_align(deck->peek_sub, align, 0);
        }
    } else {
        /* Mid-height cards (70..115px: Drawer / Lockscreen now-playing) */
        int32_t ic_x = right_edge ? (cw - 36) : 16;
        if (deck->peek_icon) lv_obj_set_pos(deck->peek_icon, ic_x, 10);
        if (deck->peek_badge) {
            lv_obj_set_pos(deck->peek_badge, right_edge ? 16 : 42, 11);
            lv_obj_set_width(deck->peek_badge, cw - 58);
            lv_obj_set_style_text_align(deck->peek_badge, align, 0);
        }
        if (deck->peek_title) {
            lv_obj_set_pos(deck->peek_title, 16, 32);
            lv_obj_set_width(deck->peek_title, cw - 32);
            lv_obj_set_style_text_align(deck->peek_title, align, 0);
        }
        if (deck->peek_sub) {
            lv_obj_set_pos(deck->peek_sub, 16, 56);
            lv_obj_set_width(deck->peek_sub, cw - 32);
            lv_obj_set_style_text_align(deck->peek_sub, align, 0);
        }
    }
}

static void swipe_populate_peek(shelf_swipe_deck_t * deck, int dir)
{
    if (!deck || !deck->peek_card) return;

    shelf_swipe_peek_t info;
    memset(&info, 0, sizeof(info));
    info.available = true;
    info.badge = (dir > 0) ? "下一首" : "上一首";
    info.icon = (dir > 0) ? "skip_next_fill" : "skip_previous_fill";
    info.accent_color = (deck->cfg.style == SHELF_SWIPE_STYLE_DISMISS)
                            ? SHELF_COL_ERROR : SHELF_COL_PRIMARY;

    if (deck->cfg.on_peek) {
        deck->cfg.on_peek(deck, dir, &info, deck->cfg.user_data);
    }

    deck->peek_available = info.available;
    deck->accent_col = info.accent_color ? info.accent_color : SHELF_COL_PRIMARY;
    deck->ready_triggered = false;

    bool dark_fg = (deck->cfg.style == SHELF_SWIPE_STYLE_GLASS_DARK ||
                    deck->cfg.style == SHELF_SWIPE_STYLE_DISMISS);
    uint32_t fg_main = dark_fg ? SHELF_DARK_ON_SURFACE : SHELF_COL_ON_SURFACE;
    uint32_t fg_sub = dark_fg ? SHELF_DARK_ON_VARIANT : SHELF_COL_ON_SURFACE_VARIANT;
    uint32_t badge_col = (deck->cfg.style == SHELF_SWIPE_STYLE_DISMISS)
                             ? SHELF_COL_ON_PRIMARY
                             : (info.available ? deck->accent_col : fg_sub);

    if (deck->peek_icon) {
        const char * ic = (info.icon && info.icon[0])
                              ? info.icon
                              : (dir > 0 ? "skip_next_fill" : "skip_previous_fill");
        shelf_icon_set(deck->peek_icon, ic);
        lv_obj_set_style_image_recolor(deck->peek_icon, lv_color_hex(badge_col), 0);
    }
    if (deck->peek_badge) {
        lv_label_set_text(deck->peek_badge, info.badge ? info.badge : "");
        lv_obj_set_style_text_color(deck->peek_badge, lv_color_hex(badge_col), 0);
    }
    if (deck->peek_title) {
        lv_label_set_text(deck->peek_title, info.title ? info.title : "");
        lv_obj_set_style_text_color(deck->peek_title,
                                    lv_color_hex(info.available ? fg_main : fg_sub), 0);
    }
    if (deck->peek_sub) {
        if (info.subtitle && info.subtitle[0] && !deck->cfg.compact &&
            lv_obj_get_height(deck->peek_card) > 68) {
            lv_label_set_text(deck->peek_sub, info.subtitle);
            lv_obj_set_style_text_color(deck->peek_sub, lv_color_hex(fg_sub), 0);
            lv_obj_remove_flag(deck->peek_sub, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(deck->peek_sub, LV_OBJ_FLAG_HIDDEN);
        }
    }

    swipe_layout_peek_content(deck, dir);
}

static void swipe_apply_offset(shelf_swipe_deck_t * deck, int32_t dx)
{
    if (!deck || !deck->cfg.card || !lv_obj_is_valid(deck->cfg.card)) return;
    deck->vis_dx = dx;
    lv_obj_set_style_translate_x(deck->cfg.card, dx, 0);

    if (!deck->peek_card || !lv_obj_is_valid(deck->peek_card)) return;

    int32_t abs_dx = (dx < 0) ? -dx : dx;
    if (abs_dx <= 2 || deck->dir == 0) {
        lv_obj_add_flag(deck->peek_card, LV_OBJ_FLAG_HIDDEN);
        deck->ready_triggered = false;
        return;
    }

    int32_t cw = deck->card_w > 0 ? deck->card_w : SHELF_CONTENT_W;
    int32_t thresh = (cw * deck->cfg.threshold_pct) / 100;
    if (thresh < 32) thresh = 32;

    int32_t d_start = (cw * 12) / 100;
    int32_t t;
    if (d_start > 0 && abs_dx < d_start) {
        t = (abs_dx * 85) / d_start;
    } else {
        int32_t span = thresh - d_start;
        if (span < 1) span = 1;
        t = 85 + ((abs_dx - d_start) * 170) / span;
    }
    if (t < 0) t = 0;
    if (t > 255) t = 255;

    lv_obj_remove_flag(deck->peek_card, LV_OBJ_FLAG_HIDDEN);

    /* Direct RGB565 scanline opacity — ZERO offscreen layer allocation */
    lv_opa_t bg_opa = (lv_opa_t) ((236 * t) / 255);
    lv_opa_t bd_opa = (lv_opa_t) ((210 * t) / 255);
    lv_opa_t ol_opa = (lv_opa_t) ((180 * t) / 255);
    lv_opa_t fg_opa = (lv_opa_t) t;

    bool ready = deck->peek_available && (abs_dx >= thresh);
    if (deck->cfg.style == SHELF_SWIPE_STYLE_DISMISS) {
        uint32_t dismiss_idle = shelf_color_mix_hex(SHELF_COL_ERROR, SHELF_COL_SCRIM, 72);
        lv_obj_set_style_bg_color(deck->peek_card,
                                  lv_color_hex(ready ? SHELF_COL_ERROR : dismiss_idle), 0);
        lv_obj_set_style_bg_opa(deck->peek_card, bg_opa, 0);
    } else {
        uint32_t base_bd = (deck->cfg.style == SHELF_SWIPE_STYLE_GLASS_DARK)
                               ? shelf_color_mix_hex(SHELF_DARK_OUTLINE, 0xFFFFFF, 85)
                               : SHELF_COL_GLASS_BORDER;
        lv_obj_set_style_bg_opa(deck->peek_card, bg_opa, 0);
        lv_obj_set_style_border_color(deck->peek_card,
                                      lv_color_hex(ready ? deck->accent_col : base_bd), 0);
        lv_obj_set_style_border_opa(deck->peek_card, ready ? LV_OPA_COVER : bd_opa, 0);
        if (deck->cfg.style == SHELF_SWIPE_STYLE_GLASS_LIGHT) {
            lv_obj_set_style_outline_opa(deck->peek_card, ol_opa, 0);
        }
    }

    if (deck->peek_icon) lv_obj_set_style_image_opa(deck->peek_icon, fg_opa, 0);
    if (deck->peek_badge) lv_obj_set_style_text_opa(deck->peek_badge, fg_opa, 0);
    if (deck->peek_title) lv_obj_set_style_text_opa(deck->peek_title, fg_opa, 0);
    if (deck->peek_sub) lv_obj_set_style_text_opa(deck->peek_sub, fg_opa, 0);

    if (deck->peek_bar) {
        if (!deck->peek_available) {
            lv_obj_set_width(deck->peek_bar, 0);
        } else {
            int32_t pct_1000 = (abs_dx * 1000) / thresh;
            if (pct_1000 > 1000) pct_1000 = 1000;
            int32_t bar_w = (abs_dx * pct_1000) / 1000;
            if (bar_w > cw) bar_w = cw;
            int32_t bar_x = (deck->dir > 0) ? (cw - bar_w) : 0;
            lv_obj_set_pos(deck->peek_bar, bar_x, lv_obj_get_height(deck->peek_card) - 3);
            lv_obj_set_width(deck->peek_bar, bar_w);
            lv_obj_set_style_bg_color(deck->peek_bar,
                                      lv_color_hex(ready ? deck->accent_col : SHELF_COL_OUTLINE), 0);
            lv_obj_set_style_bg_opa(deck->peek_bar, ready ? LV_OPA_COVER : fg_opa, 0);
        }
    }

    deck->ready_triggered = ready;
}

static void swipe_anim_exec(void * var, int32_t v)
{
    swipe_apply_offset((shelf_swipe_deck_t *) var, v);
}

static void swipe_spring_in_exec(void * var, int32_t v)
{
    shelf_swipe_deck_t * deck = (shelf_swipe_deck_t *) var;
    if (!deck || !deck->cfg.card || !lv_obj_is_valid(deck->cfg.card)) return;
    deck->vis_dx = v;
    lv_obj_set_style_translate_x(deck->cfg.card, v, 0);
}

static void swipe_bounce_done(lv_anim_t * a)
{
    shelf_swipe_deck_t * deck = (shelf_swipe_deck_t *) a->var;
    if (!deck) return;
    deck->vis_dx = 0;
    deck->dir = 0;
    deck->state = 0;
    deck->ready_triggered = false;
    if (deck->peek_card && lv_obj_is_valid(deck->peek_card)) {
        lv_obj_add_flag(deck->peek_card, LV_OBJ_FLAG_HIDDEN);
    }
}

static void swipe_commit_out_done(lv_anim_t * a)
{
    shelf_swipe_deck_t * deck = (shelf_swipe_deck_t *) a->var;
    if (!deck) return;

    int dir = deck->dir;
    deck->state = 0;
    deck->dir = 0;
    deck->ready_triggered = false;

    if (deck->peek_card && lv_obj_is_valid(deck->peek_card)) {
        lv_obj_add_flag(deck->peek_card, LV_OBJ_FLAG_HIDDEN);
    }

    if (deck->cfg.on_commit) {
        deck->cfg.on_commit(deck, dir, deck->cfg.user_data);
    }

    if (!deck->cfg.card || !lv_obj_is_valid(deck->cfg.card)) return;

    if (deck->cfg.spring_in && dir != 0) {
        int32_t cw = deck->card_w > 0 ? deck->card_w : SHELF_CONTENT_W;
        int32_t from = (dir > 0 ? 1 : -1) * ((cw * 55) / 100);
        lv_anim_delete(deck, NULL);
        lv_anim_t sa;
        lv_anim_init(&sa);
        lv_anim_set_var(&sa, deck);
        lv_anim_set_values(&sa, from, 0);
        lv_anim_set_duration(&sa, SHELF_ANIM_SPRING_MS);
        anim_apply_curve(&sa, SHELF_CURVE_SPRING_SOFT);
        lv_anim_set_exec_cb(&sa, swipe_spring_in_exec);
        lv_anim_start(&sa);
    } else {
        deck->vis_dx = 0;
        lv_obj_set_style_translate_x(deck->cfg.card, 0, 0);
    }
}

static void swipe_restore_scroll(shelf_swipe_deck_t * deck)
{
    if (!deck) return;
    if (deck->cfg.card && lv_obj_is_valid(deck->cfg.card)) {
        lv_obj_add_flag(deck->cfg.card, LV_OBJ_FLAG_SCROLL_CHAIN_VER);
    }
    if (deck->cfg.scroll_parent && lv_obj_is_valid(deck->cfg.scroll_parent)) {
        lv_obj_add_flag(deck->cfg.scroll_parent, LV_OBJ_FLAG_SCROLLABLE);
    }
}

static void swipe_card_event_cb(lv_event_t * e)
{
    shelf_swipe_deck_t * deck = (shelf_swipe_deck_t *) lv_event_get_user_data(e);
    if (!deck) return;

    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_DELETE) {
        lv_anim_delete(deck, NULL);
        if (deck->cfg.scroll_parent && lv_obj_is_valid(deck->cfg.scroll_parent)) {
            lv_obj_add_flag(deck->cfg.scroll_parent, LV_OBJ_FLAG_SCROLLABLE);
        }
        deck->cfg.card = NULL;
        deck->peek_card = NULL;
        deck->peek_icon = NULL;
        deck->peek_badge = NULL;
        deck->peek_title = NULL;
        deck->peek_sub = NULL;
        deck->peek_bar = NULL;
        deck->state = 0;
        return;
    }

    if (deck->state == 4) return;

    if (code == LV_EVENT_PRESSED) {
        lv_indev_t * indev = lv_indev_active();
        if (!indev) return;
        lv_anim_delete(deck, NULL);
        lv_indev_get_point(indev, &deck->press_pt);
        swipe_sync_peek_geometry(deck);
        deck->state = 1;
        deck->dir = 0;
        deck->consumed_click = false;
        deck->ready_triggered = false;
    } else if (code == LV_EVENT_PRESSING) {
        if (deck->state != 1 && deck->state != 2) return;
        lv_indev_t * indev = lv_indev_active();
        if (!indev) return;

        lv_point_t pt;
        lv_indev_get_point(indev, &pt);
        int32_t dx = pt.x - deck->press_pt.x;
        int32_t dy = pt.y - deck->press_pt.y;

        if (deck->state == 1) {
            int axis = 0;
            if (!shelf_motion_lock_axis(dx, dy, 12, &axis)) return;
            if (axis != 1) {
                deck->state = 3; /* Yielded to vertical scroll */
                return;
            }
            deck->state = 2;
            deck->lock_x = deck->press_pt.x + (dx > 0 ? 12 : -12);
            deck->consumed_click = true;
            lv_obj_clear_state(deck->cfg.card, LV_STATE_PRESSED);
            lv_obj_clear_flag(deck->cfg.card, LV_OBJ_FLAG_SCROLL_CHAIN_VER);
            if (deck->cfg.scroll_parent && lv_obj_is_valid(deck->cfg.scroll_parent)) {
                lv_obj_clear_flag(deck->cfg.scroll_parent, LV_OBJ_FLAG_SCROLLABLE);
            }
        }

        int32_t eff_dx = pt.x - deck->lock_x;
        int new_dir = (eff_dx < 0) ? +1 : (eff_dx > 0 ? -1 : deck->dir);
        bool allowed = (new_dir > 0 && deck->cfg.allow_left) ||
                       (new_dir < 0 && deck->cfg.allow_right);

        int32_t vis_dx = 0;
        if (!allowed) {
            deck->dir = 0;
            vis_dx = shelf_motion_rubber_band(eff_dx / 4, 0, 18);
        } else {
            if (new_dir != deck->dir && new_dir != 0) {
                deck->dir = (int8_t) new_dir;
                swipe_populate_peek(deck, new_dir);
            }
            if (!deck->peek_available) {
                vis_dx = shelf_motion_rubber_band(eff_dx / 4, 0, 28);
            } else {
                int32_t lin = (deck->card_w * 35) / 100;
                int32_t cap = (deck->card_w * 65) / 100;
                vis_dx = shelf_motion_rubber_band(eff_dx, lin, cap);
            }
        }
        swipe_apply_offset(deck, vis_dx);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        swipe_restore_scroll(deck);
        if (deck->state != 2) {
            deck->state = 0;
            return;
        }

        int32_t cw = deck->card_w > 0 ? deck->card_w : SHELF_CONTENT_W;
        int32_t thresh = (cw * deck->cfg.threshold_pct) / 100;
        if (thresh < 32) thresh = 32;
        int32_t abs_dx = (deck->vis_dx < 0) ? -deck->vis_dx : deck->vis_dx;
        bool allowed = (deck->dir > 0 && deck->cfg.allow_left) ||
                       (deck->dir < 0 && deck->cfg.allow_right);

        if (code == LV_EVENT_RELEASED && allowed && deck->peek_available && abs_dx >= thresh) {
            deck->state = 4;
            int32_t to_dx = (deck->dir > 0) ? -cw : cw;
            lv_anim_delete(deck, NULL);
            lv_anim_t a;
            lv_anim_init(&a);
            lv_anim_set_var(&a, deck);
            lv_anim_set_values(&a, deck->vis_dx, to_dx);
            lv_anim_set_duration(&a, 130);
            lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
            lv_anim_set_exec_cb(&a, swipe_anim_exec);
            lv_anim_set_completed_cb(&a, swipe_commit_out_done);
            lv_anim_start(&a);
        } else {
            deck->state = 0;
            lv_anim_delete(deck, NULL);
            lv_anim_t a;
            lv_anim_init(&a);
            lv_anim_set_var(&a, deck);
            lv_anim_set_values(&a, deck->vis_dx, 0);
            lv_anim_set_duration(&a, SHELF_ANIM_SPRING_MS);
            anim_apply_curve(&a, SHELF_CURVE_SPRING);
            lv_anim_set_exec_cb(&a, swipe_anim_exec);
            lv_anim_set_completed_cb(&a, swipe_bounce_done);
            lv_anim_start(&a);
        }
    }
}

void shelf_ui_swipe_deck_attach(shelf_swipe_deck_t * deck, const shelf_swipe_cfg_t * cfg)
{
    if (!deck || !cfg || !cfg->host || !cfg->card) return;
    ensure_theme();
    memset(deck, 0, sizeof(*deck));
    deck->cfg = *cfg;
    if (deck->cfg.threshold_pct == 0) deck->cfg.threshold_pct = 32;
    deck->accent_col = SHELF_COL_PRIMARY;

    /* Create behind-card frosted peek surface in host, positioned right behind card */
    deck->peek_card = shelf_ui_box(cfg->host, 0, 0, SHELF_CONTENT_W, 80);
    lv_obj_clear_flag(deck->peek_card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_clip_corner(deck->peek_card, true, 0);

    switch (cfg->style) {
    case SHELF_SWIPE_STYLE_GLASS_DARK:
    case SHELF_SWIPE_STYLE_MINIMAL:
        lv_obj_add_style(deck->peek_card, &g_shelf_styles.glass_dark, 0);
        break;
    case SHELF_SWIPE_STYLE_DISMISS:
        lv_obj_set_style_bg_color(deck->peek_card,
                                  lv_color_hex(shelf_color_mix_hex(SHELF_COL_ERROR, SHELF_COL_SCRIM, 72)), 0);
        lv_obj_set_style_bg_opa(deck->peek_card, 236, 0);
        lv_obj_set_style_radius(deck->peek_card, SHELF_RAD_MD, 0);
        break;
    case SHELF_SWIPE_STYLE_GLASS_LIGHT:
    default:
        lv_obj_add_style(deck->peek_card, &g_shelf_styles.glass_light, 0);
        break;
    }

    int ic_sz = cfg->compact ? 20 : 22;
    deck->peek_icon = shelf_ui_icon(deck->peek_card, "skip_next_fill", 0, 0, ic_sz, SHELF_COL_PRIMARY);
    lv_obj_clear_flag(deck->peek_icon, LV_OBJ_FLAG_CLICKABLE);

    deck->peek_badge = shelf_ui_label(deck->peek_card, "", SHELF_FONT_CAPTION, SHELF_COL_PRIMARY);
    lv_label_set_long_mode(deck->peek_badge, LV_LABEL_LONG_DOT);

    deck->peek_title = shelf_ui_label(deck->peek_card, "",
                                      cfg->compact ? SHELF_FONT_BODY : SHELF_FONT_BODY_LG,
                                      SHELF_COL_ON_SURFACE);
    lv_label_set_long_mode(deck->peek_title, LV_LABEL_LONG_DOT);

    deck->peek_sub = shelf_ui_label(deck->peek_card, "", SHELF_FONT_CAPTION,
                                    SHELF_COL_ON_SURFACE_VARIANT);
    lv_label_set_long_mode(deck->peek_sub, LV_LABEL_LONG_DOT);

    deck->peek_bar = shelf_ui_box(deck->peek_card, 0, 0, 0, 3);
    lv_obj_set_style_bg_color(deck->peek_bar, lv_color_hex(SHELF_COL_PRIMARY), 0);
    lv_obj_set_style_bg_opa(deck->peek_bar, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(deck->peek_bar, 2, 0);
    lv_obj_clear_flag(deck->peek_bar, LV_OBJ_FLAG_CLICKABLE);

    /* Place peek_card immediately behind cfg->card in draw order */
    uint32_t card_idx = lv_obj_get_index(cfg->card);
    lv_obj_move_to_index(deck->peek_card, (int32_t) card_idx);
    swipe_sync_peek_geometry(deck);
    lv_obj_add_flag(deck->peek_card, LV_OBJ_FLAG_HIDDEN);

    lv_obj_add_flag(cfg->card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(cfg->card, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(cfg->card, swipe_card_event_cb, LV_EVENT_PRESSED, deck);
    lv_obj_add_event_cb(cfg->card, swipe_card_event_cb, LV_EVENT_PRESSING, deck);
    lv_obj_add_event_cb(cfg->card, swipe_card_event_cb, LV_EVENT_RELEASED, deck);
    lv_obj_add_event_cb(cfg->card, swipe_card_event_cb, LV_EVENT_PRESS_LOST, deck);
    lv_obj_add_event_cb(cfg->card, swipe_card_event_cb, LV_EVENT_DELETE, deck);
}

void shelf_ui_swipe_deck_reset(shelf_swipe_deck_t * deck, bool animate)
{
    if (!deck) return;
    lv_anim_delete(deck, NULL);
    swipe_restore_scroll(deck);
    if (!deck->cfg.card || !lv_obj_is_valid(deck->cfg.card)) return;

    if (animate && deck->vis_dx != 0) {
        deck->state = 0;
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, deck);
        lv_anim_set_values(&a, deck->vis_dx, 0);
        lv_anim_set_duration(&a, SHELF_ANIM_SPRING_MS);
        anim_apply_curve(&a, SHELF_CURVE_SPRING);
        lv_anim_set_exec_cb(&a, swipe_anim_exec);
        lv_anim_set_completed_cb(&a, swipe_bounce_done);
        lv_anim_start(&a);
    } else {
        deck->vis_dx = 0;
        deck->dir = 0;
        deck->state = 0;
        deck->ready_triggered = false;
        lv_obj_set_style_translate_x(deck->cfg.card, 0, 0);
        if (deck->peek_card && lv_obj_is_valid(deck->peek_card)) {
            lv_obj_add_flag(deck->peek_card, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

bool shelf_ui_swipe_deck_is_active(const shelf_swipe_deck_t * deck)
{
    return deck && (deck->state == 2 || deck->state == 4);
}

bool shelf_ui_swipe_deck_consumed(const shelf_swipe_deck_t * deck)
{
    return deck && deck->consumed_click;
}

void shelf_ui_swipe_deck_preview_offset(shelf_swipe_deck_t * deck, int32_t dx)
{
    if (!deck || !deck->cfg.card || !lv_obj_is_valid(deck->cfg.card)) return;
    lv_anim_delete(deck, NULL);
    swipe_sync_peek_geometry(deck);

    if (dx == 0) {
        deck->dir = 0;
        deck->state = 0;
        swipe_apply_offset(deck, 0);
        return;
    }

    int dir = (dx < 0) ? +1 : -1;
    deck->dir = (int8_t) dir;
    deck->state = 2;
    swipe_populate_peek(deck, dir);
    swipe_apply_offset(deck, dx);
}

/* ======================================= 10. Floating Value / Keycap Loupe */

static bool color_is_light(uint32_t hex)
{
    uint32_t r = (hex >> 16) & 0xFFu;
    uint32_t g = (hex >> 8) & 0xFFu;
    uint32_t b = hex & 0xFFu;
    return (r * 299u + g * 587u + b * 114u) > 165000u;
}

static void bubble_hide_done_cb(lv_anim_t * a)
{
    lv_obj_t * box = (lv_obj_t *) a->var;
    if (box && lv_obj_is_valid(box)) {
        lv_obj_add_flag(box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_opa(box, LV_OPA_COVER, 0);
    }
}

static void bubble_delete_cb(lv_event_t * e)
{
    shelf_drag_bubble_t * b = (shelf_drag_bubble_t *) lv_event_get_user_data(e);
    if (!b) return;
    if (b->box) lv_anim_delete(b->box, NULL);
    b->box = NULL;
    b->lbl = NULL;
    b->sub_lbl = NULL;
    b->visible = false;
}

void shelf_ui_drag_bubble_init(shelf_drag_bubble_t * b, lv_obj_t * parent,
                               shelf_bubble_kind_t kind, bool dark)
{
    if (!b || !parent) return;
    ensure_theme();
    memset(b, 0, sizeof(*b));
    b->kind = kind;

    if (kind == SHELF_BUBBLE_KEYCAP) {
        b->y_offset = 62; /* 56px height + 6px clearance above key top */
        b->last_bg = SHELF_COL_SURFACE_CARD;
        b->box = shelf_ui_box(parent, 0, 0, 48, 56);
        lv_obj_set_style_bg_color(b->box, lv_color_hex(SHELF_COL_SURFACE_CARD), 0);
        lv_obj_set_style_bg_opa(b->box, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(b->box, SHELF_RAD_SM, 0);
        lv_obj_set_style_border_width(b->box, 1, 0);
        lv_obj_set_style_border_color(b->box, lv_color_hex(SHELF_COL_PRIMARY), 0);
        lv_obj_set_style_border_opa(b->box, LV_OPA_COVER, 0);

        b->lbl = shelf_ui_label(b->box, "", SHELF_FONT_TITLE_MD, SHELF_COL_ON_SURFACE);
        lv_obj_center(b->lbl);
    } else {
        b->y_offset = 54;
        uint32_t bg = dark ? SHELF_DARK_ON_SURFACE : SHELF_COL_PRIMARY;
        uint32_t fg = dark ? SHELF_DARK_CANVAS : SHELF_COL_ON_PRIMARY;
        b->last_bg = bg;

        b->box = shelf_ui_box(parent, 0, 0, LV_SIZE_CONTENT, 34);
        lv_obj_set_style_min_width(b->box, 76, 0);
        lv_obj_set_style_pad_hor(b->box, 14, 0);
        lv_obj_set_style_pad_ver(b->box, 4, 0);
        lv_obj_set_style_bg_color(b->box, lv_color_hex(bg), 0);
        lv_obj_set_style_bg_opa(b->box, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(b->box, SHELF_RAD_PILL, 0);
        lv_obj_set_style_border_width(b->box, 1, 0);
        lv_obj_set_style_border_color(b->box,
                                      lv_color_hex(dark ? SHELF_COL_PRIMARY : SHELF_COL_SURFACE_CARD), 0);
        lv_obj_set_style_border_opa(b->box, dark ? LV_OPA_COVER : 60, 0);
        lv_obj_set_flex_flow(b->box, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(b->box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(b->box, 6, 0);

        b->sub_lbl = shelf_ui_label(b->box, "", SHELF_FONT_CAPTION, fg);
        lv_obj_set_style_text_opa(b->sub_lbl, 210, 0);
        lv_obj_add_flag(b->sub_lbl, LV_OBJ_FLAG_HIDDEN);

        b->lbl = shelf_ui_label(b->box, "", SHELF_FONT_BODY_LG, fg);
    }

    lv_obj_clear_flag(b->box, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(b->box, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(b->box, bubble_delete_cb, LV_EVENT_DELETE, b);
}

void shelf_ui_drag_bubble_show(shelf_drag_bubble_t * b, int32_t anchor_x, int32_t anchor_y,
                               const char * text, const char * sub_text, uint32_t accent_bg)
{
    if (!b || !b->box || !lv_obj_is_valid(b->box)) return;

    lv_anim_delete(b->box, NULL);
    lv_obj_set_style_opa(b->box, LV_OPA_COVER, 0);

    bool dirty_layout = false;
    const char * t = text ? text : "";
    if (b->lbl && strcmp(lv_label_get_text(b->lbl), t) != 0) {
        lv_label_set_text(b->lbl, t);
        dirty_layout = true;
    }

    if (b->sub_lbl) {
        if (sub_text && sub_text[0]) {
            if (lv_obj_has_flag(b->sub_lbl, LV_OBJ_FLAG_HIDDEN)) {
                lv_obj_remove_flag(b->sub_lbl, LV_OBJ_FLAG_HIDDEN);
                dirty_layout = true;
            }
            if (strcmp(lv_label_get_text(b->sub_lbl), sub_text) != 0) {
                lv_label_set_text(b->sub_lbl, sub_text);
                dirty_layout = true;
            }
        } else if (!lv_obj_has_flag(b->sub_lbl, LV_OBJ_FLAG_HIDDEN)) {
            lv_obj_add_flag(b->sub_lbl, LV_OBJ_FLAG_HIDDEN);
            dirty_layout = true;
        }
    }

    if (accent_bg != 0 && accent_bg != b->last_bg) {
        b->last_bg = accent_bg;
        lv_obj_set_style_bg_color(b->box, lv_color_hex(accent_bg), 0);
        uint32_t fg = color_is_light(accent_bg) ? SHELF_LIGHT_ON_SURFACE : SHELF_LIGHT_ON_PRIMARY;
        if (b->lbl) lv_obj_set_style_text_color(b->lbl, lv_color_hex(fg), 0);
        if (b->sub_lbl) lv_obj_set_style_text_color(b->sub_lbl, lv_color_hex(fg), 0);
    }

    if (!b->visible || lv_obj_has_flag(b->box, LV_OBJ_FLAG_HIDDEN)) {
        lv_obj_remove_flag(b->box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(b->box);
        b->visible = true;
        dirty_layout = true;
    }

    if (dirty_layout) lv_obj_update_layout(b->box);
    int32_t bw = lv_obj_get_width(b->box);
    int32_t bh = lv_obj_get_height(b->box);
    if (bw <= 0) bw = (b->kind == SHELF_BUBBLE_KEYCAP) ? 48 : 76;
    if (bh <= 0) bh = (b->kind == SHELF_BUBBLE_KEYCAP) ? 56 : 34;

    int32_t margin = (b->kind == SHELF_BUBBLE_KEYCAP) ? 4 : 8;
    int32_t bx = anchor_x - bw / 2;
    if (bx < margin) bx = margin;
    if (bx > SHELF_W - bw - margin) bx = SHELF_W - bw - margin;

    int32_t by = anchor_y - b->y_offset;
    if (by < 8) by = 8;
    if (by > SHELF_H - bh - 8) by = SHELF_H - bh - 8;

    lv_obj_t * parent = lv_obj_get_parent(b->box);
    if (parent) {
        lv_area_t pa;
        lv_obj_get_coords(parent, &pa);
        bx -= pa.x1;
        by -= pa.y1;
    }

    if (lv_obj_get_x(b->box) != bx || lv_obj_get_y(b->box) != by) {
        lv_obj_set_pos(b->box, bx, by);
    }
}

void shelf_ui_drag_bubble_show_for_obj(shelf_drag_bubble_t * b, lv_obj_t * target,
                                       const char * text, const char * sub_text, uint32_t accent_bg)
{
    if (!b || !target || !lv_obj_is_valid(target)) return;

    lv_area_t a;
    lv_obj_get_coords(target, &a);
    int32_t w = lv_area_get_width(&a);
    int32_t h = lv_area_get_height(&a);
    int32_t ax = (a.x1 + a.x2) / 2;
    int32_t ay = a.y1;

    if (lv_obj_check_type(target, &lv_slider_class)) {
        int32_t vmin = lv_slider_get_min_value(target);
        int32_t vmax = lv_slider_get_max_value(target);
        int32_t val = lv_slider_get_value(target);
        int32_t span = vmax - vmin;
        if (span > 0) {
            if (w >= h) {
                ax = a.x1 + ((val - vmin) * w) / span;
                ay = a.y1;
            } else {
                ax = (a.x1 + a.x2) / 2;
                ay = a.y2 - ((val - vmin) * h) / span;
            }
        }
    }

    shelf_ui_drag_bubble_show(b, ax, ay, text, sub_text, accent_bg);
}

void shelf_ui_drag_bubble_hide(shelf_drag_bubble_t * b, bool animate)
{
    if (!b || !b->box || !lv_obj_is_valid(b->box)) return;
    b->visible = false;
    lv_anim_delete(b->box, NULL);

    if (animate && !lv_obj_has_flag(b->box, LV_OBJ_FLAG_HIDDEN)) {
        lv_opa_t cur = lv_obj_get_style_opa(b->box, 0);
        shelf_anim_opa(b->box, cur, LV_OPA_TRANSP, SHELF_ANIM_MICRO_MS, bubble_hide_done_cb);
    } else {
        lv_obj_add_flag(b->box, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_style_opa(b->box, LV_OPA_COVER, 0);
    }
}

/* ======================================= 11. Tactile Press Micro-Feedback */

void shelf_ui_add_tactile(lv_obj_t * obj, shelf_tactile_kind_t kind)
{
    if (!obj || kind == SHELF_TACTILE_NONE) return;
    ensure_theme();

    switch (kind) {
    case SHELF_TACTILE_NUDGE:
        lv_obj_add_style(obj, &g_shelf_styles.press_nudge, LV_STATE_PRESSED);
        break;
    case SHELF_TACTILE_ICON_RING:
        lv_obj_add_style(obj, &g_shelf_styles.press_nudge, LV_STATE_PRESSED);
        lv_obj_add_style(obj, &g_shelf_styles.press_ring, LV_STATE_PRESSED);
        break;
    case SHELF_TACTILE_PULSE_LIGHT:
        lv_obj_add_style(obj, &g_shelf_styles.pressed_light, LV_STATE_PRESSED);
        lv_obj_add_style(obj, &s_press_nudge_1px, LV_STATE_PRESSED);
        break;
    case SHELF_TACTILE_PULSE_DARK:
        lv_obj_add_style(obj, &g_shelf_styles.pressed_dark, LV_STATE_PRESSED);
        lv_obj_add_style(obj, &s_press_nudge_1px, LV_STATE_PRESSED);
        break;
    case SHELF_TACTILE_NONE:
    default:
        break;
    }
}
