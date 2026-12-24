/* src/shelf_theme.h — Runtime-Switchable Tactile Acoustic Theme Engine (SonaOS v3) */
#ifndef SHELF_THEME_H
#define SHELF_THEME_H

#include "shelf.h"

/* ---------------- 1. Compile-Time Default Light & Dark Constants ---------------- */
/* Used in preset tables and static fallback initialization. UI code should use
 * the dynamic SHELF_COL_* tokens below so all widgets adapt at runtime. */
#define SHELF_LIGHT_CANVAS                0xF8F7F4  /* Warm Alabaster page canvas */
#define SHELF_LIGHT_WALLPAPER_BASE        0xEFECE6  /* Home launcher warm stone */
#define SHELF_LIGHT_WALLPAPER_RING        0xE4DFD6  /* Architectural acoustic ring */
#define SHELF_LIGHT_SURFACE_CARD          0xFFFFFF  /* Elevated porcelain cards, dock, keycaps */
#define SHELF_LIGHT_SURFACE_LOW           0xF2F0EC  /* Segmented wells, inset icon circles */
#define SHELF_LIGHT_SURFACE_CONTAINER     0xEAE7E1  /* Search bar, modal Cancel btn, IME deck */
#define SHELF_LIGHT_SURFACE_HIGH          0xDFDBD3  /* Pressed containers, slider/switch tracks */
#define SHELF_LIGHT_SCRIM                 0x141312  /* Modal backdrop (opa 145) */

#define SHELF_LIGHT_ON_SURFACE            0x181715  /* Warm Obsidian primary ink */
#define SHELF_LIGHT_ON_SURFACE_VARIANT    0x57534E  /* Warm Slate secondary ink & icons */
#define SHELF_LIGHT_ON_SURFACE_MUTED      0x87827A  /* Placeholders, timestamps, captions */
#define SHELF_LIGHT_OUTLINE               0xCBC6BC  /* Focus rings, outlined borders, switch off */
#define SHELF_LIGHT_OUTLINE_SUBTLE        0xE5E1D9  /* 1px crisp card hairlines & dividers */

#define SHELF_LIGHT_PRIMARY               0xC84B31  /* Acoustic Terracotta */
#define SHELF_LIGHT_PRIMARY_PRESSED       0xA83B24
#define SHELF_LIGHT_ON_PRIMARY            0xFFFFFF
#define SHELF_LIGHT_PRIMARY_CONTAINER     0xFCEAE5  /* Active nav pill, selected track, tonal CTA */
#define SHELF_LIGHT_ON_PRIMARY_CONTAINER  0x6E2112

#define SHELF_LIGHT_SECONDARY             0x2A7B6F  /* Acoustic Teal (WiFi/BT/DAC/Calc ops) */
#define SHELF_LIGHT_ON_SECONDARY          0xFFFFFF
#define SHELF_LIGHT_SECONDARY_CONTAINER   0xE2F2EF
#define SHELF_LIGHT_ON_SECONDARY_CONT     0x13443D

#define SHELF_LIGHT_INK_PILL              0x1E1D1B  /* High-contrast active tab / toast / dark CTA */
#define SHELF_LIGHT_ON_INK_PILL           0xF8F7F4

#define SHELF_LIGHT_SUCCESS               0x237A57
#define SHELF_LIGHT_SUCCESS_CONTAINER     0xE2F3EC
#define SHELF_LIGHT_WARNING               0xB96B12
#define SHELF_LIGHT_WARNING_CONTAINER     0xFDF0DF
#define SHELF_LIGHT_ERROR                 0xC62828
#define SHELF_LIGHT_ERROR_CONTAINER       0xFDE8E8
#define SHELF_LIGHT_ON_ERROR_CONTAINER    0x7A1616

/* Warm Obsidian Immersion Palette (always-dark views: WPS, Lockscreen, Gallery Viewer) */
#define SHELF_DARK_CANVAS                 0x141312  /* Solid Warm Obsidian (zero banding) */
#define SHELF_DARK_SURFACE_LOW            0x1D1B19  /* Dark cards, lyrics panel, EXIF sheet */
#define SHELF_DARK_SURFACE                0x272522  /* Dark buttons, transport controls */
#define SHELF_DARK_SURFACE_HIGH           0x35322E  /* Pressed dark buttons, slider track */
#define SHELF_DARK_ON_SURFACE             0xF5F3EF  /* Warm Ivory text */
#define SHELF_DARK_ON_VARIANT             0xABA59C  /* Secondary dark metadata */
#define SHELF_DARK_ON_MUTED               0x736E67  /* Inactive lyrics, hints */
#define SHELF_DARK_OUTLINE                0x3A3632  /* 1px crisp dark hairline */
#define SHELF_DARK_PRIMARY                0xE86348  /* Luminous Terracotta on dark */
#define SHELF_DARK_PRIMARY_CONTAINER      0x3D231C

