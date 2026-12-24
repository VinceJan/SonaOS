#include "shelf_theme.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* ---------------- Static Reference Palettes (Backwards-Compatible) ---------------- */
const shelf_palette_t g_shelf_palette_light = {
    .canvas                 = SHELF_LIGHT_CANVAS,
    .wallpaper_base         = SHELF_LIGHT_WALLPAPER_BASE,
    .wallpaper_ring         = SHELF_LIGHT_WALLPAPER_RING,
    .surface_card           = SHELF_LIGHT_SURFACE_CARD,
    .surface_low            = SHELF_LIGHT_SURFACE_LOW,
    .surface_container      = SHELF_LIGHT_SURFACE_CONTAINER,
    .surface_high           = SHELF_LIGHT_SURFACE_HIGH,
    .scrim                  = SHELF_LIGHT_SCRIM,
    .on_surface             = SHELF_LIGHT_ON_SURFACE,
    .on_surface_variant     = SHELF_LIGHT_ON_SURFACE_VARIANT,
    .on_surface_muted       = SHELF_LIGHT_ON_SURFACE_MUTED,
    .outline                = SHELF_LIGHT_OUTLINE,
    .outline_subtle         = SHELF_LIGHT_OUTLINE_SUBTLE,
    .ink_pill               = SHELF_LIGHT_INK_PILL,
    .on_ink_pill            = SHELF_LIGHT_ON_INK_PILL,
    .primary                = SHELF_LIGHT_PRIMARY,
    .primary_pressed        = SHELF_LIGHT_PRIMARY_PRESSED,
    .on_primary             = SHELF_LIGHT_ON_PRIMARY,
    .primary_container      = SHELF_LIGHT_PRIMARY_CONTAINER,
    .on_primary_container   = SHELF_LIGHT_ON_PRIMARY_CONTAINER,
    .secondary              = SHELF_LIGHT_SECONDARY,
    .on_secondary           = SHELF_LIGHT_ON_SECONDARY,
    .secondary_container    = SHELF_LIGHT_SECONDARY_CONTAINER,
    .on_secondary_container = SHELF_LIGHT_ON_SECONDARY_CONT,
    .success                = SHELF_LIGHT_SUCCESS,
    .success_container      = SHELF_LIGHT_SUCCESS_CONTAINER,
    .warning                = SHELF_LIGHT_WARNING,
    .warning_container      = SHELF_LIGHT_WARNING_CONTAINER,
    .error                  = SHELF_LIGHT_ERROR,
    .error_container        = SHELF_LIGHT_ERROR_CONTAINER,
    .on_error_container     = SHELF_LIGHT_ON_ERROR_CONTAINER,
    .row_sel_warm           = 0xFDF2EE,
    .row_sel_teal           = 0xECF6F4,
    .row_sel_stone          = 0xF1EFEA,
    .cat_audio_fg           = 0xC84B31,
    .cat_audio_bg           = 0xFCEAE5,
    .cat_music_fg           = 0xC23B58,
    .cat_music_bg           = 0xFCE7EC,
    .cat_connect_fg         = 0x2A7B6F,
    .cat_connect_bg         = 0xE2F2EF,
    .cat_system_fg          = 0x4A5568,
    .cat_system_bg          = 0xEAEFF5,
    .cat_files_fg           = 0xB47418,
    .cat_files_bg           = 0xFAF0DE,
    .cat_media_fg           = 0xB8522E,
    .cat_media_bg           = 0xFAEBE5,
    .glass_bg               = 0xF6F4EF,
    .glass_border           = 0xFFFFFF,
    .cell_pressed           = 0xE2DDD4,
    .home_indicator         = SHELF_LIGHT_ON_SURFACE,
    .blur_tint_rgb          = 0xF5F3EE,
    .blur_tint_pct          = 76,
    .blur_darken_pct        = 0,
    .is_dark                = false,
};

const shelf_palette_t g_shelf_palette_dark = {
    .canvas                 = SHELF_DARK_CANVAS,
    .wallpaper_base         = 0x0E0D0C,
    .wallpaper_ring         = 0x1D1B18,
    .surface_card           = SHELF_DARK_SURFACE_LOW,
    .surface_low            = 0x23211E,
    .surface_container      = SHELF_DARK_SURFACE,
    .surface_high           = SHELF_DARK_SURFACE_HIGH,
    .scrim                  = 0x080707,
    .on_surface             = SHELF_DARK_ON_SURFACE,
    .on_surface_variant     = SHELF_DARK_ON_VARIANT,
    .on_surface_muted       = SHELF_DARK_ON_MUTED,
    .outline                = SHELF_DARK_OUTLINE,
    .outline_subtle         = 0x2E2B27,
    .ink_pill               = SHELF_DARK_ON_SURFACE,
    .on_ink_pill            = SHELF_DARK_CANVAS,
    .primary                = SHELF_DARK_PRIMARY,
    .primary_pressed        = 0xC64D35,
    .on_primary             = 0xFFFFFF,
    .primary_container      = SHELF_DARK_PRIMARY_CONTAINER,
    .on_primary_container   = 0xF6B7A8,
    .secondary              = 0x42A899,
    .on_secondary           = 0xFFFFFF,
    .secondary_container    = 0x1D3330,
    .on_secondary_container = 0xA8DDD5,
    .success                = 0x46B884,
    .success_container      = 0x1D362B,
    .warning                = 0xE89D3C,
    .warning_container      = 0x3A2C1A,
    .error                  = 0xE85A5A,
    .error_container        = 0x3D2121,
    .on_error_container     = 0xF9C6C6,
    .row_sel_warm           = 0x2E221E,
    .row_sel_teal           = 0x1E2D2B,
    .row_sel_stone          = 0x262421,
    .cat_audio_fg           = SHELF_DARK_PRIMARY,
    .cat_audio_bg           = SHELF_DARK_PRIMARY_CONTAINER,
    .cat_music_fg           = 0xE66482,
    .cat_music_bg           = 0x3A2129,
    .cat_connect_fg         = 0x42A899,
    .cat_connect_bg         = 0x1D3330,
    .cat_system_fg          = 0x8BA3C7,
    .cat_system_bg          = 0x222A35,
    .cat_files_fg           = 0xE0A043,
    .cat_files_bg           = 0x362B1B,
    .cat_media_fg           = 0xE07D5A,
    .cat_media_bg           = 0x38251E,
    .glass_bg               = 0x23211F,
    .glass_border           = 0x4E4A44,
    .cell_pressed           = SHELF_DARK_SURFACE_HIGH,
    .home_indicator         = SHELF_DARK_ON_SURFACE,
    .blur_tint_rgb          = SHELF_DARK_CANVAS,
    .blur_tint_pct          = 68,
    .blur_darken_pct        = 30,
    .is_dark                = true,
};

