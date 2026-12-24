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
/* Extracts the first complete UTF-8 glyph (skipping leading whitespace) into out.
 * Returns byte length written (0 if s is NULL/empty/whitespace). Always NUL-terminates. */
size_t     shelf_utf8_first_char(const char * s, char * out, size_t out_sz);

/* ---------------- 2. Standardized Headers & Home Bar ---------------- */
typedef struct {
    lv_obj_t * title;
    lv_obj_t * subtitle;
    lv_obj_t * action_btn;
    lv_obj_t * box;                 /* Transparent container wrapping large header elements */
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
    lv_obj_t * indicator;           /* Single sliding active pill behind the hit slots */
    int        slot_w;
    int        pill_w;
} shelf_bottom_nav_t;

/* Floating porcelain bar at y=674..750 (clears y=756 home-bar hit strip).
 * Item click fires on_select(LV_EVENT_SHORT_CLICKED) with user_data = (void *)(intptr_t)index. */
void shelf_ui_bottom_nav_create(shelf_bottom_nav_t * out, lv_obj_t * parent,
                                const char * const * icons, const char * const * labels,
                                int count, int initial, lv_event_cb_t on_select);
void shelf_ui_bottom_nav_set_active_ex(shelf_bottom_nav_t * nav, int index, bool animate);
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
lv_obj_t * shelf_ui_search_container(lv_obj_t * search_ta);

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
void shelf_ui_index_bar_set_bounds(shelf_index_bar_t * bar, int y, int h);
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

/* ---------------- 7. Fluid Choreography, Spring Physics & Motion Helpers ---------------- */
#define SHELF_ANIM_MICRO_MS     120  /* Switch thumb, loupe bubble fade */
#define SHELF_ANIM_TAB_MS       160  /* Legacy fade / quick settle */
#define SHELF_ANIM_COLLAPSE_MS  160  /* Collapsible header reset / scroll-to-top */
#define SHELF_ANIM_SLIDE_MS     180  /* Directional tab slide & Push/Pop */
#define SHELF_ANIM_SHEET_MS     210  /* Drawer, bottom sheet, IME deck */
#define SHELF_ANIM_SPRING_MS    240  /* Q-tan overshoot spring-back & spring-in */
#define SHELF_ANIM_ZOOM_MS      240  /* App launch/dismiss zoom */

typedef enum {
    SHELF_CURVE_EASE_OUT = 0,        /* lv_anim_path_ease_out */
    SHELF_CURVE_EASE_IN_OUT,         /* lv_anim_path_ease_in_out */
    SHELF_CURVE_SPRING,              /* lv_anim_path_overshoot (~8% spring bounce) */
    SHELF_CURVE_SPRING_SOFT,         /* custom bezier3 (0.28, 1.18, 0.60, 1.06) subtle ~4% settle */
} shelf_anim_curve_t;

void shelf_anim_move_x(lv_obj_t * obj, int32_t to_x, uint32_t ms, lv_anim_completed_cb_t done);
void shelf_anim_move_y(lv_obj_t * obj, int32_t to_y, uint32_t ms, lv_anim_completed_cb_t done);
void shelf_anim_move_x_ex(lv_obj_t * obj, int32_t to_x, uint32_t ms,
                          shelf_anim_curve_t curve, lv_anim_completed_cb_t done);
void shelf_anim_move_y_ex(lv_obj_t * obj, int32_t to_y, uint32_t ms,
                          shelf_anim_curve_t curve, lv_anim_completed_cb_t done);
void shelf_anim_translate_x(lv_obj_t * obj, int32_t from_dx, int32_t to_dx, uint32_t ms,
                            shelf_anim_curve_t curve, lv_anim_completed_cb_t done);
void shelf_anim_translate_y(lv_obj_t * obj, int32_t from_dy, int32_t to_dy, uint32_t ms,
                            shelf_anim_curve_t curve, lv_anim_completed_cb_t done);
void shelf_anim_spring_x(lv_obj_t * obj, int32_t to_x, lv_anim_completed_cb_t done);
void shelf_anim_spring_y(lv_obj_t * obj, int32_t to_y, lv_anim_completed_cb_t done);
void shelf_anim_spring_reset(lv_obj_t * obj, lv_anim_completed_cb_t done);
void shelf_anim_slider_to(lv_obj_t * slider, int32_t target, uint32_t ms, shelf_anim_curve_t curve);
void shelf_anim_arc_to(lv_obj_t * arc, int32_t target, uint32_t ms);
void shelf_anim_cancel(lv_obj_t * obj);
void shelf_anim_opa(lv_obj_t * obj, lv_opa_t from, lv_opa_t to, uint32_t ms, lv_anim_completed_cb_t done);
void shelf_anim_page_fade(lv_obj_t * page);
void shelf_anim_sheet_enter(lv_obj_t * card, int32_t from_y, int32_t to_y);

