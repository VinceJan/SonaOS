/* src/shelf_ui_kit.h — Shared Tactile Acoustic Component Kit (FROZEN PHASE 0 CONTRACT) */
#ifndef SHELF_UI_KIT_H
#define SHELF_UI_KIT_H

#include "shelf_theme.h"
#include "shelf_icon.h"
#include "shelf_ime.h"

/* ---------------- 1. Core Primitives ---------------- */
lv_obj_t * shelf_ui_box(lv_obj_t * parent, int x, int y, int w, int h);
lv_obj_t * shelf_ui_label(lv_obj_t * parent, const char * text, lv_font_t * font, uint32_t color);
lv_obj_t * shelf_ui_divider(lv_obj_t * parent, int x, int y, int w, bool dark);
lv_obj_t * shelf_ui_icon(lv_obj_t * parent, const char * name, int x, int y, int size, uint32_t color);
lv_obj_t * shelf_ui_scroll_col(lv_obj_t * parent, int x, int y, int w, int h);
void       shelf_ui_apply_page(lv_obj_t * parent, bool dark);
lv_obj_t * shelf_ui_page_create(lv_obj_t * parent, bool dark);

/* ---------------- 2. Standardized Headers & Home Bar ---------------- */
typedef struct {
    lv_obj_t * title;
    lv_obj_t * subtitle;
    lv_obj_t * action_btn;
} shelf_header_t;

shelf_header_t shelf_ui_header_large(lv_obj_t * parent, const char * title,
                                     const char * subtitle,
                                     const char * action_icon, const char * action_label,
                                     lv_event_cb_t action_cb, void * user_data);

shelf_header_t shelf_ui_header_sub(lv_obj_t * parent, const char * title,
                                   const char * subtitle,
                                   lv_event_cb_t back_cb, void * back_ud);

lv_obj_t * shelf_ui_home_indicator(lv_obj_t * parent, bool dark,
                                   lv_event_cb_t click_cb, lv_event_cb_t gesture_cb);

/* ---------------- 3. Navigation (Segmented Tabs & Floating Bottom Nav) ---------------- */
typedef struct {
    lv_obj_t * container;
    lv_obj_t * indicator;           /* Animated sliding active pill (minimal dirty-rect!) */
    lv_obj_t * items[5];
    lv_obj_t * labels[5];
    int        count;
    int        active;
    int        item_w;
    bool       dark_pill;           /* true = INK_PILL active, false = Porcelain card active */
} shelf_seg_tabs_t;

/* Tab click fires on_select(LV_EVENT_SHORT_CLICKED) with user_data = (void *)(intptr_t)index. */
void shelf_ui_seg_tabs_create(shelf_seg_tabs_t * out, lv_obj_t * parent,
                              int x, int y, int w, int h,
                              const char * const * labels, int count,
                              int initial, bool dark_pill,
                              lv_event_cb_t on_select);
void shelf_ui_seg_tabs_set_active(shelf_seg_tabs_t * tabs, int index, bool animate);

typedef struct {
    lv_obj_t * bar;
    lv_obj_t * pills[4];
    lv_obj_t * icons[4];
    lv_obj_t * labels[4];
    int        count;
    int        active;
} shelf_bottom_nav_t;

/* Floating porcelain bar at y=674..750 (clears y=756 home-bar hit strip).
 * Item click fires on_select(LV_EVENT_SHORT_CLICKED) with user_data = (void *)(intptr_t)index. */
void shelf_ui_bottom_nav_create(shelf_bottom_nav_t * out, lv_obj_t * parent,
                                const char * const * icons, const char * const * labels,
                                int count, int initial, lv_event_cb_t on_select);
void shelf_ui_bottom_nav_set_active(shelf_bottom_nav_t * nav, int index);

/* ---------------- 4. Controls (Real Switch, Buttons, Chips, Sliders, Search, Roller) ---------------- */
typedef struct {
    lv_obj_t * hit;                 /* 56x48 touch target */
    lv_obj_t * track;               /* 52x30 rounded pill */
    lv_obj_t * thumb;               /* 22x22 circle (slides smoothly on toggle) */
    bool       checked;
    uint32_t   on_color;
} shelf_switch_t;