/* ---------------- Curated Presets (4) & Accents (5) ---------------- */
typedef struct {
    const char * name;
    const char * title;
    uint32_t     canvas;
    uint32_t     wallpaper_base;
    uint32_t     wallpaper_ring;
    uint32_t     surface_card;
    uint32_t     surface_low;
    uint32_t     surface_container;
    uint32_t     surface_high;
    uint32_t     scrim;
    uint32_t     on_surface;
    uint32_t     on_surface_variant;
    uint32_t     on_surface_muted;
    uint32_t     outline;
    uint32_t     outline_subtle;
    uint32_t     ink_pill;
    uint32_t     on_ink_pill;
    uint32_t     secondary;
    uint32_t     blur_tint_rgb;
    uint8_t      blur_tint_pct;
    uint8_t      blur_darken_pct;
    bool         is_dark;
} theme_preset_desc_t;

static const theme_preset_desc_t k_presets[SHELF_THEME_PRESET_COUNT] = {
    [SHELF_THEME_PRESET_DAYLIGHT] = {
        .name               = "daylight",
        .title              = "声学暖白",
        .canvas             = 0xF8F7F4,
        .wallpaper_base     = 0xEFECE6,
        .wallpaper_ring     = 0xE4DFD6,
        .surface_card       = 0xFFFFFF,
        .surface_low        = 0xF2F0EC,
        .surface_container  = 0xEAE7E1,
        .surface_high       = 0xDFDBD3,
        .scrim              = 0x141312,
        .on_surface         = 0x181715,
        .on_surface_variant = 0x57534E,
        .on_surface_muted   = 0x87827A,
        .outline            = 0xCBC6BC,
        .outline_subtle     = 0xE5E1D9,
        .ink_pill           = 0x1E1D1B,
        .on_ink_pill        = 0xF8F7F4,
        .secondary          = 0x2A7B6F,
        .blur_tint_rgb      = 0xF5F3EE,
        .blur_tint_pct      = 76,
        .blur_darken_pct    = 0,
        .is_dark            = false,
    },
    [SHELF_THEME_PRESET_OBSIDIAN] = {
        .name               = "obsidian",
        .title              = "暗夜黑曜",
        .canvas             = 0x121110,
        .wallpaper_base     = 0x0E0D0C,
        .wallpaper_ring     = 0x1D1B18,
        .surface_card       = 0x1C1A18,
        .surface_low        = 0x23211E,
        .surface_container  = 0x2B2825,
        .surface_high       = 0x36322E,
        .scrim              = 0x080707,
        .on_surface         = 0xF4F1EB,
        .on_surface_variant = 0xABA59C,
        .on_surface_muted   = 0x757068,
        .outline            = 0x443F3A,
        .outline_subtle     = 0x2E2B27,
        .ink_pill           = 0xF4F1EB,
        .on_ink_pill        = 0x141312,
        .secondary          = 0x42A899,
        .blur_tint_rgb      = 0x141312,
        .blur_tint_pct      = 68,
        .blur_darken_pct    = 30,
        .is_dark            = true,
    },
    [SHELF_THEME_PRESET_STUDIO] = {
        .name               = "studio",
        .title              = "墨玉青黛",
        .canvas             = 0x0F1619,
        .wallpaper_base     = 0x0B1114,
        .wallpaper_ring     = 0x17242A,
        .surface_card       = 0x172226,
        .surface_low        = 0x1E2B30,
        .surface_container  = 0x25353B,
        .surface_high       = 0x30434A,
        .scrim              = 0x060A0C,
        .on_surface         = 0xECF2F4,
        .on_surface_variant = 0x9DB0B7,
        .on_surface_muted   = 0x687D85,
        .outline            = 0x384C54,
        .outline_subtle     = 0x25363D,
        .ink_pill           = 0xE8F1F3,
        .on_ink_pill        = 0x0F1619,
        .secondary          = 0x42A899,
        .blur_tint_rgb      = 0x0F1619,
        .blur_tint_pct      = 70,
        .blur_darken_pct    = 28,
        .is_dark            = true,
    },
    [SHELF_THEME_PRESET_PAPER] = {
        .name               = "paper",
        .title              = "羊皮纸",
        .canvas             = 0xF4EDE0,
        .wallpaper_base     = 0xEAE0CE,
        .wallpaper_ring     = 0xDFD3BE,
        .surface_card       = 0xFBF7EF,
        .surface_low        = 0xEDE4D3,
        .surface_container  = 0xE4D8C3,
        .surface_high       = 0xD8C9B0,
        .scrim              = 0x141312,
        .on_surface         = 0x241E16,
        .on_surface_variant = 0x5E5345,
        .on_surface_muted   = 0x8C7F6D,
        .outline            = 0xC7B9A2,
        .outline_subtle     = 0xDFD4C1,
        .ink_pill           = 0x2A2219,
        .on_ink_pill        = 0xFBF7EF,
        .secondary          = 0x2A7B6F,
        .blur_tint_rgb      = 0xEFE7D8,
        .blur_tint_pct      = 76,
        .blur_darken_pct    = 0,
        .is_dark            = false,
    },
};

typedef struct {
    const char * name;
    const char * title;
    uint32_t     light_hex;
    uint32_t     dark_hex;
} theme_accent_desc_t;

static const theme_accent_desc_t k_accents[SHELF_THEME_ACCENT_COUNT] = {
    [SHELF_THEME_ACCENT_TERRACOTTA] = { "terracotta", "陶土红", 0xC84B31, 0xE8684C },
    [SHELF_THEME_ACCENT_TEAL]       = { "teal",       "青黛绿", 0x2A7B6F, 0x42A899 },
    [SHELF_THEME_ACCENT_AMBER]      = { "amber",      "琥珀金", 0xB87314, 0xE39C38 },
    [SHELF_THEME_ACCENT_INDIGO]     = { "indigo",     "黛青蓝", 0x3E5C9A, 0x6B8FD6 },
    [SHELF_THEME_ACCENT_SAGE]       = { "sage",       "鼠尾草", 0x4A7C59, 0x6EA87F },
};

/* ---------------- Custom Override Bitmask (theme.cfg) ---------------- */
enum {
    OVR_CANVAS             = 1u << 0,
    OVR_WALLPAPER_BASE     = 1u << 1,
    OVR_WALLPAPER_RING     = 1u << 2,
    OVR_SURFACE_CARD       = 1u << 3,
    OVR_SURFACE_LOW        = 1u << 4,
    OVR_SURFACE_CONTAINER  = 1u << 5,
    OVR_SURFACE_HIGH       = 1u << 6,
    OVR_ON_SURFACE         = 1u << 7,
    OVR_ON_SURFACE_VARIANT = 1u << 8,
    OVR_ON_SURFACE_MUTED   = 1u << 9,
    OVR_PRIMARY            = 1u << 10,
    OVR_SECONDARY          = 1u << 11,
    OVR_OUTLINE            = 1u << 12,
    OVR_OUTLINE_SUBTLE     = 1u << 13,
    OVR_BLUR_TINT_RGB      = 1u << 14,
    OVR_BLUR_TINT_PCT      = 1u << 15,
    OVR_BLUR_DARKEN_PCT    = 1u << 16,
    OVR_IS_DARK            = 1u << 17,
};