/* ---------------- 2. Expanded Runtime Palette & Preset Descriptors ---------------- */
typedef struct {
    /* Surfaces */
    uint32_t canvas;
    uint32_t wallpaper_base;
    uint32_t wallpaper_ring;
    uint32_t surface_card;
    uint32_t surface_low;
    uint32_t surface_container;
    uint32_t surface_high;
    uint32_t scrim;

    /* Ink & Lines */
    uint32_t on_surface;
    uint32_t on_surface_variant;
    uint32_t on_surface_muted;
    uint32_t outline;
    uint32_t outline_subtle;
    uint32_t ink_pill;
    uint32_t on_ink_pill;

    /* Accents */
    uint32_t primary;
    uint32_t primary_pressed;
    uint32_t on_primary;
    uint32_t primary_container;
    uint32_t on_primary_container;
    uint32_t secondary;
    uint32_t on_secondary;
    uint32_t secondary_container;
    uint32_t on_secondary_container;

    /* Semantic */
    uint32_t success;
    uint32_t success_container;
    uint32_t warning;
    uint32_t warning_container;
    uint32_t error;
    uint32_t error_container;
    uint32_t on_error_container;

    /* Pre-mixed opaque selection row tints (LV_OPA_COVER avoids RGB565 corner seams) */
    uint32_t row_sel_warm;
    uint32_t row_sel_teal;
    uint32_t row_sel_stone;

    /* Editorial Category Tonal Pairs (Settings badges & File-type badges) */
    uint32_t cat_audio_fg;
    uint32_t cat_audio_bg;
    uint32_t cat_music_fg;
    uint32_t cat_music_bg;
    uint32_t cat_connect_fg;
    uint32_t cat_connect_bg;
    uint32_t cat_system_fg;
    uint32_t cat_system_bg;
    uint32_t cat_files_fg;
    uint32_t cat_files_bg;
    uint32_t cat_media_fg;
    uint32_t cat_media_bg;

    /* Chrome & Adaptive Blur */
    uint32_t glass_bg;
    uint32_t glass_border;
    uint32_t cell_pressed;
    uint32_t home_indicator;
    uint32_t blur_tint_rgb;
    uint8_t  blur_tint_pct;
    uint8_t  blur_darken_pct;
    bool     is_dark;
} shelf_palette_t;

typedef enum {
    SHELF_THEME_PRESET_DAYLIGHT = 0, /* 声学暖白 */
    SHELF_THEME_PRESET_OBSIDIAN,     /* 暗夜黑曜 */
    SHELF_THEME_PRESET_STUDIO,       /* 墨玉青黛 */
    SHELF_THEME_PRESET_PAPER,        /* 羊皮纸 */
    SHELF_THEME_PRESET_COUNT
} shelf_theme_preset_t;

typedef enum {
    SHELF_THEME_ACCENT_TERRACOTTA = 0, /* 陶土红 */
    SHELF_THEME_ACCENT_TEAL,           /* 青黛绿 */
    SHELF_THEME_ACCENT_AMBER,          /* 琥珀金 */
    SHELF_THEME_ACCENT_INDIGO,         /* 黛青蓝 */
    SHELF_THEME_ACCENT_SAGE,           /* 鼠尾草 */
    SHELF_THEME_ACCENT_COUNT
} shelf_theme_accent_t;

extern const shelf_palette_t g_shelf_palette_light;
extern const shelf_palette_t g_shelf_palette_dark;

/* ---------------- 3. Runtime Theme Engine Public API ---------------- */
/* Call ONCE in shelf_ui_init() right after fonts are loaded! */
void                    shelf_theme_init(void);
const shelf_palette_t * shelf_theme_active(void);
bool                    shelf_theme_is_dark(void);
uint32_t                shelf_theme_generation(void);

