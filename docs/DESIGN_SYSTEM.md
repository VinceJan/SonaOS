[← Back to README](../README.md) · **English** | [简体中文](DESIGN_SYSTEM.zh-CN.md)

# SonaOS Design System — Tactile Acoustic Material

**Tactile Acoustic Material** is SonaOS v3's runtime-switchable design language (`src/shelf_theme.h` + `src/shelf_ui_kit.h`), blending Braun industrial clarity with Material 3 Expressive warmth—specifically engineered for a **480×800 16-bit RGB565** pocket touchscreen with no GPU.

---

## 1. Design Philosophy

1. **Runtime-Switchable Acoustic Surfaces**: Every `SHELF_COL_*` token resolves through a single static active `shelf_palette_t` (`shelf_theme_active()`). Users switch live with **zero heap allocations** across four curated palettes (**Acoustic Daylight**, **Obsidian Night**, **Deep Studio**, **Warm Paper**), five curated accents, or custom `/opt/shelf/theme.cfg` overrides.
2. **Purposeful Dark Immersion**: **Warm Obsidian** (`SHELF_DARK_*`, `#141312`) remains anchored for media-focused immersive contexts—Music Now Playing (WPS), fullscreen Photo Viewer + EXIF sheet, and the Lockscreen—so album art and photography float cleanly without glare regardless of the shell preset.
3. **Physical Elevation Without Shadows**: On a GPU-less MIPS32 CPU, software blur shadows burn frame budget and band on RGB565. Depth is communicated strictly through stepped surface luminance, `1 px` crisp hairlines, generous corner radii (`16–28 px`), and tactile press feedback (`+2 px` micro-nudge & crisp rings).
4. **Pocket Ergonomics**: Every interactive control targets a `48 px` touch box (`SHELF_TOUCH_MIN`, floor `44 px`), respects global edge-gesture safe zones, shields typing via an IME-first bottom-edge guard, and keeps precision readouts above the finger via floating loupes.

---

## 2. Color Tokens (`src/shelf_theme.h`)

### 2.1 Light Studio Palette ("Acoustic Daylight Studio")

#### Surfaces & Neutrals

| Token Macro | Hex | Role |
| :--- | :--- | :--- |
| `SHELF_COL_CANVAS` | `#F8F7F4` | Warm Alabaster default page canvas |
| `SHELF_COL_WALLPAPER_BASE` | `#EFECE6` | Home launcher Warm Stone backdrop |
| `SHELF_COL_WALLPAPER_RING` | `#E4DFD6` | Subtle architectural acoustic ring |
| `SHELF_COL_SURFACE_CARD` | `#FFFFFF` | Elevated porcelain cards, dock, keycaps |
| `SHELF_COL_SURFACE_LOW` | `#F2F0EC` | Segmented wells, inset icon circles, pressed light cards |
| `SHELF_COL_SURFACE_CONTAINER` | `#EAE7E1` | Search bar, modal Cancel button, IME deck, disabled sliders |
| `SHELF_COL_SURFACE_HIGH` | `#DFDBD3` | Pressed tonal containers, slider & switch off-state tracks |
| `SHELF_COL_SCRIM` | `#141312` | Modal & bottom-sheet backdrop (`opa = 145`) |

#### Ink, Outlines & High-Contrast Pill

| Token Macro | Hex | Role |
| :--- | :--- | :--- |
| `SHELF_COL_ON_SURFACE` | `#181715` | Warm Obsidian primary ink |
| `SHELF_COL_ON_SURFACE_VARIANT` | `#57534E` | Warm Slate secondary text & icons |
| `SHELF_COL_ON_SURFACE_MUTED` | `#87827A` | Placeholders, timestamps, captions, disabled labels |
| `SHELF_COL_OUTLINE` | `#CBC6BC` | Outlined buttons, inactive page dots, switch off borders |
| `SHELF_COL_OUTLINE_SUBTLE` | `#E5E1D9` | `1 px` crisp card hairlines & list dividers |
| `SHELF_COL_INK_PILL` | `#1E1D1B` | High-contrast active tab pill, global toast, dark CTA |
| `SHELF_COL_ON_INK_PILL` | `#F8F7F4` | Text/icon on `SHELF_COL_INK_PILL` |

#### Brand, Semantic & Pre-Mixed Selection Row Tints