/* Creates a tactile M3 switch. Tap fires on_toggle(LV_EVENT_SHORT_CLICKED, user_data).
 * Call shelf_ui_switch_set() from your handler to update state and animate the thumb. */
void shelf_ui_switch_create(shelf_switch_t * sw, lv_obj_t * parent,
                            int x, int y, bool checked, uint32_t on_color,
                            lv_event_cb_t on_toggle, void * user_data);
void shelf_ui_switch_set(shelf_switch_t * sw, bool checked, bool animate);
bool shelf_ui_switch_get(const shelf_switch_t * sw);

typedef enum {
    SHELF_BTN_FILLED = 0,
    SHELF_BTN_TONAL,
    SHELF_BTN_SECONDARY,
    SHELF_BTN_OUTLINED,
    SHELF_BTN_DESTRUCTIVE,
    SHELF_BTN_ICON_CIRCLE,
    SHELF_BTN_ICON_TONAL,
    SHELF_BTN_ICON_DARK,
} shelf_btn_variant_t;

lv_obj_t * shelf_ui_button(lv_obj_t * parent, int x, int y, int w, int h,
                           shelf_btn_variant_t variant,
                           const char * icon_name, const char * text,
                           lv_event_cb_t cb, void * user_data);

lv_obj_t * shelf_ui_chip(lv_obj_t * parent, int x, int y, int w, int h,
                         const char * text, bool selected,
                         lv_event_cb_t cb, void * user_data);
void       shelf_ui_chip_set_selected(lv_obj_t * chip, bool selected);
void       shelf_ui_set_disabled(lv_obj_t * obj, bool disabled);

typedef enum {
    SHELF_SLIDER_PRECISION = 0,     /* 8px track + 24px white thumb w/ 3px accent ring */
    SHELF_SLIDER_BIPOLAR,           /* LV_SLIDER_MODE_SYMMETRICAL from 0 center */
    SHELF_SLIDER_PILL,              /* 52px thick tactile capsule (Control Center) */
    SHELF_SLIDER_VERTICAL_EQ,       /* 6px studio vertical track + bipolar fill + 24x12 solid cap */
} shelf_slider_kind_t;

lv_obj_t * shelf_ui_slider(lv_obj_t * parent, int x, int y, int w, int h,
                           shelf_slider_kind_t kind, int min, int max, int value,
                           uint32_t accent, lv_event_cb_t on_change, void * user_data);
int32_t    shelf_ui_slider_snap_zero(int32_t v, int32_t threshold);

lv_obj_t * shelf_ui_search_bar(lv_obj_t * parent, int y, const char * placeholder,
                               int max_len, lv_event_cb_t on_change);

static inline lv_obj_t * shelf_ui_search_create(lv_obj_t * parent, int y,
                                                const char * placeholder,
                                                int max_len, lv_event_cb_t on_change)
{
    return shelf_ui_search_bar(parent, y, placeholder, max_len, on_change);
}

lv_obj_t * shelf_ui_badge(lv_obj_t * parent, const char * text, uint32_t bg, uint32_t fg);
void       shelf_ui_style_roller(lv_obj_t * roller);

/* ---------------- 5. A-Z / # Alphabet & Pinyin Fast-Scrubber (`shelf_index_bar`) ---------------- */
typedef void (*shelf_index_cb_t)(char letter, int slot_index, void * user_data);

typedef struct {
    lv_obj_t *       strip;         /* Hit strip pinned to right edge (x=444..480, w=36) */
    lv_obj_t *       letters[27];   /* 'A'..'Z' + '#' rendered in right 20px column */
    lv_obj_t *       bubble;        /* 64x64 floating Terracotta scrub indicator on active drag */
    lv_obj_t *       bubble_lbl;    /* 30px crisp white letter */
    uint32_t         active_mask;   /* Bitmask (bit 0='A'..25='Z', bit 26='#') of populated groups */
    int              current_slot;  /* Highlighted slot (-1 if none) */
    shelf_index_cb_t cb;
    void *           user_data;
} shelf_index_bar_t;

/* Creates right-edge A-Z/# scrubber + floating scrub bubble (parent = page root).
 * Caller must keep *bar alive for the lifetime of the strip widget. */
void shelf_ui_index_bar_create(shelf_index_bar_t * bar, lv_obj_t * parent,
                               int y, int h, shelf_index_cb_t cb, void * user_data);