typedef struct {
    uint32_t mask;
    uint32_t canvas;
    uint32_t wallpaper_base;
    uint32_t wallpaper_ring;
    uint32_t surface_card;
    uint32_t surface_low;
    uint32_t surface_container;
    uint32_t surface_high;
    uint32_t on_surface;
    uint32_t on_surface_variant;
    uint32_t on_surface_muted;
    uint32_t primary;
    uint32_t secondary;
    uint32_t outline;
    uint32_t outline_subtle;
    uint32_t blur_tint_rgb;
    uint8_t  blur_tint_pct;
    uint8_t  blur_darken_pct;
    bool     is_dark;
} theme_overrides_t;

/* ---------------- Engine Runtime State (0 Heap) ---------------- */
shelf_styles_t g_shelf_styles;

static shelf_palette_t   g_active_palette;
static bool              g_palette_ready;
static int               g_preset_id = SHELF_THEME_PRESET_DAYLIGHT;
static int               g_accent_id = SHELF_THEME_ACCENT_TERRACOTTA;
static theme_overrides_t g_overrides;
static uint32_t          g_theme_generation = 1;
static void            (*g_change_notifier)(void);

/* ---------------- Helpers ---------------- */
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

static bool hex_is_bright(uint32_t hex)
{
    uint32_t r = (hex >> 16) & 0xFFu;
    uint32_t g = (hex >> 8) & 0xFFu;
    uint32_t b = hex & 0xFFu;
    return (r * 299u + g * 587u + b * 114u) > 175000u;
}