| Token Macro | Hex | Role |
| :--- | :--- | :--- |
| `SHELF_COL_PRIMARY` | `#C84B31` | **Acoustic Terracotta** primary brand accent |
| `SHELF_COL_PRIMARY_PRESSED` | `#A83B24` | Pressed primary fill |
| `SHELF_COL_ON_PRIMARY` | `#FFFFFF` | Foreground on primary fill |
| `SHELF_COL_PRIMARY_CONTAINER` | `#FCEAE5` | Active nav pill, selected chips, tonal CTA |
| `SHELF_COL_ON_PRIMARY_CONTAINER` | `#6E2112` | Text/icon on primary container |
| `SHELF_COL_SECONDARY` | `#2A7B6F` | **Acoustic Teal** (Wi-Fi / Bluetooth / USB DAC / secondary ops) |
| `SHELF_COL_ON_SECONDARY` | `#FFFFFF` | Foreground on secondary fill |
| `SHELF_COL_SECONDARY_CONTAINER` | `#E2F2EF` | Tonal secondary container |
| `SHELF_COL_ON_SECONDARY_CONT` | `#13443D` | Text/icon on secondary container |
| `SHELF_COL_SUCCESS` / `_CONTAINER` | `#237A57` / `#E2F3EC` | Positive status & badges |
| `SHELF_COL_WARNING` / `_CONTAINER` | `#B96B12` / `#FDF0DF` | Cautions & volume-cap warnings |
| `SHELF_COL_ERROR` / `_CONTAINER` / `ON_ERROR_CONTAINER` | `#C62828` / `#FDE8E8` / `#7A1616` | Destructive actions & errors |
| `SHELF_COL_ROW_SEL_WARM` | `#FDF2EE` | Pre-mixed opaque Terracotta selection row tint (`LV_OPA_COVER`) |
| `SHELF_COL_ROW_SEL_TEAL` | `#ECF6F4` | Pre-mixed opaque Acoustic Teal selection row tint (`LV_OPA_COVER`) |
| `SHELF_COL_ROW_SEL_STONE` | `#F1EFEA` | Pre-mixed opaque Warm Stone selection row tint (`LV_OPA_COVER`) |

#### Editorial Category Tonal Pairs (Settings & File-Type Badges)

| Category | Foreground Macro & Hex | Background Macro & Hex |
| :--- | :--- | :--- |
| Audio | `SHELF_COL_CAT_AUDIO_FG` `#C84B31` | `SHELF_COL_CAT_AUDIO_BG` `#FCEAE5` |
| Music | `SHELF_COL_CAT_MUSIC_FG` `#C23B58` | `SHELF_COL_CAT_MUSIC_BG` `#FCE7EC` |
| Connectivity | `SHELF_COL_CAT_CONNECT_FG` `#2A7B6F` | `SHELF_COL_CAT_CONNECT_BG` `#E2F2EF` |
| System | `SHELF_COL_CAT_SYSTEM_FG` `#4A5568` | `SHELF_COL_CAT_SYSTEM_BG` `#EAEFF5` |
| Files | `SHELF_COL_CAT_FILES_FG` `#B47418` | `SHELF_COL_CAT_FILES_BG` `#FAF0DE` |
| Media | `SHELF_COL_CAT_MEDIA_FG` `#B8522E` | `SHELF_COL_CAT_MEDIA_BG` `#FAEBE5` |

---

### 2.2 Warm Obsidian Immersion Palette

| Token Macro | Hex | Role |
| :--- | :--- | :--- |
| `SHELF_DARK_CANVAS` | `#141312` | Solid Warm Obsidian backdrop (zero banding) |
| `SHELF_DARK_SURFACE_LOW` | `#1D1B19` | Dark cards, lyrics panel, EXIF bottom sheet |
| `SHELF_DARK_SURFACE` | `#272522` | Dark buttons, transport controls |
| `SHELF_DARK_SURFACE_HIGH` | `#35322E` | Pressed dark buttons, dark slider track |
| `SHELF_DARK_ON_SURFACE` | `#F5F3EF` | Warm Ivory primary text & icons |
| `SHELF_DARK_ON_VARIANT` | `#ABA59C` | Secondary dark metadata |
| `SHELF_DARK_ON_MUTED` | `#736E67` | Inactive lyrics, hints, subtle labels |
| `SHELF_DARK_OUTLINE` | `#3A3632` | `1 px` crisp dark hairline & dividers |
| `SHELF_DARK_PRIMARY` | `#E86348` | Luminous Terracotta accent on dark |
| `SHELF_DARK_PRIMARY_CONTAINER` | `#3D231C` | Active dark tonal pill |
| `HOME_INDICATOR_DARK` (`shelf_ui.c`) | `#F5F3EE` | Home pill color over dark immersion views |

