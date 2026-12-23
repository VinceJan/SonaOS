/* src/shelf_light.h — Compatibility shim delegating to shelf_theme.h & shelf_ui_kit.h.
 * Existing apps continue to compile cleanly while Phase 1 migrates them to the
 * frozen Tactile Acoustic Material APIs in shelf_theme.h / shelf_ui_kit.h. */
#ifndef SHELF_LIGHT_H
#define SHELF_LIGHT_H

#include "shelf_theme.h"
#include "shelf_ui_kit.h"

#define LIGHT_INK       SHELF_COL_ON_SURFACE
#define LIGHT_MUTED     SHELF_COL_ON_SURFACE_VARIANT
#define LIGHT_SURFACE   SHELF_COL_SURFACE_CARD
#define LIGHT_FIELD     SHELF_COL_SURFACE_CONTAINER
#define LIGHT_SELECTED  SHELF_COL_PRIMARY_CONTAINER
#define LIGHT_PRIMARY   SHELF_COL_PRIMARY
#define LIGHT_ROSE      SHELF_COL_PRIMARY_CONTAINER
#define LIGHT_ERROR     SHELF_COL_ERROR

static inline void light_surface(lv_obj_t * obj, uint32_t color, int radius)
{
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, radius, 0);
}

static inline void light_page(lv_obj_t * parent)
{
    shelf_ui_apply_page(parent, false);
}

static inline lv_obj_t * light_title(lv_obj_t * parent, const char * text, int y)
{
    lv_obj_t * label = shelf_ui_label(parent, text, SHELF_FONT_DISPLAY, SHELF_COL_ON_SURFACE);
    lv_obj_set_pos(label, SHELF_MARGIN_X, y);
    return label;
}

static inline lv_obj_t * light_icon(lv_obj_t * parent, const char * name, int x, int y, int size)
{
    return shelf_ui_icon(parent, name, x, y, size, SHELF_COL_ON_SURFACE_VARIANT);
}

static inline void light_input(lv_obj_t * field, int radius)
{
    if (g_shelf_styles.initialized) {
        lv_obj_add_style(field, &g_shelf_styles.input_field, 0);
        lv_obj_add_style(field, &g_shelf_styles.input_focused, LV_STATE_FOCUSED);
    } else {
        light_surface(field, SHELF_COL_SURFACE_CONTAINER, radius);
        lv_obj_set_style_text_color(field, lv_color_hex(SHELF_COL_ON_SURFACE), 0);
        lv_obj_set_style_border_width(field, 1, 0);
        lv_obj_set_style_border_color(field, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);
    }
    lv_obj_set_style_radius(field, radius, 0);
    lv_obj_set_style_text_color(field, lv_color_hex(SHELF_COL_ON_SURFACE_MUTED),
                                LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_border_color(field, lv_color_hex(SHELF_COL_PRIMARY), LV_PART_CURSOR);
    lv_obj_clear_flag(field, LV_OBJ_FLAG_GESTURE_BUBBLE);
    shelf_ime_attach(field);
}

static inline lv_obj_t * light_search(lv_obj_t * parent, int y, const char * hint,
                                      int limit, lv_event_cb_t changed)
{
    return shelf_ui_search_bar(parent, y, hint, limit, changed);
}

#endif /* SHELF_LIGHT_H */
