/* src/shelf_theme.h — Tactile Acoustic Material Design System (FROZEN PHASE 0 CONTRACT) */
#ifndef SHELF_THEME_H
#define SHELF_THEME_H

#include "shelf.h"

/* ---------------- 1. Light Studio Palette ("Acoustic Daylight Studio") ---------------- */
#define SHELF_COL_CANVAS                0xF8F7F4  /* Warm Alabaster page canvas */
#define SHELF_COL_WALLPAPER_BASE        0xEFECE6  /* Home launcher warm stone */
#define SHELF_COL_WALLPAPER_RING        0xE4DFD6  /* Architectural acoustic ring */
#define SHELF_COL_SURFACE_CARD          0xFFFFFF  /* Elevated porcelain cards, dock, keycaps */
#define SHELF_COL_SURFACE_LOW           0xF2F0EC  /* Segmented wells, inset icon circles */
#define SHELF_COL_SURFACE_CONTAINER     0xEAE7E1  /* Search bar, modal Cancel btn, IME deck */
#define SHELF_COL_SURFACE_HIGH          0xDFDBD3  /* Pressed containers, slider/switch tracks */
#define SHELF_COL_SCRIM                 0x141312  /* Modal backdrop (opa 145) */

#define SHELF_COL_ON_SURFACE            0x181715  /* Warm Obsidian primary ink */
#define SHELF_COL_ON_SURFACE_VARIANT    0x57534E  /* Warm Slate secondary ink & icons */
#define SHELF_COL_ON_SURFACE_MUTED      0x87827A  /* Placeholders, timestamps, captions */
#define SHELF_COL_OUTLINE               0xCBC6BC  /* Focus rings, outlined borders, switch off */
#define SHELF_COL_OUTLINE_SUBTLE        0xE5E1D9  /* 1px crisp card hairlines & dividers */

#define SHELF_COL_PRIMARY               0xC84B31  /* Acoustic Terracotta */
#define SHELF_COL_PRIMARY_PRESSED       0xA83B24
#define SHELF_COL_ON_PRIMARY            0xFFFFFF
#define SHELF_COL_PRIMARY_CONTAINER     0xFCEAE5  /* Active nav pill, selected track, tonal CTA */
#define SHELF_COL_ON_PRIMARY_CONTAINER  0x6E2112

#define SHELF_COL_SECONDARY             0x2A7B6F  /* Acoustic Teal (WiFi/BT/DAC/Calc ops) */
#define SHELF_COL_ON_SECONDARY          0xFFFFFF
#define SHELF_COL_SECONDARY_CONTAINER   0xE2F2EF
#define SHELF_COL_ON_SECONDARY_CONT     0x13443D

#define SHELF_COL_INK_PILL              0x1E1D1B  /* High-contrast active tab / toast / dark CTA */
#define SHELF_COL_ON_INK_PILL           0xF8F7F4

#define SHELF_COL_SUCCESS               0x237A57
#define SHELF_COL_SUCCESS_CONTAINER     0xE2F3EC
#define SHELF_COL_WARNING               0xB96B12
#define SHELF_COL_WARNING_CONTAINER     0xFDF0DF
#define SHELF_COL_ERROR                 0xC62828
#define SHELF_COL_ERROR_CONTAINER       0xFDE8E8
#define SHELF_COL_ON_ERROR_CONTAINER    0x7A1616

/* Editorial Category Tonal Pairs (Settings badges & File-type badges) */
#define SHELF_COL_CAT_AUDIO_FG          0xC84B31
#define SHELF_COL_CAT_AUDIO_BG          0xFCEAE5
#define SHELF_COL_CAT_MUSIC_FG          0xC23B58
#define SHELF_COL_CAT_MUSIC_BG          0xFCE7EC
#define SHELF_COL_CAT_CONNECT_FG        0x2A7B6F
#define SHELF_COL_CAT_CONNECT_BG        0xE2F2EF
#define SHELF_COL_CAT_SYSTEM_FG         0x4A5568
#define SHELF_COL_CAT_SYSTEM_BG         0xEAEFF5
#define SHELF_COL_CAT_FILES_FG          0xB47418
#define SHELF_COL_CAT_FILES_BG          0xFAF0DE
#define SHELF_COL_CAT_MEDIA_FG          0xB8522E
#define SHELF_COL_CAT_MEDIA_BG          0xFAEBE5