Structured runtime descriptors `g_shelf_palette_light` and `g_shelf_palette_dark` (`shelf_palette_t`) expose reference palettes, while `shelf_theme_active()` returns the live active palette (`SHELF_COL_*` macros expand to `shelf_theme_active()->...`). `shelf_color_mix_hex(fg, bg, fg_pct)` computes opaque pre-mixed RGB colors at runtime without alpha compositing.

### 2.3 Runtime Theme Engine: 4 Presets, 5 Accents & `theme.cfg` (v3.0)

| Preset (`preset=`) | Title | Mode | Canvas | Surface Card | Primary Ink | Drawer Blur Tint |
| :--- | :--- | :---: | :--- | :--- | :--- | :--- |
| `daylight` | Acoustic Daylight | Light | `#F8F7F4` | `#FFFFFF` | `#181715` | `#F5F3EE` (`76%`, darken `0%`) |
| `obsidian` | Obsidian Night | Dark | `#121110` | `#1C1A18` | `#F4F1EB` | `#141312` (`68%`, darken `30%`) |
| `studio` | Deep Studio | Dark | `#0F1619` | `#172226` | `#ECF2F4` | `#0F1619` (`70%`, darken `28%`) |
| `paper` | Warm Paper | Light | `#F4EDE0` | `#FBF7EF` | `#241E16` | `#EFE7D8` (`76%`, darken `0%`) |

**5 Curated Accents (`accent=`)**: `terracotta` (`#C84B31` light / `#E8684C` dark), `teal` (`#2A7B6F` / `#42A899`), `amber` (`#B87314` / `#E39C38`), `indigo` (`#3E5C9A` / `#6B8FD6`), and `sage` (`#4A7C59` / `#6EA87F`).

**TF-Card User Overrides (`/opt/shelf/theme.cfg`)**: Any subset of `preset`, `accent`, `is_dark`, `canvas`, `wallpaper_base`, `wallpaper_ring`, `surface_card`, `surface_low`, `surface_container`, `surface_high`, `on_surface`, `on_surface_variant`, `on_surface_muted`, `primary`, `secondary`, `outline`, `outline_subtle`, `blur_tint_rgb`, `blur_tint_pct`, and `blur_darken_pct` can be overridden. Calling `shelf_theme_apply()` rebuilds dependent container/row tints, rebinds all static `g_shelf_styles` in place (zero heap allocations), increments `shelf_theme_generation()`, and notifies registered listeners via `shelf_svc_notify_theme_changed()`.

---

## 3. Typography, Spacing Grid & Safe Zones

### 3.1 Typography Scale

All sizes share a single read-only `mmap` of `assets/fonts/ui.ttf` (`g_font_12`..`g_font_72`) with safe fallback chains defined in `src/shelf_theme.h`:

| Role Macro | Backing Font | Size | Shared Style (`g_shelf_styles`) | Typical Usage |
| :--- | :--- | :---: | :--- | :--- |
| `SHELF_FONT_HERO` | `g_font_72` | 72 px | — | Lockscreen & Clock hero time |
| `SHELF_FONT_DISPLAY` | `g_font_48` | 48 px | `txt_display` | Root page large display title (`y=52`), Calculator result |
| `SHELF_FONT_METRIC` | `g_font_40` | 40 px | — | Large numeric metrics, stopwatch/timer readout |
| `SHELF_FONT_TITLE_LG` | `g_font_30` | 30 px | `txt_title_lg` | Section headings, A–Z scrub bubble letter |
| `SHELF_FONT_TITLE_MD` | `g_font_24` | 24 px | `txt_title_md` | Subpage titles, dialog/sheet titles, rollers |
| `SHELF_FONT_BODY_LG` | `g_font_18` | 18 px | `txt_body_lg` / `txt_dark_primary` | List row titles, search input, primary buttons |
| `SHELF_FONT_BODY` | `g_font_14` | 14 px | `txt_body` / `txt_variant` / `txt_dark_muted` | Standard body text, list subtitles, values, chips |
| `SHELF_FONT_CAPTION` | `g_font_12` | 12 px | `txt_caption` | Badges, bottom-nav labels, timestamps, A–Z index strip |