static void rebuild_palette(void)
{
    if (g_preset_id < 0 || g_preset_id >= SHELF_THEME_PRESET_COUNT) {
        g_preset_id = SHELF_THEME_PRESET_DAYLIGHT;
    }
    if (g_accent_id < 0 || g_accent_id >= SHELF_THEME_ACCENT_COUNT) {
        g_accent_id = SHELF_THEME_ACCENT_TERRACOTTA;
    }

    const theme_preset_desc_t * pr = &k_presets[g_preset_id];
    const theme_accent_desc_t * ac = &k_accents[g_accent_id];
    const theme_overrides_t * ov = &g_overrides;
    shelf_palette_t * p = &g_active_palette;

    memset(p, 0, sizeof(*p));

    /* 1. Load base preset surfaces & ink */
    p->canvas             = pr->canvas;
    p->wallpaper_base     = pr->wallpaper_base;
    p->wallpaper_ring     = pr->wallpaper_ring;
    p->surface_card       = pr->surface_card;
    p->surface_low        = pr->surface_low;
    p->surface_container  = pr->surface_container;
    p->surface_high       = pr->surface_high;
    p->scrim              = pr->scrim;
    p->on_surface         = pr->on_surface;
    p->on_surface_variant = pr->on_surface_variant;
    p->on_surface_muted   = pr->on_surface_muted;
    p->outline            = pr->outline;
    p->outline_subtle     = pr->outline_subtle;
    p->ink_pill           = pr->ink_pill;
    p->on_ink_pill        = pr->on_ink_pill;
    p->secondary          = pr->secondary;
    p->blur_tint_rgb      = pr->blur_tint_rgb;
    p->blur_tint_pct      = pr->blur_tint_pct;
    p->blur_darken_pct    = pr->blur_darken_pct;
    p->is_dark            = pr->is_dark;

    /* 2. Apply explicit theme.cfg base overrides & re-derive dependent surfaces */
    if (ov->mask & OVR_IS_DARK) p->is_dark = ov->is_dark;
    if (ov->mask & OVR_CANVAS) {
        p->canvas = ov->canvas;
        if (!(ov->mask & OVR_WALLPAPER_BASE)) {
            p->wallpaper_base = shelf_color_mix_hex(p->canvas, p->is_dark ? 0x000000 : 0xD8D2C8, 92);
        }
        if (!(ov->mask & OVR_SURFACE_CONTAINER)) {
            p->surface_container = shelf_color_mix_hex(p->canvas, p->on_surface, p->is_dark ? 88 : 93);
        }
        if (!(ov->mask & OVR_SURFACE_HIGH)) {
            p->surface_high = shelf_color_mix_hex(p->canvas, p->on_surface, p->is_dark ? 82 : 88);
        }
        if (!(ov->mask & OVR_BLUR_TINT_RGB)) {
            p->blur_tint_rgb = p->canvas;
        }
    }
    if (ov->mask & OVR_WALLPAPER_BASE) p->wallpaper_base = ov->wallpaper_base;
    if (ov->mask & OVR_WALLPAPER_RING) {
        p->wallpaper_ring = ov->wallpaper_ring;
    } else if (ov->mask & (OVR_CANVAS | OVR_WALLPAPER_BASE)) {
        p->wallpaper_ring = shelf_color_mix_hex(p->wallpaper_base, p->on_surface, p->is_dark ? 90 : 94);
    }
    if (ov->mask & OVR_SURFACE_CARD) {
        p->surface_card = ov->surface_card;
        if (!(ov->mask & OVR_SURFACE_LOW)) {
            p->surface_low = shelf_color_mix_hex(p->surface_card, p->canvas, 60);
        }
    }
    if (ov->mask & OVR_SURFACE_LOW)       p->surface_low       = ov->surface_low;
    if (ov->mask & OVR_SURFACE_CONTAINER) p->surface_container = ov->surface_container;
    if (ov->mask & OVR_SURFACE_HIGH)      p->surface_high      = ov->surface_high;

    if (ov->mask & OVR_ON_SURFACE) {
        p->on_surface = ov->on_surface;
        if (!(ov->mask & OVR_ON_SURFACE_VARIANT)) {
            p->on_surface_variant = shelf_color_mix_hex(p->on_surface, p->canvas, 72);
        }
        if (!(ov->mask & OVR_ON_SURFACE_MUTED)) {
            p->on_surface_muted = shelf_color_mix_hex(p->on_surface, p->canvas, 48);
        }
        p->ink_pill    = p->on_surface;
        p->on_ink_pill = p->canvas;
    }
    if (ov->mask & OVR_ON_SURFACE_VARIANT) p->on_surface_variant = ov->on_surface_variant;
    if (ov->mask & OVR_ON_SURFACE_MUTED)   p->on_surface_muted   = ov->on_surface_muted;

    if (ov->mask & OVR_OUTLINE) {
        p->outline = ov->outline;
        if (!(ov->mask & OVR_OUTLINE_SUBTLE)) {
            p->outline_subtle = shelf_color_mix_hex(p->outline, p->canvas, 55);
        }
    }
    if (ov->mask & OVR_OUTLINE_SUBTLE)  p->outline_subtle  = ov->outline_subtle;
    if (ov->mask & OVR_BLUR_TINT_RGB)   p->blur_tint_rgb   = ov->blur_tint_rgb;
    if (ov->mask & OVR_BLUR_TINT_PCT)   p->blur_tint_pct   = ov->blur_tint_pct;
    if (ov->mask & OVR_BLUR_DARKEN_PCT) p->blur_darken_pct = ov->blur_darken_pct;

    /* 3. Primary & Secondary accent derivation */
    p->primary = (ov->mask & OVR_PRIMARY)
                     ? ov->primary
                     : (p->is_dark ? ac->dark_hex : ac->light_hex);
    if (ov->mask & OVR_SECONDARY) p->secondary = ov->secondary;

    bool exact_daylight_terra = (!p->is_dark && g_preset_id == SHELF_THEME_PRESET_DAYLIGHT &&
                                 g_accent_id == SHELF_THEME_ACCENT_TERRACOTTA &&
                                 !(ov->mask & (OVR_PRIMARY | OVR_SURFACE_CARD | OVR_CANVAS)));
    if (exact_daylight_terra) {
        p->primary_pressed      = SHELF_LIGHT_PRIMARY_PRESSED;
        p->on_primary           = SHELF_LIGHT_ON_PRIMARY;
        p->primary_container    = SHELF_LIGHT_PRIMARY_CONTAINER;
        p->on_primary_container = SHELF_LIGHT_ON_PRIMARY_CONTAINER;
    } else {
        p->primary_pressed      = shelf_color_mix_hex(p->primary, 0x000000, 84);
        p->on_primary           = hex_is_bright(p->primary) ? 0x181715 : 0xFFFFFF;
        p->primary_container    = shelf_color_mix_hex(p->primary, p->surface_card, p->is_dark ? 24 : 14);
        p->on_primary_container = p->is_dark
                                      ? shelf_color_mix_hex(p->primary, 0xFFFFFF, 45)
                                      : shelf_color_mix_hex(p->primary, 0x000000, 55);
    }

    bool exact_daylight_teal = (!p->is_dark && g_preset_id == SHELF_THEME_PRESET_DAYLIGHT &&
                                !(ov->mask & (OVR_SECONDARY | OVR_SURFACE_CARD | OVR_CANVAS)));
    if (exact_daylight_teal) {
        p->on_secondary           = SHELF_LIGHT_ON_SECONDARY;
        p->secondary_container    = SHELF_LIGHT_SECONDARY_CONTAINER;
        p->on_secondary_container = SHELF_LIGHT_ON_SECONDARY_CONT;
    } else {
        p->on_secondary           = hex_is_bright(p->secondary) ? 0x181715 : 0xFFFFFF;
        p->secondary_container    = shelf_color_mix_hex(p->secondary, p->surface_card, p->is_dark ? 22 : 14);
        p->on_secondary_container = p->is_dark
                                        ? shelf_color_mix_hex(p->secondary, 0xFFFFFF, 45)
                                        : shelf_color_mix_hex(p->secondary, 0x000000, 55);
    }

    /* 4. Semantic colors */
    if (p->is_dark) {
        p->success            = 0x46B884;
        p->success_container  = shelf_color_mix_hex(p->success, p->surface_card, 22);
        p->warning            = 0xE89D3C;
        p->warning_container  = shelf_color_mix_hex(p->warning, p->surface_card, 22);
        p->error              = 0xE85A5A;
        p->error_container    = shelf_color_mix_hex(p->error, p->surface_card, 24);
        p->on_error_container = 0xF9C6C6;
    } else {
        p->success            = SHELF_LIGHT_SUCCESS;
        p->success_container  = SHELF_LIGHT_SUCCESS_CONTAINER;
        p->warning            = SHELF_LIGHT_WARNING;
        p->warning_container  = SHELF_LIGHT_WARNING_CONTAINER;
        p->error              = SHELF_LIGHT_ERROR;
        p->error_container    = SHELF_LIGHT_ERROR_CONTAINER;
        p->on_error_container = SHELF_LIGHT_ON_ERROR_CONTAINER;
    }

    /* 5. Pre-mixed opaque selection row tints */
    if (exact_daylight_terra && exact_daylight_teal) {
        p->row_sel_warm  = 0xFDF2EE;
        p->row_sel_teal  = 0xECF6F4;
        p->row_sel_stone = 0xF1EFEA;
    } else {
        p->row_sel_warm  = shelf_color_mix_hex(p->primary, p->surface_card, p->is_dark ? 16 : 8);
        p->row_sel_teal  = shelf_color_mix_hex(p->secondary, p->surface_card, p->is_dark ? 16 : 8);
        p->row_sel_stone = shelf_color_mix_hex(p->on_surface, p->surface_card, p->is_dark ? 10 : 6);
    }

    /* 6. Editorial Category Tonal Pairs */
    p->cat_audio_fg   = p->primary;
    p->cat_audio_bg   = p->primary_container;
    p->cat_connect_fg = p->secondary;
    p->cat_connect_bg = p->secondary_container;
    if (p->is_dark) {
        p->cat_music_fg  = 0xE66482;
        p->cat_music_bg  = shelf_color_mix_hex(p->cat_music_fg, p->surface_card, 22);
        p->cat_system_fg = 0x8BA3C7;
        p->cat_system_bg = shelf_color_mix_hex(p->cat_system_fg, p->surface_card, 22);
        p->cat_files_fg  = 0xE0A043;
        p->cat_files_bg  = shelf_color_mix_hex(p->cat_files_fg, p->surface_card, 22);
        p->cat_media_fg  = 0xE07D5A;
        p->cat_media_bg  = shelf_color_mix_hex(p->cat_media_fg, p->surface_card, 22);
    } else if (g_preset_id == SHELF_THEME_PRESET_DAYLIGHT && !(ov->mask & OVR_SURFACE_CARD)) {
        p->cat_music_fg  = 0xC23B58;
        p->cat_music_bg  = 0xFCE7EC;
        p->cat_system_fg = 0x4A5568;
        p->cat_system_bg = 0xEAEFF5;
        p->cat_files_fg  = 0xB47418;
        p->cat_files_bg  = 0xFAF0DE;
        p->cat_media_fg  = 0xB8522E;
        p->cat_media_bg  = 0xFAEBE5;
    } else {
        p->cat_music_fg  = 0xC23B58;
        p->cat_music_bg  = shelf_color_mix_hex(p->cat_music_fg, p->surface_card, 13);
        p->cat_system_fg = 0x4A5568;
        p->cat_system_bg = shelf_color_mix_hex(p->cat_system_fg, p->surface_card, 13);
        p->cat_files_fg  = 0xB47418;
        p->cat_files_bg  = shelf_color_mix_hex(p->cat_files_fg, p->surface_card, 13);
        p->cat_media_fg  = 0xB8522E;
        p->cat_media_bg  = shelf_color_mix_hex(p->cat_media_fg, p->surface_card, 13);
    }

    /* 7. Chrome tokens */
    if (p->is_dark) {
        p->glass_bg       = shelf_color_mix_hex(p->surface_low, 0xFFFFFF, 95);
        p->glass_border   = shelf_color_mix_hex(p->outline, 0xFFFFFF, 85);
        p->cell_pressed   = p->surface_high;
    } else if (g_preset_id == SHELF_THEME_PRESET_DAYLIGHT &&
               !(ov->mask & (OVR_CANVAS | OVR_WALLPAPER_BASE | OVR_SURFACE_CARD))) {
        p->glass_bg       = 0xF6F4EF;
        p->glass_border   = 0xFFFFFF;
        p->cell_pressed   = 0xE2DDD4;
    } else {
        p->glass_bg       = shelf_color_mix_hex(p->canvas, p->surface_card, 65);
        p->glass_border   = 0xFFFFFF;
        p->cell_pressed   = shelf_color_mix_hex(p->wallpaper_base, p->on_surface, 93);
    }
    p->home_indicator = p->on_surface;

    g_palette_ready = true;
}