/* Pre-mixed opaque selection row tints (LV_OPA_COVER avoids LVGL RGB565 corner-clip seams) */
#define SHELF_COL_ROW_SEL_WARM          0xFDF2EE  /* Subtle Terracotta tint on Porcelain */
#define SHELF_COL_ROW_SEL_TEAL          0xECF6F4  /* Subtle Acoustic Teal tint on Porcelain */
#define SHELF_COL_ROW_SEL_STONE         0xF1EFEA  /* Subtle Warm Stone tint on Porcelain */

/* ---------------- 2. Warm Obsidian Immersion Palette ---------------- */
#define SHELF_DARK_CANVAS               0x141312  /* Solid Warm Obsidian (zero banding) */
#define SHELF_DARK_SURFACE_LOW          0x1D1B19  /* Dark cards, lyrics panel, EXIF sheet */
#define SHELF_DARK_SURFACE              0x272522  /* Dark buttons, transport controls */
#define SHELF_DARK_SURFACE_HIGH         0x35322E  /* Pressed dark buttons, slider track */
#define SHELF_DARK_ON_SURFACE           0xF5F3EF  /* Warm Ivory text */
#define SHELF_DARK_ON_VARIANT           0xABA59C  /* Secondary dark metadata */
#define SHELF_DARK_ON_MUTED             0x736E67  /* Inactive lyrics, hints */
#define SHELF_DARK_OUTLINE              0x3A3632  /* 1px crisp dark hairline */
#define SHELF_DARK_PRIMARY              0xE86348  /* Luminous Terracotta on dark */
#define SHELF_DARK_PRIMARY_CONTAINER    0x3D231C

/* Structured palette descriptors for Light & Dark modes */
typedef struct {
    uint32_t canvas;
    uint32_t surface_card;
    uint32_t surface_low;
    uint32_t surface_container;
    uint32_t surface_high;
    uint32_t on_surface;
    uint32_t on_surface_variant;
    uint32_t on_surface_muted;
    uint32_t outline;
    uint32_t outline_subtle;
    uint32_t primary;
    uint32_t primary_container;
    uint32_t on_primary;
    uint32_t on_primary_container;
    uint32_t secondary;
    uint32_t secondary_container;
    uint32_t error;
} shelf_palette_t;

extern const shelf_palette_t g_shelf_palette_light;
extern const shelf_palette_t g_shelf_palette_dark;

/* ---------------- 3. Typography Helpers ---------------- */
#define SHELF_FONT_HERO     (g_font_72 ? g_font_72 : g_font_48)
#define SHELF_FONT_DISPLAY  (g_font_48 ? g_font_48 : (g_font_40 ? g_font_40 : g_font_30))
#define SHELF_FONT_METRIC   (g_font_40 ? g_font_40 : g_font_30)
#define SHELF_FONT_TITLE_LG (g_font_30 ? g_font_30 : g_font_24)
#define SHELF_FONT_TITLE_MD (g_font_24 ? g_font_24 : g_font_18)
#define SHELF_FONT_BODY_LG  (g_font_18 ? g_font_18 : g_font_14)
#define SHELF_FONT_BODY     (g_font_14 ? g_font_14 : g_font_12)
#define SHELF_FONT_CAPTION  (g_font_12 ? g_font_12 : g_font_14)

/* ---------------- 4. Spacing, Viewport & Radii ---------------- */
#define SHELF_SPACE_XXS         4
#define SHELF_SPACE_XS          8
#define SHELF_SPACE_SM          12
#define SHELF_SPACE_MD          16
#define SHELF_SPACE_LG          20
#define SHELF_SPACE_XL          24
#define SHELF_SPACE_XXL         32

#define SHELF_MARGIN_X          20
#define SHELF_CONTENT_W         440
#define SHELF_STATUS_BAR_H      44
#define SHELF_HOME_SAFE_Y       754   /* Max bottom Y for interactive app content */
#define SHELF_HOME_HIT_Y        756   /* Home indicator hit strip: 756..800 */
#define SHELF_SAFE_BOTTOM       SHELF_HOME_HIT_Y
#define SHELF_HOME_PILL_Y       784   /* Visual indicator: 120x5 centered */
#define SHELF_TOUCH_MIN         48    /* Standard touch target (floor 44px) */

#define SHELF_HDR_LARGE_TITLE_Y 52    /* Root page 48px display title Y */
#define SHELF_HDR_SUB_Y         36    /* Subpage 48x48 back button Y */
#define SHELF_HDR_SUB_CONTENT_Y 116   /* Subpage content top Y (124 w/ subtitle) */

#define SHELF_RAD_XS            8
#define SHELF_RAD_SM            12
#define SHELF_RAD_MD            16
#define SHELF_RAD_LG            20
#define SHELF_RAD_XL            24
#define SHELF_RAD_XXL           28
#define SHELF_RAD_PILL          9999