### 3.2 Spacing, Radii & Layout Grid

| Category | Constants | Values |
| :--- | :--- | :--- |
| **4/8 px Spacing Scale** | `SHELF_SPACE_{XXS,XS,SM,MD,LG,XL,XXL}` | `4`, `8`, `12`, `16`, `20`, `24`, `32` px |
| **Viewport & Content** | `SHELF_W`, `SHELF_H`, `SHELF_MARGIN_X`, `SHELF_CONTENT_W` | `480`, `800`, `20`, `440` px |
| **Touch Target** | `SHELF_TOUCH_MIN` | `48` px (absolute floor `44` px) |
| **Corner Radii** | `SHELF_RAD_{XS,SM,MD,LG,XL,XXL,PILL}` | `8`, `12`, `16`, `20`, `24`, `28`, `9999` px |
| **Header Anchors** | `SHELF_HDR_LARGE_TITLE_Y`, `SHELF_HDR_SUB_Y`, `SHELF_HDR_SUB_CONTENT_Y` | `52`, `36`, `116` px (`124` px with subtitle) |

### 3.3 480×800 Viewport Safe Zones

```mermaid
flowchart TD
    Z1["y = 0..44 | Status Bar (SHELF_STATUS_BAR_H=44) — Top pull-down gesture y < 36 (EDGE_TOP_MAX_Y)"]
    Z2["y = 36..116 | Page Header (Root Display Title y=52 / Subpage Back Button y=36, Content Top y=116)"]
    Z3["y = 116..670 | Primary App Content Area (x = 20..460, SHELF_CONTENT_W = 440; Input Dialog y = 112..336 clears 438px IME)"]
    Z4["y = 674..750 | Optional Floating Bottom Nav Pill (x=16, w=448, h=76, r=38) — Interactive Content Floor y <= 754 (SHELF_HOME_SAFE_Y)"]
    Z5["y = 756..800 | System Home Indicator Hit Strip (SHELF_HOME_HIT_Y=756, Visual Pill y=784, Swipe-Up Edge y > 748)"]

    Z1 --> Z2 --> Z3 --> Z4 --> Z5
```

> **Rule**: Never place clickable app controls below `y = 754` (`SHELF_HOME_SAFE_Y`). The bottom strip `y = 756..800` belongs to the system Home indicator (`EDGE_BOTTOM_DRAG_Y = 770` with IME-first guard), `y < 36` (`EDGE_TOP_MAX_Y`) triggers the global `indev->read_cb` Control Center pull-down from inside every app, and `y = 52..106` hosts the transient single-instance Global Volume HUD (`312×54`).

---

## 4. RGB565 Hardware Craft Rules

Because the HiBy R1 panel displays 16-bit RGB565 (5-bit Red, 6-bit Green, 5-bit Blue) driven purely by software rendering, the following five hardware rules are **mandatory** across all UI code:

1. **Zero Vertical Gradients (`LV_GRAD_DIR_NONE`)**: Smooth vertical gradients over neutral tones (warm stone, dark obsidian) exhibit glaring stair-step color bands on 5/6-bit channels. Always use flat solid surfaces (`#EFECE6`, `#F8F7F4`, `#141312`) paired with `1 px` borders.
2. **Pre-Mixed Opaque Selection Row Tints (`LV_OPA_COVER`)**: Inside rounded Porcelain cards (`radius = 24`, `clip_corner = true`), placing a semi-transparent colored row creates a visible horizontal color seam at `y = 24` in LVGL's RGB565 corner-clip compositor. Always paint selected rows with `LV_OPA_COVER` using the pre-mixed opaque tokens `SHELF_COL_ROW_SEL_WARM` (`#FDF2EE`), `SHELF_COL_ROW_SEL_TEAL` (`#ECF6F4`), or `SHELF_COL_ROW_SEL_STONE` (`#F1EFEA`), or compute blends via `shelf_color_mix_hex()`.
3. **4×4 Bayer Ordered Dithering for Photos & Covers**: All JPEG/PNG/BMP artwork must pass through `shelf_image_decode_fit()` or `shelf_image_decode_cover()` (`src/shelf_image.c`), which applies 4×4 Bayer ordered dithering (`rgb888_to_rgb565_dither()`) before RGB565 quantization to eliminate sky/skin posterization.
4. **Keep `LV_DRAW_SW_SUPPORT_RGB565A8` Enabled**: In `lv_conf.h`, `LV_DRAW_SW_SUPPORT_RGB565A8` must stay `1`. LVGL 9.5's software renderer requires this format internally whenever scaling or transforming RGB565 cover bitmaps.
5. **Zero Drop-Shadows (`shadow_width = 0`)**: Every style in `shelf_theme.c` explicitly zeros `shadow_width` and `outline_width`. Use `1 px` `SHELF_COL_OUTLINE_SUBTLE` (`#E5E1D9`) borders on light surfaces and `SHELF_DARK_OUTLINE` (`#3A3632`) on dark surfaces instead.