/* ---------------- Style Sheet Initialization & Live Mutation ---------------- */
static void set_surface_style(lv_style_t * st, uint32_t bg, lv_opa_t bg_opa,
                              int32_t radius, int32_t border_w, uint32_t border_col)
{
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

static void set_text_style(lv_style_t * st, lv_font_t * font, uint32_t col)
{
    if (font) lv_style_set_text_font(st, font);
    lv_style_set_text_color(st, lv_color_hex(col));
}

static void sync_styles_to_active(void)
{
    const shelf_palette_t * p = shelf_theme_active();

    /* Pages & Containers (adaptive to active theme) */
    set_surface_style(&g_shelf_styles.page_light,
                      p->canvas, LV_OPA_COVER, 0, 0, 0);
    set_surface_style(&g_shelf_styles.page_dark,
                      SHELF_DARK_CANVAS, LV_OPA_COVER, 0, 0, 0);

    set_surface_style(&g_shelf_styles.card,
                      p->surface_card, LV_OPA_COVER,
                      SHELF_RAD_XL, 1, p->outline_subtle);
    set_surface_style(&g_shelf_styles.card_md,
                      p->surface_card, LV_OPA_COVER,
                      SHELF_RAD_LG, 1, p->outline_subtle);
    set_surface_style(&g_shelf_styles.card_sm,
                      p->surface_card, LV_OPA_COVER,
                      SHELF_RAD_MD, 1, p->outline_subtle);
    set_surface_style(&g_shelf_styles.card_dark,
                      SHELF_DARK_SURFACE_LOW, LV_OPA_COVER,
                      SHELF_RAD_XL, 1, SHELF_DARK_OUTLINE);

    set_surface_style(&g_shelf_styles.container_low,
                      p->surface_low, LV_OPA_COVER,
                      SHELF_RAD_LG, 1, p->outline_subtle);
    set_surface_style(&g_shelf_styles.container_tonal,
                      p->surface_container, LV_OPA_COVER,
                      SHELF_RAD_LG, 0, 0);
    set_surface_style(&g_shelf_styles.container_high,
                      p->surface_high, LV_OPA_COVER,
                      SHELF_RAD_LG, 0, 0);

    set_surface_style(&g_shelf_styles.pill,
                      p->surface_low, LV_OPA_COVER,
                      SHELF_RAD_PILL, 0, 0);
    set_surface_style(&g_shelf_styles.pill_active,
                      p->primary_container, LV_OPA_COVER,
                      SHELF_RAD_PILL, 0, 0);

    set_surface_style(&g_shelf_styles.scrim,
                      p->scrim, p->is_dark ? 170 : 145, 0, 0, 0);
    set_surface_style(&g_shelf_styles.divider_light,
                      p->outline_subtle, LV_OPA_COVER, 0, 0, 0);
    set_surface_style(&g_shelf_styles.divider_dark,
                      SHELF_DARK_OUTLINE, LV_OPA_COVER, 0, 0, 0);

    /* Press States */
    lv_style_set_bg_color(&g_shelf_styles.pressed_light, lv_color_hex(p->surface_low));
    lv_style_set_bg_opa(&g_shelf_styles.pressed_light, LV_OPA_COVER);

    lv_style_set_bg_color(&g_shelf_styles.pressed_tonal, lv_color_hex(p->surface_high));
    lv_style_set_bg_opa(&g_shelf_styles.pressed_tonal, LV_OPA_COVER);

    lv_style_set_bg_color(&g_shelf_styles.pressed_primary, lv_color_hex(p->primary_pressed));
    lv_style_set_bg_opa(&g_shelf_styles.pressed_primary, LV_OPA_COVER);

    lv_style_set_bg_color(&g_shelf_styles.pressed_dark, lv_color_hex(SHELF_DARK_SURFACE_HIGH));
    lv_style_set_bg_opa(&g_shelf_styles.pressed_dark, LV_OPA_COVER);

    /* Buttons */
    set_surface_style(&g_shelf_styles.btn_filled,
                      p->primary, LV_OPA_COVER, SHELF_RAD_PILL, 0, 0);
    set_surface_style(&g_shelf_styles.btn_tonal,
                      p->primary_container, LV_OPA_COVER, SHELF_RAD_PILL, 0, 0);
    set_surface_style(&g_shelf_styles.btn_secondary,
                      p->surface_container, LV_OPA_COVER, SHELF_RAD_PILL, 0, 0);
    set_surface_style(&g_shelf_styles.btn_outlined,
                      p->surface_card, LV_OPA_COVER, SHELF_RAD_PILL, 1, p->outline);
    set_surface_style(&g_shelf_styles.btn_destructive,
                      p->error, LV_OPA_COVER, SHELF_RAD_PILL, 0, 0);
    set_surface_style(&g_shelf_styles.btn_icon_circle,
                      p->surface_card, LV_OPA_COVER,
                      SHELF_RAD_XL, 1, p->outline_subtle);
    set_surface_style(&g_shelf_styles.btn_icon_tonal,
                      p->surface_low, LV_OPA_COVER, SHELF_RAD_XL, 0, 0);
    set_surface_style(&g_shelf_styles.btn_icon_dark,
                      SHELF_DARK_SURFACE, LV_OPA_COVER,
                      SHELF_RAD_XL, 1, SHELF_DARK_OUTLINE);

    /* Typography */
    set_text_style(&g_shelf_styles.txt_display,      SHELF_FONT_DISPLAY,  p->on_surface);
    set_text_style(&g_shelf_styles.txt_title_lg,     SHELF_FONT_TITLE_LG, p->on_surface);
    set_text_style(&g_shelf_styles.txt_title_md,     SHELF_FONT_TITLE_MD, p->on_surface);
    set_text_style(&g_shelf_styles.txt_body_lg,      SHELF_FONT_BODY_LG,  p->on_surface);
    set_text_style(&g_shelf_styles.txt_body,         SHELF_FONT_BODY,     p->on_surface);
    set_text_style(&g_shelf_styles.txt_variant,      SHELF_FONT_BODY,     p->on_surface_variant);
    set_text_style(&g_shelf_styles.txt_caption,      SHELF_FONT_CAPTION,  p->on_surface_muted);
    set_text_style(&g_shelf_styles.txt_dark_primary, SHELF_FONT_BODY_LG,  SHELF_DARK_ON_SURFACE);
    set_text_style(&g_shelf_styles.txt_dark_muted,   SHELF_FONT_BODY,     SHELF_DARK_ON_VARIANT);

    /* Inputs & Chips */
    set_surface_style(&g_shelf_styles.input_field,
                      p->surface_container, LV_OPA_COVER,
                      SHELF_RAD_XL, 1, p->outline_subtle);
    lv_style_set_text_color(&g_shelf_styles.input_field, lv_color_hex(p->on_surface));

    lv_style_set_border_width(&g_shelf_styles.input_focused, 2);
    lv_style_set_border_color(&g_shelf_styles.input_focused, lv_color_hex(p->primary));
    lv_style_set_border_opa(&g_shelf_styles.input_focused, LV_OPA_COVER);

    set_surface_style(&g_shelf_styles.chip_idle,
                      p->surface_low, LV_OPA_COVER,
                      14, 1, p->outline_subtle);
    set_surface_style(&g_shelf_styles.chip_selected,
                      p->primary_container, LV_OPA_COVER,
                      14, 1, p->primary);

    /* Motion & Frosted Peek Surfaces */
    set_surface_style(&g_shelf_styles.glass_light,
                      p->glass_bg, 236, SHELF_RAD_XL, 1, p->glass_border);
    lv_style_set_border_opa(&g_shelf_styles.glass_light, 210);
    lv_style_set_outline_width(&g_shelf_styles.glass_light, 1);
    lv_style_set_outline_color(&g_shelf_styles.glass_light, lv_color_hex(p->outline_subtle));
    lv_style_set_outline_opa(&g_shelf_styles.glass_light, 180);
    lv_style_set_outline_pad(&g_shelf_styles.glass_light, 0);

    set_surface_style(&g_shelf_styles.glass_dark,
                      0x23211F, 236, SHELF_RAD_XL, 1, 0x4E4A44);
    lv_style_set_border_opa(&g_shelf_styles.glass_dark, 210);

    lv_style_set_bg_color(&g_shelf_styles.pinned_bar_light, lv_color_hex(p->surface_card));
    lv_style_set_bg_opa(&g_shelf_styles.pinned_bar_light, 248);
    lv_style_set_border_width(&g_shelf_styles.pinned_bar_light, 1);
    lv_style_set_border_color(&g_shelf_styles.pinned_bar_light, lv_color_hex(p->outline));
    lv_style_set_border_opa(&g_shelf_styles.pinned_bar_light, LV_OPA_COVER);

    lv_style_set_translate_y(&g_shelf_styles.press_nudge, 2);

    lv_style_set_outline_width(&g_shelf_styles.press_ring, 2);
    lv_style_set_outline_pad(&g_shelf_styles.press_ring, 1);
    lv_style_set_outline_color(&g_shelf_styles.press_ring, lv_color_hex(p->primary_container));
    lv_style_set_outline_opa(&g_shelf_styles.press_ring, LV_OPA_COVER);
}

/* ---------------- theme.cfg Persistence ---------------- */
static char * trim_ws(char * s)
{
    while (*s && isspace((unsigned char) *s)) s++;
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char) s[len - 1])) s[--len] = '\0';
    return s;
}

