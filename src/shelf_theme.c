#include "shelf_theme.h"

const shelf_palette_t g_shelf_palette_light = {
    .canvas               = SHELF_COL_CANVAS,
    .surface_card         = SHELF_COL_SURFACE_CARD,
    .surface_low          = SHELF_COL_SURFACE_LOW,
    .surface_container    = SHELF_COL_SURFACE_CONTAINER,
    .surface_high         = SHELF_COL_SURFACE_HIGH,
    .on_surface           = SHELF_COL_ON_SURFACE,
    .on_surface_variant   = SHELF_COL_ON_SURFACE_VARIANT,
    .on_surface_muted     = SHELF_COL_ON_SURFACE_MUTED,
    .outline              = SHELF_COL_OUTLINE,
    .outline_subtle       = SHELF_COL_OUTLINE_SUBTLE,
    .primary              = SHELF_COL_PRIMARY,
    .primary_container    = SHELF_COL_PRIMARY_CONTAINER,
    .on_primary           = SHELF_COL_ON_PRIMARY,
    .on_primary_container = SHELF_COL_ON_PRIMARY_CONTAINER,
    .secondary            = SHELF_COL_SECONDARY,
    .secondary_container  = SHELF_COL_SECONDARY_CONTAINER,
    .error                = SHELF_COL_ERROR,
};

const shelf_palette_t g_shelf_palette_dark = {
    .canvas               = SHELF_DARK_CANVAS,
    .surface_card         = SHELF_DARK_SURFACE_LOW,
    .surface_low          = SHELF_DARK_SURFACE_LOW,
    .surface_container    = SHELF_DARK_SURFACE,
    .surface_high         = SHELF_DARK_SURFACE_HIGH,
    .on_surface           = SHELF_DARK_ON_SURFACE,
    .on_surface_variant   = SHELF_DARK_ON_VARIANT,
    .on_surface_muted     = SHELF_DARK_ON_MUTED,
    .outline              = SHELF_DARK_OUTLINE,
    .outline_subtle       = SHELF_DARK_OUTLINE,
    .primary              = SHELF_DARK_PRIMARY,
    .primary_container    = SHELF_DARK_PRIMARY_CONTAINER,
    .on_primary           = SHELF_COL_ON_PRIMARY,
    .on_primary_container = SHELF_DARK_ON_SURFACE,
    .secondary            = SHELF_COL_SECONDARY,
    .secondary_container  = SHELF_DARK_SURFACE,
    .error                = SHELF_COL_ERROR,
};

shelf_styles_t g_shelf_styles;

static void init_surface_style(lv_style_t * st, uint32_t bg, lv_opa_t bg_opa,
                               int32_t radius, int32_t border_w, uint32_t border_col)
{
    lv_style_init(st);
    lv_style_set_bg_color(st, lv_color_hex(bg));
    lv_style_set_bg_opa(st, bg_opa);
    lv_style_set_bg_grad_dir(st, LV_GRAD_DIR_NONE);
    lv_style_set_radius(st, radius);
    lv_style_set_border_width(st, border_w);
    if (border_w > 0) {
        lv_style_set_border_color(st, lv_color_hex(border_col));
        lv_style_set_border_opa(st, LV_OPA_COVER);
    }
    lv_style_set_outline_width(st, 0);
    lv_style_set_shadow_width(st, 0);
    lv_style_set_pad_all(st, 0);
}

static void init_text_style(lv_style_t * st, lv_font_t * font, uint32_t col)
{
    lv_style_init(st);
    if (font) lv_style_set_text_font(st, font);
    lv_style_set_text_color(st, lv_color_hex(col));
}