---

## 5. `shelf_ui_kit.h` Component Reference & Code Patterns

All UI modules should build screens from `src/shelf_ui_kit.h` and `g_shelf_styles` rather than hand-styling raw LVGL objects.

### 5.1 Core Primitives & Headers

| API | Description |
| :--- | :--- |
| `shelf_ui_apply_page(parent, dark)` / `shelf_ui_page_create(parent, dark)` | Applies `page_light` (`#F8F7F4`) or `page_dark` (`#141312`) and clears scroll flags |
| `shelf_ui_box(parent, x, y, w, h)` | Zero-style clean container (`bg_opa=TRANSP`, `pad=0`, `border=0`, non-scrollable) |
| `shelf_ui_label(parent, text, font, color)` | Styled non-clickable label with exact font & hex color |
| `shelf_ui_divider(parent, x, y, w, dark)` | `1 px` crisp hairline using `divider_light` / `divider_dark` |
| `shelf_ui_icon(parent, name, x, y, size, color)` | Loads `assets/icons/<name>.png` (48 px white PNG) scaled to `size` and recolored |
| `shelf_ui_scroll_col(parent, x, y, w, h)` | Vertical scroll container with hidden scrollbar & zero padding |
| `shelf_ui_header_large(...)` | Root page `48 px` display title (`y=52`) + optional subtitle & right action pill |
| `shelf_ui_header_sub(...)` | Subpage `48×48` back circle (`y=36`) + `24 px` title + optional subtitle |
| `shelf_ui_home_indicator(...)` | System Home bar hit area (`y=756..800`) + visual indicator pill (`y=784`) |

### 5.2 Navigation, Cards & List Rows

| API / Type | Description |
| :--- | :--- |
| `shelf_ui_seg_tabs_create()` / `shelf_ui_seg_tabs_set_active()` | Up to 5-tab segmented control with animated sliding active pill (`160 ms`, `dark_pill=true` uses `INK_PILL`, `false` uses Porcelain) |
| `shelf_ui_bottom_nav_create()` / `shelf_ui_bottom_nav_set_active()` | Floating porcelain pill at `x=16, y=674..750, w=448, h=76, r=38` (up to 4 tabs, clears `y=756` home strip) |
| `shelf_ui_card_group(parent, y, h)` / `shelf_ui_card_create(parent, x, y, w, h)` | Porcelain card (`r=24`, `1 px` `#E5E1D9` border, `clip_corner=true`) |
| `shelf_ui_list_row(...)` | Standardized list row with optional `40×40` tonal circular icon badge, title, subtitle, right-aligned value, chevron, press state, and inset divider |
| `shelf_ui_section_header(parent, y, w, text)` | Acoustic Terracotta section letter/label with extending hairline divider |
| `shelf_ui_empty_state(parent, y, icon, title, hint)` | Centered `72×72` icon medallion + title + wrapped hint text |

### 5.3 Interactive Controls