static bool parse_hex_color(const char * val, uint32_t * out)
{
    if (!val || !val[0]) return false;
    if (val[0] == '#') val++;
    else if (val[0] == '0' && (val[1] == 'x' || val[1] == 'X')) val += 2;
    if (strlen(val) != 6) return false;
    char * end = NULL;
    unsigned long v = strtoul(val, &end, 16);
    if (!end || *end != '\0' || v > 0xFFFFFFul) return false;
    *out = (uint32_t) v;
    return true;
}

static bool parse_bool_val(const char * val, bool * out)
{
    if (!val || !val[0]) return false;
    if (strcmp(val, "1") == 0 || strcmp(val, "true") == 0 || strcmp(val, "yes") == 0) {
        *out = true;
        return true;
    }
    if (strcmp(val, "0") == 0 || strcmp(val, "false") == 0 || strcmp(val, "no") == 0) {
        *out = false;
        return true;
    }
    return false;
}

static bool load_theme_cfg_internal(void)
{
    char path[512];
    shelf_path(path, sizeof(path), "/theme.cfg");
    FILE * f = fopen(path, "r");
    if (!f) return false;

    int next_preset = SHELF_THEME_PRESET_DAYLIGHT;
    int next_accent = SHELF_THEME_ACCENT_TERRACOTTA;
    theme_overrides_t ov;
    memset(&ov, 0, sizeof(ov));

    char line[256];
    while (fgets(line, sizeof(line), f)) {
        char * s = trim_ws(line);
        if (s[0] == '\0' || s[0] == '#') continue;
        char * eq = strchr(s, '=');
        if (!eq) continue;
        *eq = '\0';
        char * key = trim_ws(s);
        char * val = trim_ws(eq + 1);
        if (!key[0] || !val[0]) continue;

        uint32_t hex = 0;
        bool bval = false;
        if (strcmp(key, "preset") == 0) {
            for (int i = 0; i < SHELF_THEME_PRESET_COUNT; i++) {
                if (strcmp(val, k_presets[i].name) == 0) { next_preset = i; break; }
            }
        } else if (strcmp(key, "accent") == 0) {
            for (int i = 0; i < SHELF_THEME_ACCENT_COUNT; i++) {
                if (strcmp(val, k_accents[i].name) == 0) { next_accent = i; break; }
            }
        } else if (strcmp(key, "canvas") == 0 && parse_hex_color(val, &hex)) {
            ov.canvas = hex; ov.mask |= OVR_CANVAS;
        } else if (strcmp(key, "wallpaper_base") == 0 && parse_hex_color(val, &hex)) {
            ov.wallpaper_base = hex; ov.mask |= OVR_WALLPAPER_BASE;
        } else if (strcmp(key, "wallpaper_ring") == 0 && parse_hex_color(val, &hex)) {
            ov.wallpaper_ring = hex; ov.mask |= OVR_WALLPAPER_RING;
        } else if (strcmp(key, "surface_card") == 0 && parse_hex_color(val, &hex)) {
            ov.surface_card = hex; ov.mask |= OVR_SURFACE_CARD;
        } else if (strcmp(key, "surface_low") == 0 && parse_hex_color(val, &hex)) {
            ov.surface_low = hex; ov.mask |= OVR_SURFACE_LOW;
        } else if (strcmp(key, "surface_container") == 0 && parse_hex_color(val, &hex)) {
            ov.surface_container = hex; ov.mask |= OVR_SURFACE_CONTAINER;
        } else if (strcmp(key, "surface_high") == 0 && parse_hex_color(val, &hex)) {
            ov.surface_high = hex; ov.mask |= OVR_SURFACE_HIGH;
        } else if (strcmp(key, "on_surface") == 0 && parse_hex_color(val, &hex)) {
            ov.on_surface = hex; ov.mask |= OVR_ON_SURFACE;
        } else if (strcmp(key, "on_surface_variant") == 0 && parse_hex_color(val, &hex)) {
            ov.on_surface_variant = hex; ov.mask |= OVR_ON_SURFACE_VARIANT;
        } else if (strcmp(key, "on_surface_muted") == 0 && parse_hex_color(val, &hex)) {
            ov.on_surface_muted = hex; ov.mask |= OVR_ON_SURFACE_MUTED;
        } else if (strcmp(key, "primary") == 0 && parse_hex_color(val, &hex)) {
            ov.primary = hex; ov.mask |= OVR_PRIMARY;
        } else if (strcmp(key, "secondary") == 0 && parse_hex_color(val, &hex)) {
            ov.secondary = hex; ov.mask |= OVR_SECONDARY;
        } else if (strcmp(key, "outline") == 0 && parse_hex_color(val, &hex)) {
            ov.outline = hex; ov.mask |= OVR_OUTLINE;
        } else if (strcmp(key, "outline_subtle") == 0 && parse_hex_color(val, &hex)) {
            ov.outline_subtle = hex; ov.mask |= OVR_OUTLINE_SUBTLE;
        } else if (strcmp(key, "blur_tint_rgb") == 0 && parse_hex_color(val, &hex)) {
            ov.blur_tint_rgb = hex; ov.mask |= OVR_BLUR_TINT_RGB;
        } else if (strcmp(key, "blur_tint_pct") == 0) {
            int pct = atoi(val);
            if (pct < 0) pct = 0;
            if (pct > 100) pct = 100;
            ov.blur_tint_pct = (uint8_t) pct; ov.mask |= OVR_BLUR_TINT_PCT;
        } else if (strcmp(key, "blur_darken_pct") == 0) {
            int pct = atoi(val);
            if (pct < 0) pct = 0;
            if (pct > 100) pct = 100;
            ov.blur_darken_pct = (uint8_t) pct; ov.mask |= OVR_BLUR_DARKEN_PCT;
        } else if (strcmp(key, "is_dark") == 0 && parse_bool_val(val, &bval)) {
            ov.is_dark = bval; ov.mask |= OVR_IS_DARK;
        }
    }
    fclose(f);

    g_preset_id = next_preset;
    g_accent_id = next_accent;
    g_overrides = ov;
    return true;
}