void shelf_ui_index_bar_set_mask(shelf_index_bar_t * bar, uint32_t mask);
void shelf_ui_index_bar_set_current(shelf_index_bar_t * bar, char letter);
void shelf_ui_index_bar_set_visible(shelf_index_bar_t * bar, bool visible);

/* Lightweight zero-heap UTF-8 -> 'A'..'Z' or '#' initial classifier:
 * Handles ASCII, Latin-1 accented letters, and GB2312/CJK Pinyin initials (static LUT). */
char shelf_pinyin_initial(const char * utf8);
int  shelf_index_slot_for_char(char letter);  /* 'A'->0 .. 'Z'->25, '#'->26 */

/* ---------------- 6. Grouped Cards, List Rows, Empty States, Modals & Sheets ---------------- */
lv_obj_t * shelf_ui_card_group(lv_obj_t * parent, int y, int h);
lv_obj_t * shelf_ui_card_create(lv_obj_t * parent, int x, int y, int w, int h);

typedef struct {
    lv_obj_t * row;
    lv_obj_t * title;
    lv_obj_t * subtitle;
    lv_obj_t * value;
    lv_obj_t * trailing;
} shelf_row_t;

shelf_row_t shelf_ui_list_row(lv_obj_t * card, int y, int h, bool last,
                              const char * icon, uint32_t icon_bg, uint32_t icon_fg,
                              const char * title, const char * subtitle,
                              const char * value_text, bool show_chevron,
                              lv_event_cb_t cb, void * user_data);

static inline shelf_row_t shelf_ui_row_create(lv_obj_t * card, int y, int h, bool last,
                                              const char * icon, uint32_t icon_bg, uint32_t icon_fg,
                                              const char * title, const char * subtitle,
                                              const char * value_text, bool show_chevron,
                                              lv_event_cb_t cb, void * user_data)
{
    return shelf_ui_list_row(card, y, h, last, icon, icon_bg, icon_fg,
                             title, subtitle, value_text, show_chevron, cb, user_data);
}

lv_obj_t * shelf_ui_section_header(lv_obj_t * parent, int y, int w, const char * letter_or_title);
lv_obj_t * shelf_ui_empty_state(lv_obj_t * parent, int y, const char * icon,
                                const char * title, const char * hint);

lv_obj_t * shelf_ui_confirm_dialog(lv_obj_t * parent, const char * title, const char * body,
                                   const char * confirm_text, bool destructive,
                                   lv_event_cb_t on_confirm, lv_event_cb_t on_cancel, void * ud);

lv_obj_t * shelf_ui_input_dialog(lv_obj_t * parent, const char * title, const char * placeholder,
                                 const char * initial, int max_len, lv_obj_t ** out_ta,
                                 lv_event_cb_t on_confirm, lv_event_cb_t on_cancel, void * ud);

lv_obj_t * shelf_ui_bottom_sheet(lv_obj_t * parent, int sheet_h, bool dark,
                                 const char * title, const char * subtitle,
                                 lv_event_cb_t on_close, lv_obj_t ** out_card);

/* ---------------- 7. Fluid Choreography & Lightweight Animation Helpers ---------------- */
#define SHELF_ANIM_MICRO_MS     120  /* Switch thumb, scrub bubble fade */
#define SHELF_ANIM_TAB_MS       160  /* Segmented pill slide, page fade */
#define SHELF_ANIM_SHEET_MS     210  /* Drawer slide, bottom sheet, IME, floating appbar */
#define SHELF_ANIM_ZOOM_MS      240  /* App launch/dismiss zoom */

void shelf_anim_move_x(lv_obj_t * obj, int32_t to_x, uint32_t ms, lv_anim_completed_cb_t done);
void shelf_anim_move_y(lv_obj_t * obj, int32_t to_y, uint32_t ms, lv_anim_completed_cb_t done);
void shelf_anim_opa(lv_obj_t * obj, lv_opa_t from, lv_opa_t to, uint32_t ms, lv_anim_completed_cb_t done);
void shelf_anim_page_fade(lv_obj_t * page);
void shelf_anim_sheet_enter(lv_obj_t * card, int32_t from_y, int32_t to_y);

#endif /* SHELF_UI_KIT_H */