- **Tactile Switch (`shelf_switch_t`)**: `shelf_ui_switch_create()` builds a `56×48` touch box containing a `52×30` pill track and `22×22` sliding thumb. Call `shelf_ui_switch_set(&sw, new_val, true)` inside your click callback to animate (`120 ms`).
- **Buttons (`shelf_ui_button`)**: Supports 8 variants via `shelf_btn_variant_t`: `SHELF_BTN_FILLED`, `SHELF_BTN_TONAL`, `SHELF_BTN_SECONDARY`, `SHELF_BTN_OUTLINED`, `SHELF_BTN_DESTRUCTIVE`, `SHELF_BTN_ICON_CIRCLE`, `SHELF_BTN_ICON_TONAL`, `SHELF_BTN_ICON_DARK`. Automatically centers icon-only, text-only, or flex icon+text layouts.
- **Chips & Disabled State**: `shelf_ui_chip()` + `shelf_ui_chip_set_selected()`. Call `shelf_ui_set_disabled(obj, true)` to recursively apply `LV_STATE_DISABLED` across containers, sliders (muting track/indicator/knob cleanly), labels, and icons—then pass `false` to restore active colors losslessly.
- **Four Slider Variants (`shelf_slider_kind_t`)**:
  - `SHELF_SLIDER_PRECISION`: `8 px` horizontal track + `24 px` white thumb with `3 px` accent ring (`ext_click_area` expands touch height).
  - `SHELF_SLIDER_BIPOLAR`: Symmetrical horizontal slider centered at `0` (`LV_SLIDER_MODE_SYMMETRICAL`).
  - `SHELF_SLIDER_PILL`: `52 px` thick capsule slider with transparent knob (Control Center brightness/volume).
  - `SHELF_SLIDER_VERTICAL_EQ`: `6 px` vertical studio rail + symmetrical bipolar fill + `24×12` solid cap.
  - Pair bipolar sliders with `shelf_ui_slider_snap_zero(v, threshold)` for tactile center-zero detents (e.g., ±2 dB or ±5 MSEB snap).
- **Search Bar (`shelf_ui_search_bar`)**: `440×52` pill `lv_textarea` (`r=26`), auto-attached to `shelf_ime_attach()`, with a left search icon and an auto-toggled right `36×36` clear button (`ext_click_area=4` → `44×44` hit pad).
- **Badges & Rollers**: `shelf_ui_badge(parent, text, bg, fg)` and `shelf_ui_style_roller(roller)`.

### 5.4 A–Z / `#` & CJK Pinyin Fast-Scrubber (`shelf_index_bar_t`)

- `shelf_ui_index_bar_create()` pins a `36 px`-wide right-edge touch strip (`x = 444..480`) displaying `A`–`Z` + `#` and a `64×64` floating Acoustic Terracotta scrub bubble while dragging.
- `shelf_ui_index_bar_set_mask()` dims unpopulated buckets using a 27-bit mask (`bit 0 = 'A' .. bit 25 = 'Z', bit 26 = '#'`).
- `shelf_pinyin_initial(const char * utf8)` classifies ASCII, Latin-1 accented letters, fullwidth Latin, and CJK Unified Ideographs (`U+4E00..U+9FA5` via the static zero-heap lookup table `src/shelf_pinyin_lut.inc`) into `'A'..'Z'` or `'#'`.

### 5.5 Dialogs, Bottom Sheets & Animation Choreography

- `shelf_ui_confirm_dialog()`: Centered `392×224` Porcelain card over `g_shelf_styles.scrim` (`opa 145`) with a distinct Warm Stone (`SHELF_BTN_SECONDARY`) Cancel button and `FILLED` or `DESTRUCTIVE` Confirm button.
- `shelf_ui_input_dialog()`: Upper-viewport `408×224` card anchored at `y = 112` so the input box and action buttons remain completely visible above the `438 px` IME keyboard.
- `shelf_ui_bottom_sheet()`: Full-width rounded sheet (`r = 28`, light or dark) with grab handle, title/subtitle, close button, and smooth `shelf_anim_sheet_enter()` entrance.
- **Duration & Curve Constants**: `SHELF_ANIM_MICRO_MS` (`120 ms` switch thumb / loupe fade), `SHELF_ANIM_TAB_MS` / `SHELF_ANIM_COLLAPSE_MS` (`160 ms`), `SHELF_ANIM_SLIDE_MS` (`180 ms` directional tab slide & Push/Pop), `SHELF_ANIM_SHEET_MS` (`210 ms` drawers/sheets/IME), `SHELF_ANIM_SPRING_MS` / `SHELF_ANIM_ZOOM_MS` (`240 ms` Q-spring settle & app zoom). Curves (`shelf_anim_curve_t`): `SHELF_CURVE_EASE_OUT`, `SHELF_CURVE_EASE_IN_OUT`, `SHELF_CURVE_SPRING` (~8% overshoot), and `SHELF_CURVE_SPRING_SOFT` (~4% bezier3 settle).

