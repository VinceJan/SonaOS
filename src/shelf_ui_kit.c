#include "shelf_ui_kit.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "shelf_pinyin_lut.inc"

static void ensure_theme(void)
{
    if (!g_shelf_styles.initialized) shelf_theme_init();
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

/* =================================================== 2. Headers & Home Bar */

shelf_header_t shelf_ui_header_large(lv_obj_t * parent, const char * title,
                                     const char * subtitle,
                                     const char * action_icon, const char * action_label,
                                     lv_event_cb_t action_cb, void * user_data)
{
    ensure_theme();
    shelf_header_t hdr = {0};

    hdr.title = shelf_ui_label(parent, title, SHELF_FONT_DISPLAY, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(hdr.title, SHELF_MARGIN_X, SHELF_HDR_LARGE_TITLE_Y);

    if (subtitle && subtitle[0]) {
        hdr.subtitle = shelf_ui_label(parent, subtitle, SHELF_FONT_BODY,
                                      SHELF_COL_ON_SURFACE_VARIANT);
        lv_obj_set_pos(hdr.subtitle, SHELF_MARGIN_X, SHELF_HDR_LARGE_TITLE_Y + 56);
    }

    if (action_label && action_label[0]) {
        lv_obj_t * btn = shelf_ui_button(parent, 0, 0, LV_SIZE_CONTENT, SHELF_TOUCH_MIN,
                                         SHELF_BTN_FILLED, action_icon, action_label,
                                         action_cb, user_data);
        lv_obj_set_style_pad_hor(btn, 18, 0);
        lv_obj_align(btn, LV_ALIGN_TOP_RIGHT, -SHELF_MARGIN_X, SHELF_HDR_LARGE_TITLE_Y + 4);
        hdr.action_btn = btn;
    } else if (action_icon && action_icon[0]) {
        hdr.action_btn = shelf_ui_button(parent,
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
    lv_obj_t * hit = shelf_ui_box(parent, 0, SHELF_HOME_HIT_Y,
                                  SHELF_W, SHELF_H - SHELF_HOME_HIT_Y);
    lv_obj_add_flag(hit, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(hit, LV_OBJ_FLAG_GESTURE_BUBBLE);
    if (click_cb) lv_obj_add_event_cb(hit, click_cb, LV_EVENT_SHORT_CLICKED, NULL);
    if (gesture_cb) lv_obj_add_event_cb(hit, gesture_cb, LV_EVENT_GESTURE, NULL);

    lv_obj_t * pill = shelf_ui_box(hit, (SHELF_W - 120) / 2,
                                   SHELF_HOME_PILL_Y - SHELF_HOME_HIT_Y, 120, 5);
    lv_obj_set_style_bg_color(pill, lv_color_hex(dark ? SHELF_DARK_ON_SURFACE : SHELF_COL_ON_SURFACE), 0);
    lv_obj_set_style_bg_opa(pill, dark ? 185 : 95, 0);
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
        shelf_anim_move_x(tabs->indicator, target_x, SHELF_ANIM_TAB_MS, NULL);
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
    for (int i = 0; i < count; i++) {
        int sx = 12 + i * slot_w;
        lv_obj_t * hit = shelf_ui_box(out->bar, sx, 4, slot_w, bar_h - 8);
        lv_obj_add_flag(hit, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_clear_flag(hit, LV_OBJ_FLAG_GESTURE_BUBBLE);
        if (on_select) {
            lv_obj_add_event_cb(hit, on_select, LV_EVENT_SHORT_CLICKED, (void *) (intptr_t) i);
        }

        int pill_w = slot_w > 80 ? 74 : (slot_w - 8);
        lv_obj_t * pill = shelf_ui_box(hit, (slot_w - pill_w) / 2, 6, pill_w, 34);
        lv_obj_set_style_radius(pill, 17, 0);
        lv_obj_set_style_bg_color(pill, lv_color_hex(SHELF_COL_PRIMARY_CONTAINER), 0);
        lv_obj_set_style_bg_opa(pill, i == initial ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_clear_flag(pill, LV_OBJ_FLAG_CLICKABLE);

        uint32_t col = (i == initial) ? SHELF_COL_PRIMARY : SHELF_COL_ON_SURFACE_VARIANT;
        lv_obj_t * ic = shelf_ui_icon(hit, (icons && icons[i]) ? icons[i] : "music_note",
                                      (slot_w - 22) / 2, 12, 22, col);
        lv_obj_t * lbl = shelf_ui_label(hit, (labels && labels[i]) ? labels[i] : "",
                                        SHELF_FONT_CAPTION, col);
        lv_obj_set_width(lbl, slot_w);
        lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_pos(lbl, 0, 44);

        out->pills[i] = pill;
        out->icons[i] = ic;
        out->labels[i] = lbl;
    }
}

void shelf_ui_bottom_nav_set_active(shelf_bottom_nav_t * nav, int index)
{
    if (!nav || index < 0 || index >= nav->count) return;
    nav->active = index;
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
    lv_obj_t * ta = lv_textarea_create(parent);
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
    lv_obj_set_pos(ta, SHELF_MARGIN_X, y);
    lv_obj_set_size(ta, SHELF_CONTENT_W, 52);
    lv_obj_clear_flag(ta, LV_OBJ_FLAG_GESTURE_BUBBLE);
    shelf_ime_attach(ta);

    shelf_ui_icon(parent, "search", SHELF_MARGIN_X + 16, y + 15, 22, SHELF_COL_ON_SURFACE_MUTED);

    /* Right-aligned 36x36 clear button with 44x44 hit pad (ext_click_area = 4) */
    lv_obj_t * clr = shelf_ui_box(parent, SHELF_MARGIN_X + SHELF_CONTENT_W - 44, y + 8, 36, 36);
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

static void index_bar_handle_point(shelf_index_bar_t * bar, bool force_cb)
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
        lv_label_set_text(bar->bubble_lbl, buf);
        int strip_y = lv_obj_get_y(bar->strip);
        int by = strip_y + rel_y - 32;
        if (by < strip_y) by = strip_y;
        if (by > strip_y + sh - 64) by = strip_y + sh - 64;
        lv_obj_set_pos(bar->bubble, SHELF_W - 36 - 76, by);
        lv_obj_remove_flag(bar->bubble, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(bar->bubble);
    }

    if (slot != bar->current_slot || force_cb) {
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
        if (bar->bubble) lv_obj_add_flag(bar->bubble, LV_OBJ_FLAG_HIDDEN);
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
    if (bar->strip) {
        if (visible) lv_obj_remove_flag(bar->strip, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(bar->strip, LV_OBJ_FLAG_HIDDEN);
    }
    if (!visible && bar->bubble) {
        lv_obj_add_flag(bar->bubble, LV_OBJ_FLAG_HIDDEN);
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

static void anim_exec_opa(void * var, int32_t v)
{
    lv_obj_set_style_opa((lv_obj_t *) var, (lv_opa_t) v, 0);
}

void shelf_anim_move_x(lv_obj_t * obj, int32_t to_x, uint32_t ms, lv_anim_completed_cb_t done)
{
    if (!obj) return;
    lv_anim_delete(obj, anim_exec_x);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_values(&a, lv_obj_get_x(obj), to_x);
    lv_anim_set_duration(&a, ms);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, anim_exec_x);
    if (done) lv_anim_set_completed_cb(&a, done);
    lv_anim_start(&a);
}

void shelf_anim_move_y(lv_obj_t * obj, int32_t to_y, uint32_t ms, lv_anim_completed_cb_t done)
{
    if (!obj) return;
    lv_anim_delete(obj, anim_exec_y);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_values(&a, lv_obj_get_y(obj), to_y);
    lv_anim_set_duration(&a, ms);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&a, anim_exec_y);
    if (done) lv_anim_set_completed_cb(&a, done);
    lv_anim_start(&a);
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