static void save_theme_cfg_internal(void)
{
    char path[512], tmp[520];
    shelf_path(path, sizeof(path), "/theme.cfg");
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);

    FILE * f = fopen(tmp, "w");
    if (!f) return;

    fprintf(f, "# SonaOS theme configuration\n");
    fprintf(f, "preset=%s\n", shelf_theme_preset_name(g_preset_id));
    fprintf(f, "accent=%s\n", shelf_theme_accent_name(g_accent_id));

    const theme_overrides_t * ov = &g_overrides;
    if (ov->mask & OVR_CANVAS)             fprintf(f, "canvas=#%06X\n", (unsigned) ov->canvas);
    if (ov->mask & OVR_WALLPAPER_BASE)     fprintf(f, "wallpaper_base=#%06X\n", (unsigned) ov->wallpaper_base);
    if (ov->mask & OVR_WALLPAPER_RING)     fprintf(f, "wallpaper_ring=#%06X\n", (unsigned) ov->wallpaper_ring);
    if (ov->mask & OVR_SURFACE_CARD)       fprintf(f, "surface_card=#%06X\n", (unsigned) ov->surface_card);
    if (ov->mask & OVR_SURFACE_LOW)        fprintf(f, "surface_low=#%06X\n", (unsigned) ov->surface_low);
    if (ov->mask & OVR_SURFACE_CONTAINER)  fprintf(f, "surface_container=#%06X\n", (unsigned) ov->surface_container);
    if (ov->mask & OVR_SURFACE_HIGH)       fprintf(f, "surface_high=#%06X\n", (unsigned) ov->surface_high);
    if (ov->mask & OVR_ON_SURFACE)         fprintf(f, "on_surface=#%06X\n", (unsigned) ov->on_surface);
    if (ov->mask & OVR_ON_SURFACE_VARIANT) fprintf(f, "on_surface_variant=#%06X\n", (unsigned) ov->on_surface_variant);
    if (ov->mask & OVR_ON_SURFACE_MUTED)   fprintf(f, "on_surface_muted=#%06X\n", (unsigned) ov->on_surface_muted);
    if (ov->mask & OVR_PRIMARY)            fprintf(f, "primary=#%06X\n", (unsigned) ov->primary);
    if (ov->mask & OVR_SECONDARY)          fprintf(f, "secondary=#%06X\n", (unsigned) ov->secondary);
    if (ov->mask & OVR_OUTLINE)            fprintf(f, "outline=#%06X\n", (unsigned) ov->outline);
    if (ov->mask & OVR_OUTLINE_SUBTLE)     fprintf(f, "outline_subtle=#%06X\n", (unsigned) ov->outline_subtle);
    if (ov->mask & OVR_BLUR_TINT_RGB)      fprintf(f, "blur_tint_rgb=#%06X\n", (unsigned) ov->blur_tint_rgb);
    if (ov->mask & OVR_BLUR_TINT_PCT)      fprintf(f, "blur_tint_pct=%u\n", (unsigned) ov->blur_tint_pct);
    if (ov->mask & OVR_BLUR_DARKEN_PCT)    fprintf(f, "blur_darken_pct=%u\n", (unsigned) ov->blur_darken_pct);
    if (ov->mask & OVR_IS_DARK)            fprintf(f, "is_dark=%d\n", ov->is_dark ? 1 : 0);

    fflush(f);
    fsync(fileno(f));
    fclose(f);
    if (rename(tmp, path) != 0) unlink(tmp);
}