void shelf_theme_init(void)
{
    if (g_shelf_styles.initialized) return;

    /* Allow LV_SYMBOL_* icons (e.g. lv_keyboard Backspace/Enter/Left/Right/OK)
     * to fall back cleanly to LVGL's built-in Montserrat/FontAwesome glyphs
     * when absent from ui.ttf, preventing tofu rectangles. */
    if (g_font_12 && !g_font_12->fallback) g_font_12->fallback = &lv_font_montserrat_14;
    if (g_font_14 && !g_font_14->fallback) g_font_14->fallback = &lv_font_montserrat_14;
    if (g_font_18 && !g_font_18->fallback) g_font_18->fallback = &lv_font_montserrat_14;
    if (g_font_24 && !g_font_24->fallback) g_font_24->fallback = &lv_font_montserrat_14;

    /* Pages & Containers */
    init_surface_style(&g_shelf_styles.page_light,
                       SHELF_COL_CANVAS, LV_OPA_COVER, 0, 0, 0);
    init_surface_style(&g_shelf_styles.page_dark,
                       SHELF_DARK_CANVAS, LV_OPA_COVER, 0, 0, 0);

    init_surface_style(&g_shelf_styles.card,
                       SHELF_COL_SURFACE_CARD, LV_OPA_COVER,
                       SHELF_RAD_XL, 1, SHELF_COL_OUTLINE_SUBTLE);
    init_surface_style(&g_shelf_styles.card_md,
                       SHELF_COL_SURFACE_CARD, LV_OPA_COVER,
                       SHELF_RAD_LG, 1, SHELF_COL_OUTLINE_SUBTLE);
    init_surface_style(&g_shelf_styles.card_sm,
                       SHELF_COL_SURFACE_CARD, LV_OPA_COVER,
                       SHELF_RAD_MD, 1, SHELF_COL_OUTLINE_SUBTLE);
    init_surface_style(&g_shelf_styles.card_dark,
                       SHELF_DARK_SURFACE_LOW, LV_OPA_COVER,
                       SHELF_RAD_XL, 1, SHELF_DARK_OUTLINE);

    init_surface_style(&g_shelf_styles.container_low,
                       SHELF_COL_SURFACE_LOW, LV_OPA_COVER,
                       SHELF_RAD_LG, 1, SHELF_COL_OUTLINE_SUBTLE);
    init_surface_style(&g_shelf_styles.container_tonal,
                       SHELF_COL_SURFACE_CONTAINER, LV_OPA_COVER,
                       SHELF_RAD_LG, 0, 0);
    init_surface_style(&g_shelf_styles.container_high,
                       SHELF_COL_SURFACE_HIGH, LV_OPA_COVER,
                       SHELF_RAD_LG, 0, 0);

    init_surface_style(&g_shelf_styles.pill,
                       SHELF_COL_SURFACE_LOW, LV_OPA_COVER,
                       SHELF_RAD_PILL, 0, 0);
    init_surface_style(&g_shelf_styles.pill_active,
                       SHELF_COL_PRIMARY_CONTAINER, LV_OPA_COVER,
                       SHELF_RAD_PILL, 0, 0);

    init_surface_style(&g_shelf_styles.scrim,
                       SHELF_COL_SCRIM, 145, 0, 0, 0);
    init_surface_style(&g_shelf_styles.divider_light,
                       SHELF_COL_OUTLINE_SUBTLE, LV_OPA_COVER, 0, 0, 0);
    init_surface_style(&g_shelf_styles.divider_dark,
                       SHELF_DARK_OUTLINE, LV_OPA_COVER, 0, 0, 0);

    /* Press States */
    lv_style_init(&g_shelf_styles.pressed_light);
    lv_style_set_bg_color(&g_shelf_styles.pressed_light, lv_color_hex(SHELF_COL_SURFACE_LOW));
    lv_style_set_bg_opa(&g_shelf_styles.pressed_light, LV_OPA_COVER);

    lv_style_init(&g_shelf_styles.pressed_tonal);
    lv_style_set_bg_color(&g_shelf_styles.pressed_tonal, lv_color_hex(SHELF_COL_SURFACE_HIGH));
    lv_style_set_bg_opa(&g_shelf_styles.pressed_tonal, LV_OPA_COVER);

    lv_style_init(&g_shelf_styles.pressed_primary);
    lv_style_set_bg_color(&g_shelf_styles.pressed_primary, lv_color_hex(SHELF_COL_PRIMARY_PRESSED));
    lv_style_set_bg_opa(&g_shelf_styles.pressed_primary, LV_OPA_COVER);

    lv_style_init(&g_shelf_styles.pressed_dark);
    lv_style_set_bg_color(&g_shelf_styles.pressed_dark, lv_color_hex(SHELF_DARK_SURFACE_HIGH));
    lv_style_set_bg_opa(&g_shelf_styles.pressed_dark, LV_OPA_COVER);

    /* Buttons */
    init_surface_style(&g_shelf_styles.btn_filled,
                       SHELF_COL_PRIMARY, LV_OPA_COVER, SHELF_RAD_PILL, 0, 0);
    init_surface_style(&g_shelf_styles.btn_tonal,
                       SHELF_COL_PRIMARY_CONTAINER, LV_OPA_COVER, SHELF_RAD_PILL, 0, 0);
    init_surface_style(&g_shelf_styles.btn_secondary,
                       SHELF_COL_SURFACE_CONTAINER, LV_OPA_COVER, SHELF_RAD_PILL, 0, 0);
    init_surface_style(&g_shelf_styles.btn_outlined,
                       SHELF_COL_SURFACE_CARD, LV_OPA_COVER, SHELF_RAD_PILL, 1, SHELF_COL_OUTLINE);
    init_surface_style(&g_shelf_styles.btn_destructive,
                       SHELF_COL_ERROR, LV_OPA_COVER, SHELF_RAD_PILL, 0, 0);
    init_surface_style(&g_shelf_styles.btn_icon_circle,
                       SHELF_COL_SURFACE_CARD, LV_OPA_COVER,
                       SHELF_RAD_XL, 1, SHELF_COL_OUTLINE_SUBTLE);
    init_surface_style(&g_shelf_styles.btn_icon_tonal,
                       SHELF_COL_SURFACE_LOW, LV_OPA_COVER, SHELF_RAD_XL, 0, 0);
    init_surface_style(&g_shelf_styles.btn_icon_dark,
                       SHELF_DARK_SURFACE, LV_OPA_COVER,
                       SHELF_RAD_XL, 1, SHELF_DARK_OUTLINE);

    /* Typography */
    init_text_style(&g_shelf_styles.txt_display,      SHELF_FONT_DISPLAY,  SHELF_COL_ON_SURFACE);
    init_text_style(&g_shelf_styles.txt_title_lg,     SHELF_FONT_TITLE_LG, SHELF_COL_ON_SURFACE);
    init_text_style(&g_shelf_styles.txt_title_md,     SHELF_FONT_TITLE_MD, SHELF_COL_ON_SURFACE);
    init_text_style(&g_shelf_styles.txt_body_lg,      SHELF_FONT_BODY_LG,  SHELF_COL_ON_SURFACE);
    init_text_style(&g_shelf_styles.txt_body,         SHELF_FONT_BODY,     SHELF_COL_ON_SURFACE);
    init_text_style(&g_shelf_styles.txt_variant,      SHELF_FONT_BODY,     SHELF_COL_ON_SURFACE_VARIANT);
    init_text_style(&g_shelf_styles.txt_caption,      SHELF_FONT_CAPTION,  SHELF_COL_ON_SURFACE_MUTED);
    init_text_style(&g_shelf_styles.txt_dark_primary, SHELF_FONT_BODY_LG,  SHELF_DARK_ON_SURFACE);
    init_text_style(&g_shelf_styles.txt_dark_muted,   SHELF_FONT_BODY,     SHELF_DARK_ON_VARIANT);

    /* Inputs & Chips */
    init_surface_style(&g_shelf_styles.input_field,
                       SHELF_COL_SURFACE_CONTAINER, LV_OPA_COVER,
                       SHELF_RAD_XL, 1, SHELF_COL_OUTLINE_SUBTLE);
    lv_style_set_text_color(&g_shelf_styles.input_field, lv_color_hex(SHELF_COL_ON_SURFACE));

    lv_style_init(&g_shelf_styles.input_focused);
    lv_style_set_border_width(&g_shelf_styles.input_focused, 2);
    lv_style_set_border_color(&g_shelf_styles.input_focused, lv_color_hex(SHELF_COL_PRIMARY));
    lv_style_set_border_opa(&g_shelf_styles.input_focused, LV_OPA_COVER);

    init_surface_style(&g_shelf_styles.chip_idle,
                       SHELF_COL_SURFACE_LOW, LV_OPA_COVER,
                       14, 1, SHELF_COL_OUTLINE_SUBTLE);
    init_surface_style(&g_shelf_styles.chip_selected,
                       SHELF_COL_PRIMARY_CONTAINER, LV_OPA_COVER,
                       14, 1, SHELF_COL_PRIMARY);

    g_shelf_styles.initialized = true;
}

uint32_t shelf_color_mix_hex(uint32_t fg, uint32_t bg, uint8_t fg_pct)
{
    if (fg_pct >= 100) return fg & 0xFFFFFFu;
    if (fg_pct == 0) return bg & 0xFFFFFFu;
    uint32_t inv = 100u - fg_pct;
    uint32_t r = (((fg >> 16) & 0xFFu) * fg_pct + ((bg >> 16) & 0xFFu) * inv + 50u) / 100u;
    uint32_t g = (((fg >> 8)  & 0xFFu) * fg_pct + ((bg >> 8)  & 0xFFu) * inv + 50u) / 100u;
    uint32_t b = ((fg         & 0xFFu) * fg_pct + (bg         & 0xFFu) * inv + 50u) / 100u;
    if (r > 255u) r = 255u;
    if (g > 255u) g = 255u;
    if (b > 255u) b = 255u;
    return (r << 16) | (g << 8) | b;
}