/* Directional sibling tab slide & Push/Pop via translate_x (0 full-screen alpha layer!):
 * dir=+1: next tab (slides from +dist -> 0); dir=-1: prev tab (-dist -> 0).
 * dist<=0 defaults to 120px (crisp MIPS32 partial-slide travel). */
void shelf_anim_page_slide(lv_obj_t * incoming, int dir, int32_t dist);
void shelf_anim_slide_out(lv_obj_t * outgoing, int dir, int32_t dist, lv_anim_completed_cb_t done);
void shelf_anim_push_in(lv_obj_t * incoming);
void shelf_anim_pop_out(lv_obj_t * incoming);

/* Pure integer gesture math shared by horizontal & vertical drags (0 float) */
int32_t shelf_motion_rubber_band(int32_t delta, int32_t linear_zone, int32_t max_px);
bool    shelf_motion_lock_axis(int32_t dx, int32_t dy, int32_t deadzone_px, int * out_axis);

/* ---------------- 8. Collapsible Header + Floating Chrome ---------------- */
typedef struct shelf_collapsible_header shelf_collapsible_header_t;
typedef void (*shelf_collapse_cb_t)(shelf_collapsible_header_t * ctrl,
                                    int32_t progress_1000, bool pinned, void * user_data);

struct shelf_collapsible_header {
    lv_obj_t *          scroll;
    lv_obj_t *          header;
    lv_obj_t *          floating_bar;
    lv_obj_t *          backdrop;         /* Opaque canvas top apron behind pinned bar */
    lv_obj_t *          hairline;         /* 1px OUTLINE_SUBTLE / DARK_OUTLINE cue */
    lv_obj_t *          tap_top_zone;     /* Pinned top strip -> smooth scroll_to_y(0) */
    int32_t             collapse_px;
    int32_t             last_offset;      /* Integer dirty-guard -> 0 work past collapse_px */
    bool                pinned;
    bool                dark;
    bool                use_pinned_rim;
    shelf_collapse_cb_t on_change;
    void *              user_data;
};

typedef struct {
    lv_obj_t *          parent;
    lv_obj_t *          scroll;           /* Caller mounts at expanded bounds w/ pad_top = initial Y! */
    lv_obj_t *          header;           /* hdr.box or custom top_hdr */
    lv_obj_t *          floating_bar;     /* shelf_ui_search_container(ta), crumb bar, or NULL */
    int32_t             collapse_px;      /* e.g. bar_y - 12 (default 108 if <=0) */
    int32_t             pinned_apron_h;   /* e.g. 74 (0 = auto) */
    bool                dark;
    bool                use_pinned_rim;
    bool                tap_top_to_scroll;
    shelf_collapse_cb_t on_change;
    void *              user_data;
} shelf_collapsible_cfg_t;

void shelf_ui_collapsible_init(shelf_collapsible_header_t * ctrl, const shelf_collapsible_cfg_t * cfg);
void shelf_ui_collapsible_reset(shelf_collapsible_header_t * ctrl, bool animate);
void shelf_ui_collapsible_sync(shelf_collapsible_header_t * ctrl);
void shelf_ui_collapsible_scroll_to_top(shelf_collapsible_header_t * ctrl);

/* ---------------- 9. Interactive Swipe-Deck & Frosted Peek-Glass Engine ---------------- */
typedef struct shelf_swipe_deck shelf_swipe_deck_t;

typedef struct {
    const char * badge;          /* "下一首" / "上一首" / "移除" */
    const char * title;
    const char * subtitle;       /* optional */
    const char * icon;           /* "skip_next", "skip_previous", "delete" */
    uint32_t     accent_color;   /* 0 = SHELF_COL_PRIMARY */
    bool         available;      /* false -> muted hint & refuses commit (spring bounce back) */
} shelf_swipe_peek_t;

typedef void (*shelf_swipe_peek_cb_t)(shelf_swipe_deck_t * deck, int dir,
                                      shelf_swipe_peek_t * out, void * user_data);
typedef void (*shelf_swipe_commit_cb_t)(shelf_swipe_deck_t * deck, int dir, void * user_data);

typedef enum {
    SHELF_SWIPE_STYLE_GLASS_LIGHT = 0,
    SHELF_SWIPE_STYLE_GLASS_DARK,
    SHELF_SWIPE_STYLE_DISMISS,
    SHELF_SWIPE_STYLE_MINIMAL,
} shelf_swipe_style_t;