int          shelf_theme_preset_count(void);
const char * shelf_theme_preset_name(int preset_id);
const char * shelf_theme_preset_title(int preset_id);
int          shelf_theme_preset_get(void);
void         shelf_theme_preset_set(int preset_id);
void         shelf_theme_preset_preview_colors(int preset_id, uint32_t * canvas,
                                               uint32_t * card, uint32_t * ink, bool * is_dark);

int          shelf_theme_accent_count(void);
const char * shelf_theme_accent_name(int accent_id);
const char * shelf_theme_accent_title(int accent_id);
int          shelf_theme_accent_get(void);
void         shelf_theme_accent_set(int accent_id);
uint32_t     shelf_theme_accent_color(int accent_id, bool dark);

bool         shelf_theme_has_custom_overrides(void);
void         shelf_theme_reset_custom(void);
bool         shelf_theme_reload(void);
void         shelf_theme_apply(void);

/* Hook for shelf_services to broadcast live theme changes without circular headers. */
void         shelf_theme_set_change_notifier(void (*fn)(void));

uint32_t     shelf_color_mix_hex(uint32_t fg, uint32_t bg, uint8_t fg_pct);

/* Convenience aliases matching #94 blueprint naming */
static inline void shelf_theme_set_preset(int preset_id) { shelf_theme_preset_set(preset_id); }
static inline void shelf_theme_set_accent(int accent_id) { shelf_theme_accent_set(accent_id); }
static inline bool shelf_theme_reload_cfg(void)          { return shelf_theme_reload(); }
static inline void shelf_theme_clear_overrides(void)     { shelf_theme_reset_custom(); }
static inline bool shelf_theme_has_overrides(void)       { return shelf_theme_has_custom_overrides(); }

/* ---------------- 4. Dynamic Runtime Color Tokens (Zero-Heap Rebound) ---------------- */
#define SHELF_COL_CANVAS                (shelf_theme_active()->canvas)
#define SHELF_COL_WALLPAPER_BASE        (shelf_theme_active()->wallpaper_base)
#define SHELF_COL_WALLPAPER_RING        (shelf_theme_active()->wallpaper_ring)
#define SHELF_COL_SURFACE_CARD          (shelf_theme_active()->surface_card)
#define SHELF_COL_SURFACE_LOW           (shelf_theme_active()->surface_low)
#define SHELF_COL_SURFACE_CONTAINER     (shelf_theme_active()->surface_container)
#define SHELF_COL_SURFACE_HIGH          (shelf_theme_active()->surface_high)
#define SHELF_COL_SCRIM                 (shelf_theme_active()->scrim)

#define SHELF_COL_ON_SURFACE            (shelf_theme_active()->on_surface)
#define SHELF_COL_ON_SURFACE_VARIANT    (shelf_theme_active()->on_surface_variant)
#define SHELF_COL_ON_SURFACE_MUTED      (shelf_theme_active()->on_surface_muted)
#define SHELF_COL_OUTLINE               (shelf_theme_active()->outline)
#define SHELF_COL_OUTLINE_SUBTLE        (shelf_theme_active()->outline_subtle)

#define SHELF_COL_PRIMARY               (shelf_theme_active()->primary)
#define SHELF_COL_PRIMARY_PRESSED       (shelf_theme_active()->primary_pressed)
#define SHELF_COL_ON_PRIMARY            (shelf_theme_active()->on_primary)
#define SHELF_COL_PRIMARY_CONTAINER     (shelf_theme_active()->primary_container)
#define SHELF_COL_ON_PRIMARY_CONTAINER  (shelf_theme_active()->on_primary_container)

#define SHELF_COL_SECONDARY             (shelf_theme_active()->secondary)
#define SHELF_COL_ON_SECONDARY          (shelf_theme_active()->on_secondary)
#define SHELF_COL_SECONDARY_CONTAINER   (shelf_theme_active()->secondary_container)
#define SHELF_COL_ON_SECONDARY_CONT     (shelf_theme_active()->on_secondary_container)

#define SHELF_COL_INK_PILL              (shelf_theme_active()->ink_pill)
#define SHELF_COL_ON_INK_PILL           (shelf_theme_active()->on_ink_pill)

#define SHELF_COL_SUCCESS               (shelf_theme_active()->success)
#define SHELF_COL_SUCCESS_CONTAINER     (shelf_theme_active()->success_container)
#define SHELF_COL_WARNING               (shelf_theme_active()->warning)
#define SHELF_COL_WARNING_CONTAINER     (shelf_theme_active()->warning_container)
#define SHELF_COL_ERROR                 (shelf_theme_active()->error)
#define SHELF_COL_ERROR_CONTAINER       (shelf_theme_active()->error_container)
#define SHELF_COL_ON_ERROR_CONTAINER    (shelf_theme_active()->on_error_container)