### 5.6 v3.0 Motion Physics, Collapsible Chrome, Swipe-Deck & Precision Loupes

- **Directional Tab Slides & Push/Pop**: `shelf_anim_page_slide()`, `shelf_anim_push_in()`, and `shelf_anim_pop_out()` animate incoming views via `translate_x` (default `120 px` crisp travel) with zero full-screen alpha-layer overhead; `shelf_anim_slider_to()` powers motorized EQ reset animations.
- **Collapsible Floating Headers (`shelf_collapsible_header_t`)**: `shelf_ui_collapsible_init()` links a scrollable viewport with its large header and floating search/breadcrumb bar, tucking the title smoothly, pinning a crisp top apron + hairline, and offering tap-top-to-scroll-to-top with an integer dirty-guard (`last_offset`) that does zero work once pinned.
- **Interactive Swipe-Deck (`shelf_swipe_deck_t`)**: `shelf_ui_swipe_deck_attach()` adds horizontal drag with integer rubber-banding (`shelf_motion_rubber_band()`) and axis locking (`shelf_motion_lock_axis()`), revealing a behind-card frosted-glass Next/Prev preview (`SHELF_SWIPE_STYLE_GLASS_LIGHT` / `GLASS_DARK` / `DISMISS`) across Music Hero, Mini-Player, WPS, Control Center, and Lockscreen.
- **Finger-Safe Floating Loupes (`shelf_drag_bubble_t`)**: `shelf_ui_drag_bubble_init()` renders compact readout capsules (`SHELF_BUBBLE_VALUE` for GEQ/PEQ/MSEB dB, WPS seek time, volume/brightness) and `48×56` Porcelain keycap popups (`SHELF_BUBBLE_KEYCAP` for 3-inch IME) anchored safely above the fingertip.
- **Tactile Micro-Feedback**: `shelf_ui_add_tactile()` applies zero-alloc pressed states (`SHELF_TACTILE_NUDGE`, `SHELF_TACTILE_ICON_RING`, `SHELF_TACTILE_PULSE_LIGHT`, `SHELF_TACTILE_PULSE_DARK`).

### 5.7 Idiomatic C Component Pattern

```c
#include "shelf_ui_kit.h"

static shelf_switch_t g_sw;
static lv_obj_t * g_gain_slider;

static void on_gain_changed(lv_event_t * e)
{
    lv_obj_t * s = lv_event_get_target_obj(e);
    int32_t v = shelf_ui_slider_snap_zero(lv_slider_get_value(s), 1);
    if (v != lv_slider_get_value(s)) lv_slider_set_value(s, v, LV_ANIM_OFF);
    /* apply gain v */
}

static void on_toggle(lv_event_t * e)
{
    (void) e;
    bool next = !shelf_ui_switch_get(&g_sw);
    shelf_ui_switch_set(&g_sw, next, true);
    shelf_ui_set_disabled(g_gain_slider, !next);
}

static void build_settings_card(lv_obj_t * parent)
{
    shelf_ui_apply_page(parent, false);
    shelf_ui_header_sub(parent, "均衡器", "10 段图形均衡", on_back_cb, NULL);

    lv_obj_t * card = shelf_ui_card_group(parent, SHELF_HDR_SUB_CONTENT_Y + 8, 152);
    shelf_ui_list_row(card, 0, 72, false,
                      "graphic_eq", SHELF_COL_CAT_AUDIO_BG, SHELF_COL_CAT_AUDIO_FG,
                      "启用均衡", "开启后实时生效", NULL, false, NULL, NULL);
    shelf_ui_switch_create(&g_sw, card, SHELF_CONTENT_W - 72, 12,
                           true, SHELF_COL_PRIMARY, on_toggle, NULL);

    g_gain_slider = shelf_ui_slider(card, 20, 88, SHELF_CONTENT_W - 40, 48,
                                    SHELF_SLIDER_BIPOLAR, -12, 12, 0,
                                    SHELF_COL_PRIMARY, on_gain_changed, NULL);
}
```

---

**Related Documentation**: [System Architecture](ARCHITECTURE.md) · [Development Guide](DEVELOPMENT.md)