typedef struct {
    lv_obj_t *              host;           /* Parent holding card & behind-card peek_card */
    lv_obj_t *              card;           /* Foreground card translated via translate_x */
    lv_obj_t *              scroll_parent;  /* Optional vertical scroll ancestor shielded on H-lock */
    shelf_swipe_style_t     style;
    bool                    allow_left;     /* dir=+1 (Next / Dismiss) */
    bool                    allow_right;    /* dir=-1 (Prev) */
    bool                    spring_in;      /* Spring new content in from opposite side after commit */
    bool                    compact;        /* Single/two-line layout for 58px Mini-Player */
    uint8_t                 threshold_pct;  /* Default 32% of card width if 0 */
    shelf_swipe_peek_cb_t   on_peek;        /* Fired once on H-lock / direction flip */
    shelf_swipe_commit_cb_t on_commit;      /* Fired after slide-out completes */
    void *                  user_data;
} shelf_swipe_cfg_t;

struct shelf_swipe_deck {
    shelf_swipe_cfg_t cfg;
    lv_obj_t *        peek_card;
    lv_obj_t *        peek_icon;
    lv_obj_t *        peek_badge;
    lv_obj_t *        peek_title;
    lv_obj_t *        peek_sub;
    lv_obj_t *        peek_bar;       /* 3px threshold progress cue */
    lv_point_t        press_pt;
    int32_t           lock_x;
    int32_t           card_w;
    int32_t           vis_dx;
    int8_t            state;          /* 0=idle 1=pending 2=active 3=yielded 4=committing */
    int8_t            dir;
    bool              peek_available;
    bool              ready_triggered;
    bool              consumed_click;
    uint32_t          accent_col;
};

void shelf_ui_swipe_deck_attach(shelf_swipe_deck_t * deck, const shelf_swipe_cfg_t * cfg);
void shelf_ui_swipe_deck_reset(shelf_swipe_deck_t * deck, bool animate);
bool shelf_ui_swipe_deck_is_active(const shelf_swipe_deck_t * deck);
bool shelf_ui_swipe_deck_consumed(const shelf_swipe_deck_t * deck);
void shelf_ui_swipe_deck_preview_offset(shelf_swipe_deck_t * deck, int32_t dx);

/* ---------------- 10. Floating Finger-Safe Value / Keycap Loupe ---------------- */
typedef enum {
    SHELF_BUBBLE_VALUE = 0,     /* Compact readout capsule (GEQ/PEQ/MSEB dB, WPS time, Vol/Bri) */
    SHELF_BUBBLE_KEYCAP,        /* 48x56 r=12 Porcelain keycap w/ 24px glyph (3" IME) */
} shelf_bubble_kind_t;

typedef struct {
    lv_obj_t *          box;
    lv_obj_t *          lbl;
    lv_obj_t *          sub_lbl;
    shelf_bubble_kind_t kind;
    int32_t             y_offset;  /* default 54px above anchor (62px for KEYCAP) */
    bool                visible;
    uint32_t            last_bg;
} shelf_drag_bubble_t;

void shelf_ui_drag_bubble_init(shelf_drag_bubble_t * b, lv_obj_t * parent,
                               shelf_bubble_kind_t kind, bool dark);
void shelf_ui_drag_bubble_show(shelf_drag_bubble_t * b, int32_t anchor_x, int32_t anchor_y,
                               const char * text, const char * sub_text, uint32_t accent_bg);
void shelf_ui_drag_bubble_show_for_obj(shelf_drag_bubble_t * b, lv_obj_t * target,
                                       const char * text, const char * sub_text, uint32_t accent_bg);
void shelf_ui_drag_bubble_hide(shelf_drag_bubble_t * b, bool animate);

/* ---------------- 11. Tactile Press Micro-Feedback Helper ---------------- */
typedef enum {
    SHELF_TACTILE_NONE = 0,
    SHELF_TACTILE_NUDGE,        /* +2px vertical press shift (buttons, chips, cards) */
    SHELF_TACTILE_ICON_RING,    /* +2px shift + crisp highlight ring (launcher/dock/icon btns) */
    SHELF_TACTILE_PULSE_LIGHT,  /* pressed_light + +1px shift (rows/tiles) */
    SHELF_TACTILE_PULSE_DARK,   /* pressed_dark + +1px shift (WPS/lockscreen controls) */
} shelf_tactile_kind_t;

void shelf_ui_add_tactile(lv_obj_t * obj, shelf_tactile_kind_t kind);

#endif /* SHELF_UI_KIT_H */