/* ---------------- Public Theme Engine API ---------------- */
void shelf_theme_init(void)
{
    if (g_shelf_styles.initialized) return;

    /* Load persisted theme.cfg before computing styles so boot frame is accurate */
    load_theme_cfg_internal();
    rebuild_palette();

    /* Allow LV_SYMBOL_* icons (e.g. lv_keyboard Backspace/Enter/Left/Right/OK)
     * to fall back cleanly to LVGL's built-in Montserrat/FontAwesome glyphs
     * when absent from ui.ttf, preventing tofu rectangles. */
    if (g_font_12 && !g_font_12->fallback) g_font_12->fallback = &lv_font_montserrat_14;
    if (g_font_14 && !g_font_14->fallback) g_font_14->fallback = &lv_font_montserrat_14;
    if (g_font_18 && !g_font_18->fallback) g_font_18->fallback = &lv_font_montserrat_14;
    if (g_font_24 && !g_font_24->fallback) g_font_24->fallback = &lv_font_montserrat_14;

    /* Initialize each static lv_style_t EXACTLY ONCE (0 leak on future hot-retheme) */
    lv_style_init(&g_shelf_styles.page_light);
    lv_style_init(&g_shelf_styles.page_dark);
    lv_style_init(&g_shelf_styles.card);
    lv_style_init(&g_shelf_styles.card_md);
    lv_style_init(&g_shelf_styles.card_sm);
    lv_style_init(&g_shelf_styles.card_dark);
    lv_style_init(&g_shelf_styles.container_low);
    lv_style_init(&g_shelf_styles.container_tonal);
    lv_style_init(&g_shelf_styles.container_high);
    lv_style_init(&g_shelf_styles.pill);
    lv_style_init(&g_shelf_styles.pill_active);
    lv_style_init(&g_shelf_styles.scrim);
    lv_style_init(&g_shelf_styles.divider_light);
    lv_style_init(&g_shelf_styles.divider_dark);

    lv_style_init(&g_shelf_styles.pressed_light);
    lv_style_init(&g_shelf_styles.pressed_tonal);
    lv_style_init(&g_shelf_styles.pressed_primary);
    lv_style_init(&g_shelf_styles.pressed_dark);

    lv_style_init(&g_shelf_styles.btn_filled);
    lv_style_init(&g_shelf_styles.btn_tonal);
    lv_style_init(&g_shelf_styles.btn_secondary);
    lv_style_init(&g_shelf_styles.btn_outlined);
    lv_style_init(&g_shelf_styles.btn_destructive);
    lv_style_init(&g_shelf_styles.btn_icon_circle);
    lv_style_init(&g_shelf_styles.btn_icon_tonal);
    lv_style_init(&g_shelf_styles.btn_icon_dark);

    lv_style_init(&g_shelf_styles.txt_display);
    lv_style_init(&g_shelf_styles.txt_title_lg);
    lv_style_init(&g_shelf_styles.txt_title_md);
    lv_style_init(&g_shelf_styles.txt_body_lg);
    lv_style_init(&g_shelf_styles.txt_body);
    lv_style_init(&g_shelf_styles.txt_variant);
    lv_style_init(&g_shelf_styles.txt_caption);
    lv_style_init(&g_shelf_styles.txt_dark_primary);
    lv_style_init(&g_shelf_styles.txt_dark_muted);

    lv_style_init(&g_shelf_styles.input_field);
    lv_style_init(&g_shelf_styles.input_focused);
    lv_style_init(&g_shelf_styles.chip_idle);
    lv_style_init(&g_shelf_styles.chip_selected);

    lv_style_init(&g_shelf_styles.glass_light);
    lv_style_init(&g_shelf_styles.glass_dark);
    lv_style_init(&g_shelf_styles.pinned_bar_light);
    lv_style_init(&g_shelf_styles.press_nudge);
    lv_style_init(&g_shelf_styles.press_ring);

    sync_styles_to_active();
    g_shelf_styles.initialized = true;
}

const shelf_palette_t * shelf_theme_active(void)
{
    if (!g_palette_ready) rebuild_palette();
    return &g_active_palette;
}

bool shelf_theme_is_dark(void)
{
    return shelf_theme_active()->is_dark;
}

uint32_t shelf_theme_generation(void)
{
    return g_theme_generation;
}

int shelf_theme_preset_count(void)
{
    return SHELF_THEME_PRESET_COUNT;
}

const char * shelf_theme_preset_name(int preset_id)
{
    if (preset_id < 0 || preset_id >= SHELF_THEME_PRESET_COUNT) preset_id = 0;
    return k_presets[preset_id].name;
}

const char * shelf_theme_preset_title(int preset_id)
{
    if (preset_id < 0 || preset_id >= SHELF_THEME_PRESET_COUNT) preset_id = 0;
    return k_presets[preset_id].title;
}

int shelf_theme_preset_get(void)
{
    return g_preset_id;
}

void shelf_theme_preset_set(int preset_id)
{
    if (preset_id < 0 || preset_id >= SHELF_THEME_PRESET_COUNT) return;
    g_preset_id = preset_id;
    save_theme_cfg_internal();
    shelf_theme_apply();
}

void shelf_theme_preset_preview_colors(int preset_id, uint32_t * canvas,
                                       uint32_t * card, uint32_t * ink, bool * is_dark)
{
    if (preset_id < 0 || preset_id >= SHELF_THEME_PRESET_COUNT) preset_id = 0;
    const theme_preset_desc_t * pr = &k_presets[preset_id];
    if (canvas)  *canvas  = pr->canvas;
    if (card)    *card    = pr->surface_card;
    if (ink)     *ink     = pr->on_surface;
    if (is_dark) *is_dark = pr->is_dark;
}

int shelf_theme_accent_count(void)
{
    return SHELF_THEME_ACCENT_COUNT;
}

const char * shelf_theme_accent_name(int accent_id)
{
    if (accent_id < 0 || accent_id >= SHELF_THEME_ACCENT_COUNT) accent_id = 0;
    return k_accents[accent_id].name;
}

const char * shelf_theme_accent_title(int accent_id)
{
    if (accent_id < 0 || accent_id >= SHELF_THEME_ACCENT_COUNT) accent_id = 0;
    return k_accents[accent_id].title;
}

int shelf_theme_accent_get(void)
{
    return g_accent_id;
}

void shelf_theme_accent_set(int accent_id)
{
    if (accent_id < 0 || accent_id >= SHELF_THEME_ACCENT_COUNT) return;
    g_accent_id = accent_id;
    /* Selecting an accent clears any custom primary override so the chosen swatch takes effect */
    g_overrides.mask &= ~OVR_PRIMARY;
    save_theme_cfg_internal();
    shelf_theme_apply();
}

uint32_t shelf_theme_accent_color(int accent_id, bool dark)
{
    if (accent_id < 0 || accent_id >= SHELF_THEME_ACCENT_COUNT) accent_id = 0;
    return dark ? k_accents[accent_id].dark_hex : k_accents[accent_id].light_hex;
}

bool shelf_theme_has_custom_overrides(void)
{
    return g_overrides.mask != 0;
}

void shelf_theme_reset_custom(void)
{
    memset(&g_overrides, 0, sizeof(g_overrides));
    save_theme_cfg_internal();
    shelf_theme_apply();
}

bool shelf_theme_reload(void)
{
    bool loaded = load_theme_cfg_internal();
    shelf_theme_apply();
    return loaded;
}

void shelf_theme_apply(void)
{
    rebuild_palette();
    if (g_shelf_styles.initialized) {
        sync_styles_to_active();
    }
    g_theme_generation++;
    if (g_theme_generation == 0) g_theme_generation = 1;

    if (lv_display_get_default() != NULL) {
        lv_obj_report_style_change(NULL);
    }
    if (g_change_notifier) {
        g_change_notifier();
    }
}

void shelf_theme_set_change_notifier(void (*fn)(void))
{
    g_change_notifier = fn;
}