#define SHELF_COL_CAT_AUDIO_FG          (shelf_theme_active()->cat_audio_fg)
#define SHELF_COL_CAT_AUDIO_BG          (shelf_theme_active()->cat_audio_bg)
#define SHELF_COL_CAT_MUSIC_FG          (shelf_theme_active()->cat_music_fg)
#define SHELF_COL_CAT_MUSIC_BG          (shelf_theme_active()->cat_music_bg)
#define SHELF_COL_CAT_CONNECT_FG        (shelf_theme_active()->cat_connect_fg)
#define SHELF_COL_CAT_CONNECT_BG        (shelf_theme_active()->cat_connect_bg)
#define SHELF_COL_CAT_SYSTEM_FG         (shelf_theme_active()->cat_system_fg)
#define SHELF_COL_CAT_SYSTEM_BG         (shelf_theme_active()->cat_system_bg)
#define SHELF_COL_CAT_FILES_FG          (shelf_theme_active()->cat_files_fg)
#define SHELF_COL_CAT_FILES_BG          (shelf_theme_active()->cat_files_bg)
#define SHELF_COL_CAT_MEDIA_FG          (shelf_theme_active()->cat_media_fg)
#define SHELF_COL_CAT_MEDIA_BG          (shelf_theme_active()->cat_media_bg)

#define SHELF_COL_ROW_SEL_WARM          (shelf_theme_active()->row_sel_warm)
#define SHELF_COL_ROW_SEL_TEAL          (shelf_theme_active()->row_sel_teal)
#define SHELF_COL_ROW_SEL_STONE         (shelf_theme_active()->row_sel_stone)

#define SHELF_COL_GLASS_BG              (shelf_theme_active()->glass_bg)
#define SHELF_COL_GLASS_BORDER          (shelf_theme_active()->glass_border)
#define SHELF_COL_CELL_PRESSED          (shelf_theme_active()->cell_pressed)
#define SHELF_COL_HOME_INDICATOR        (shelf_theme_active()->home_indicator)
#define SHELF_COL_BLUR_TINT             (shelf_theme_active()->blur_tint_rgb)

/* ---------------- 5. Typography Helpers ---------------- */
#define SHELF_FONT_HERO     (g_font_72 ? g_font_72 : g_font_48)
#define SHELF_FONT_DISPLAY  (g_font_48 ? g_font_48 : (g_font_40 ? g_font_40 : g_font_30))
#define SHELF_FONT_METRIC   (g_font_40 ? g_font_40 : g_font_30)
#define SHELF_FONT_TITLE_LG (g_font_30 ? g_font_30 : g_font_24)
#define SHELF_FONT_TITLE_MD (g_font_24 ? g_font_24 : g_font_18)
#define SHELF_FONT_BODY_LG  (g_font_18 ? g_font_18 : g_font_14)
#define SHELF_FONT_BODY     (g_font_14 ? g_font_14 : g_font_12)
#define SHELF_FONT_CAPTION  (g_font_12 ? g_font_12 : g_font_14)

/* ---------------- 6. Spacing, Viewport & Radii ---------------- */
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

/* ---------------- 7. Shared Static Style Sheets (64MB RAM Optimization) ---------------- */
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
    lv_style_t pressed_light;       /* bg SURFACE_LOW */
    lv_style_t pressed_tonal;       /* bg SURFACE_HIGH */
    lv_style_t pressed_primary;     /* bg PRIMARY_PRESSED */
    lv_style_t pressed_dark;        /* bg DARK_SURFACE_HIGH */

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

    /* Motion & Frosted Peek Surfaces (SonaOS v3, 0 per-widget allocs) */
    lv_style_t glass_light;         /* Theme-adaptive frosted peek surface */
    lv_style_t glass_dark;          /* Always-dark obsidian frosted peek surface */
    lv_style_t pinned_bar_light;    /* Theme-adaptive elevated pinned bar rim */
    lv_style_t press_nudge;         /* translate_y = +2px physical depression */
    lv_style_t press_ring;          /* 2px PRIMARY_CONTAINER outline ring (pad=1) */
} shelf_styles_t;

extern shelf_styles_t g_shelf_styles;

#endif /* SHELF_THEME_H */