/* ---------------- 5. Shared Static Style Sheets (64MB RAM Optimization) ---------------- */
typedef struct {
    bool initialized;

    /* Pages & Containers */
    lv_style_t page_light;          /* bg CANVAS, opa COVER, r=0, pad=0, border=0 */
    lv_style_t page_dark;           /* bg DARK_CANVAS, opa COVER */
    lv_style_t card;                /* bg SURFACE_CARD, r=24, 1px OUTLINE_SUBTLE */
    lv_style_t card_md;             /* bg SURFACE_CARD, r=20, 1px OUTLINE_SUBTLE */
    lv_style_t card_sm;             /* bg SURFACE_CARD, r=16, 1px OUTLINE_SUBTLE */
    lv_style_t card_dark;           /* bg DARK_SURFACE_LOW, r=24, 1px DARK_OUTLINE */
    lv_style_t container_low;       /* bg SURFACE_LOW, r=20, 1px OUTLINE_SUBTLE */
    lv_style_t container_tonal;     /* bg SURFACE_CONTAINER, r=20 */
    lv_style_t container_high;      /* bg SURFACE_HIGH, r=20 */
    lv_style_t pill;                /* bg SURFACE_LOW, r=PILL */
    lv_style_t pill_active;         /* bg PRIMARY_CONTAINER, r=PILL */
    lv_style_t scrim;               /* bg SCRIM, opa 145 */
    lv_style_t divider_light;       /* bg OUTLINE_SUBTLE, opa COVER */
    lv_style_t divider_dark;        /* bg DARK_OUTLINE, opa COVER */

    /* Press States (add with LV_STATE_PRESSED) */
    lv_style_t pressed_light;       /* bg SURFACE_LOW (#F2F0EC) */
    lv_style_t pressed_tonal;       /* bg SURFACE_HIGH (#DFDBD3) */
    lv_style_t pressed_primary;     /* bg PRIMARY_PRESSED (#A83B24) */
    lv_style_t pressed_dark;        /* bg DARK_SURFACE_HIGH (#35322E) */

    /* Buttons */
    lv_style_t btn_filled;          /* PRIMARY, r=PILL */
    lv_style_t btn_tonal;           /* PRIMARY_CONTAINER, r=PILL */
    lv_style_t btn_secondary;       /* SURFACE_CONTAINER, r=PILL */
    lv_style_t btn_outlined;        /* SURFACE_CARD, 1px OUTLINE, r=PILL */
    lv_style_t btn_destructive;     /* ERROR, r=PILL */
    lv_style_t btn_icon_circle;     /* SURFACE_CARD, 1px OUTLINE_SUBTLE, r=24 */
    lv_style_t btn_icon_tonal;      /* SURFACE_LOW, r=24 */
    lv_style_t btn_icon_dark;       /* DARK_SURFACE, 1px DARK_OUTLINE, r=24 */

    /* Typography */
    lv_style_t txt_display;         /* 48px ON_SURFACE */
    lv_style_t txt_title_lg;        /* 30px ON_SURFACE */
    lv_style_t txt_title_md;        /* 24px ON_SURFACE */
    lv_style_t txt_body_lg;         /* 18px ON_SURFACE */
    lv_style_t txt_body;            /* 14px ON_SURFACE */
    lv_style_t txt_variant;         /* 14px ON_SURFACE_VARIANT */
    lv_style_t txt_caption;         /* 12px ON_SURFACE_MUTED */
    lv_style_t txt_dark_primary;    /* 18px DARK_ON_SURFACE */
    lv_style_t txt_dark_muted;      /* 14px DARK_ON_VARIANT */

    /* Inputs & Chips */
    lv_style_t input_field;         /* SURFACE_CONTAINER, r=24, 1px OUTLINE_SUBTLE */
    lv_style_t input_focused;       /* 2px OUTLINE -> PRIMARY */
    lv_style_t chip_idle;           /* SURFACE_LOW, r=14, 1px OUTLINE_SUBTLE */
    lv_style_t chip_selected;       /* PRIMARY_CONTAINER, r=14, 1px PRIMARY */
} shelf_styles_t;

extern shelf_styles_t g_shelf_styles;

/* Call ONCE in shelf_ui_init() right after fonts are loaded! */
void shelf_theme_init(void);
uint32_t shelf_color_mix_hex(uint32_t fg, uint32_t bg, uint8_t fg_pct);

#endif /* SHELF_THEME_H */
