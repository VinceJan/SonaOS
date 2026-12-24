#include "shelf_ui_kit.h"
#include "shelf_app_api.h"
#include "calculator_engine.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum {
    ACT_CLEAR = 0, ACT_PAREN, ACT_PERCENT, ACT_DIV,
    ACT_7,         ACT_8,     ACT_9,       ACT_MUL,
    ACT_4,         ACT_5,     ACT_6,       ACT_SUB,
    ACT_1,         ACT_2,     ACT_3,       ACT_ADD,
    ACT_0,         ACT_DOT,   ACT_DEL,     ACT_EQ,
    ACT_COUNT,
};

typedef enum {
    KEY_DIGIT = 0,
    KEY_UTIL,
    KEY_OP,
    KEY_EQ,
} calc_key_kind_t;

typedef struct {
    int action;
    calc_key_kind_t kind;
    const char * label;
    const char * icon;
} calc_key_def_t;

static const calc_key_def_t k_keys[ACT_COUNT] = {
    { ACT_CLEAR,   KEY_UTIL,  "AC",  NULL        },
    { ACT_PAREN,   KEY_UTIL,  "( )", NULL        },
    { ACT_PERCENT, KEY_UTIL,  "%",   NULL        },
    { ACT_DIV,     KEY_OP,    "÷",   NULL        },

    { ACT_7,       KEY_DIGIT, "7",   NULL        },
    { ACT_8,       KEY_DIGIT, "8",   NULL        },
    { ACT_9,       KEY_DIGIT, "9",   NULL        },
    { ACT_MUL,     KEY_OP,    "×",   NULL        },

    { ACT_4,       KEY_DIGIT, "4",   NULL        },
    { ACT_5,       KEY_DIGIT, "5",   NULL        },
    { ACT_6,       KEY_DIGIT, "6",   NULL        },
    /* assets/fonts/ui.ttf omits U+2212; U+FF0D matches +/x/div bar width (986 vs 957 upm)
     * and math-axis height (644 vs 601 upm) while keeping engine token '-' unchanged. */
    { ACT_SUB,     KEY_OP,    "\xEF\xBC\x8D", NULL },

    { ACT_1,       KEY_DIGIT, "1",   NULL        },
    { ACT_2,       KEY_DIGIT, "2",   NULL        },
    { ACT_3,       KEY_DIGIT, "3",   NULL        },
    { ACT_ADD,     KEY_OP,    "+",   NULL        },

    { ACT_0,       KEY_DIGIT, "0",   NULL        },
    { ACT_DOT,     KEY_DIGIT, ".",   NULL        },
    { ACT_DEL,     KEY_UTIL,  NULL,  "backspace" },
    { ACT_EQ,      KEY_EQ,    "=",   NULL        },
};

/* 4x5 tactile grid geometry inside 440px content width:
 * 4 * 101 + 3 * 12 = 440, 5 * 78 + 4 * 10 = 430 -> bottom y = 318 + 430 = 748 <= 754. */
#define CALC_GRID_X      SHELF_MARGIN_X
#define CALC_GRID_Y      318
#define CALC_KEY_W       101
#define CALC_KEY_H       78
#define CALC_GAP_X       12
#define CALC_GAP_Y       10
#define CALC_KEY_RAD     SHELF_RAD_LG
#define CALC_EXPR_COLOR  SHELF_COL_ON_SURFACE_VARIANT
#define CALC_INK_COLOR   SHELF_COL_ON_SURFACE

typedef struct {
    int t;
    int result_y_start;
    int result_y_end;
} calc_anim_t;

typedef struct {
    bool    tracking;
    bool    active;
    int32_t start_x;
    int32_t start_y;
    int32_t last_dx;
} calc_swipe_t;

static bool g_styles_init;
static uint32_t s_theme_gen;
static lv_style_t s_key_digit_pressed;
static lv_style_t s_key_op;
static lv_style_t s_key_op_pressed;
static lv_style_t s_key_eq;

static calculator_t g_calc;
static lv_obj_t * g_display_card;
static lv_obj_t * g_expr_big;
static lv_obj_t * g_expr_small;
static lv_obj_t * g_result;
static calc_anim_t g_anim;
static bool g_anim_active;
static calc_swipe_t g_swipe;

static void ensure_calc_styles(void)
{
    if (!g_shelf_styles.initialized) shelf_theme_init();
    uint32_t gen = shelf_theme_generation();
    if (g_styles_init && s_theme_gen == gen) return;

    if (!g_styles_init) {
        lv_style_init(&s_key_digit_pressed);
        lv_style_init(&s_key_op);
        lv_style_init(&s_key_op_pressed);
        lv_style_init(&s_key_eq);
        g_styles_init = true;
    }

    lv_style_set_bg_color(&s_key_digit_pressed, lv_color_hex(SHELF_COL_SURFACE_CONTAINER));
    lv_style_set_bg_opa(&s_key_digit_pressed, LV_OPA_COVER);

    lv_style_set_bg_color(&s_key_op, lv_color_hex(SHELF_COL_PRIMARY_CONTAINER));
    lv_style_set_bg_opa(&s_key_op, LV_OPA_COVER);
    lv_style_set_radius(&s_key_op, CALC_KEY_RAD);
    lv_style_set_border_width(&s_key_op, 0);
    lv_style_set_shadow_width(&s_key_op, 0);
    lv_style_set_pad_all(&s_key_op, 0);

    lv_style_set_bg_color(&s_key_op_pressed,
                          lv_color_hex(shelf_color_mix_hex(SHELF_COL_PRIMARY,
                                                           SHELF_COL_PRIMARY_CONTAINER, 18)));
    lv_style_set_bg_opa(&s_key_op_pressed, LV_OPA_COVER);

    lv_style_set_bg_color(&s_key_eq, lv_color_hex(SHELF_COL_PRIMARY));
    lv_style_set_bg_opa(&s_key_eq, LV_OPA_COVER);
    lv_style_set_radius(&s_key_eq, CALC_KEY_RAD);
    lv_style_set_border_width(&s_key_eq, 0);
    lv_style_set_shadow_width(&s_key_eq, 0);
    lv_style_set_pad_all(&s_key_eq, 0);

    s_theme_gen = gen;
}

static int lerp_i(int a, int b, int t)
{
    return a + (b - a) * t / 1000;
}

static size_t utf8_len(const char * s)
{
    size_t n = 0;
    if (!s) return 0;
    for (const unsigned char * p = (const unsigned char *) s; *p; p++) {
        if ((*p & 0xC0) != 0x80) n++;
    }
    return n;
}

static lv_font_t * pick_display_font(const char * text, bool is_error)
{
    size_t len = utf8_len(text);
    if (is_error || len > 13) return SHELF_FONT_TITLE_LG;
    if (len > 9) return SHELF_FONT_METRIC;
    return SHELF_FONT_DISPLAY;
}

static void pretty_expr(const char * src, char * out, size_t cap)
{
    size_t o = 0;
    if (cap == 0) return;
    for (const char * p = src; p && *p && o + 3 < cap; p++) {
        if (*p == '*') {
            out[o++] = (char) 0xC3;
            out[o++] = (char) 0x97;
        } else if (*p == '/') {
            out[o++] = (char) 0xC3;
            out[o++] = (char) 0xB7;
        } else {
            out[o++] = *p;
        }
    }
    out[o] = '\0';
}

static void smart_paren(calculator_t * c)
{
    if (!c) return;
    const char * expr = calculator_expression(c);
    if (!calculator_has_result(c) && !calculator_is_error(c) && expr && expr[0]) {
        int open = 0;
        int close = 0;
        size_t len = 0;
        for (; expr[len]; len++) {
            if (expr[len] == '(') open++;
            else if (expr[len] == ')') close++;
        }
        char last = expr[len - 1];
        if (open > close && ((last >= '0' && last <= '9') || last == ')' || last == '%')) {
            calculator_close_paren(c);
            return;
        }
    }
    calculator_open_paren(c);
}

static void cancel_anim(void)
{
    if (g_anim_active) {
        lv_anim_delete(&g_anim, NULL);
        g_anim_active = false;
    }
    if (g_expr_big) shelf_anim_cancel(g_expr_big);
    if (g_result) shelf_anim_cancel(g_result);
    if (g_display_card) {
        shelf_anim_cancel(g_display_card);
        lv_obj_set_style_border_color(g_display_card, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);
    }
}

static lv_opa_t clamp_opa_i(int v)
{
    if (v < 0) return 0;
    if (v > 255) return 255;
    return (lv_opa_t) v;
}

static void apply_anim_values(int t_raw)
{
    int tc = t_raw;
    if (tc < 0) tc = 0;
    if (tc > 1000) tc = 1000;

    if (g_expr_big) {
        int y = lerp_i(102, 24, tc);
        int opa = 255 - (tc > 500 ? 255 * (tc - 500) / 500 : 0);
        lv_obj_set_y(g_expr_big, y);
        lv_obj_set_style_opa(g_expr_big, clamp_opa_i(opa), 0);
    }
    if (g_expr_small) {
        int y = lerp_i(48, 28, tc);
        int opa = tc * 255 / 1000;
        lv_obj_set_y(g_expr_small, y);
        lv_obj_set_style_opa(g_expr_small, clamp_opa_i(opa), 0);
    }
    if (g_result) {
        /* Allow overshoot on Y for Q-tan spring leap while clamping opacity safely. */
        int y = lerp_i(g_anim.result_y_start, g_anim.result_y_end, t_raw);
        int opa = tc < 150 ? 0 : (tc - 150) * 255 / 850;
        lv_obj_set_y(g_result, y);
        lv_obj_set_style_opa(g_result, clamp_opa_i(opa), 0);
    }
}

static void anim_exec_cb(void * var, int32_t v)
{
    calc_anim_t * a = (calc_anim_t *) var;
    a->t = (int) v;
    apply_anim_values((int) v);
}

static void anim_done_cb(lv_anim_t * anim)
{
    (void) anim;
    g_anim_active = false;
    if (g_expr_big) lv_obj_add_flag(g_expr_big, LV_OBJ_FLAG_HIDDEN);
    if (g_expr_small) {
        lv_obj_set_y(g_expr_small, 28);
        lv_obj_set_style_opa(g_expr_small, LV_OPA_COVER, 0);
        lv_obj_remove_flag(g_expr_small, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_result) {
        lv_obj_set_y(g_result, g_anim.result_y_end);
        lv_obj_set_style_opa(g_result, LV_OPA_COVER, 0);
    }
}

static void render_edit_ex(bool subtle_settle)
{
    cancel_anim();
    char pretty[CALC_EXPR_MAX * 2 + 16];
    pretty_expr(calculator_expression(&g_calc), pretty, sizeof(pretty));
    if (!pretty[0]) snprintf(pretty, sizeof(pretty), "0");
    if (g_expr_big) {
        lv_font_t * f = pick_display_font(pretty, false);
        if (f) lv_obj_set_style_text_font(g_expr_big, f, 0);
        lv_label_set_text(g_expr_big, pretty);
        lv_obj_set_y(g_expr_big, 102);
        lv_obj_set_style_translate_x(g_expr_big, 0, 0);
        lv_obj_set_style_opa(g_expr_big, LV_OPA_COVER, 0);
        lv_obj_set_style_text_color(g_expr_big, lv_color_hex(CALC_INK_COLOR), 0);
        lv_obj_remove_flag(g_expr_big, LV_OBJ_FLAG_HIDDEN);
        if (subtle_settle) {
            shelf_anim_translate_x(g_expr_big, 4, 0, 90, SHELF_CURVE_EASE_OUT, NULL);
        }
    }
    if (g_expr_small) lv_obj_add_flag(g_expr_small, LV_OBJ_FLAG_HIDDEN);
    if (g_result) {
        lv_obj_set_style_translate_x(g_result, 0, 0);
        lv_obj_add_flag(g_result, LV_OBJ_FLAG_HIDDEN);
    }
}

static void render_result_animated(void)
{
    cancel_anim();
    char pretty[CALC_EXPR_MAX * 2 + 16];
    pretty_expr(calculator_expression(&g_calc), pretty, sizeof(pretty));
    bool is_err = calculator_is_error(&g_calc);
    const char * res = is_err ? "Error" : calculator_result_text(&g_calc);
    if (!res || !res[0]) res = calculator_display(&g_calc);

    if (g_expr_big) {
        lv_label_set_text(g_expr_big, pretty);
        lv_obj_set_style_translate_x(g_expr_big, 0, 0);
        lv_obj_set_style_text_color(g_expr_big, lv_color_hex(CALC_INK_COLOR), 0);
        lv_obj_remove_flag(g_expr_big, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_expr_small) {
        lv_label_set_text(g_expr_small, pretty);
        lv_obj_remove_flag(g_expr_small, LV_OBJ_FLAG_HIDDEN);
    }
    if (g_result) {
        lv_font_t * f = pick_display_font(res, is_err);
        if (f) lv_obj_set_style_text_font(g_result, f, 0);
        lv_label_set_text(g_result, res);
        lv_obj_set_style_translate_x(g_result, 0, 0);
        lv_obj_set_style_text_color(g_result,
                                    lv_color_hex(is_err ? SHELF_COL_ERROR : CALC_INK_COLOR), 0);
        lv_obj_remove_flag(g_result, LV_OBJ_FLAG_HIDDEN);
    }

    g_anim.result_y_start = 134;
    g_anim.result_y_end = 98;
    g_anim.t = 0;
    apply_anim_values(0);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, &g_anim);
    lv_anim_set_values(&a, 0, 1000);
    lv_anim_set_duration(&a, SHELF_ANIM_SPRING_MS);
    lv_anim_set_path_cb(&a, lv_anim_path_overshoot);
    lv_anim_set_exec_cb(&a, anim_exec_cb);
    lv_anim_set_completed_cb(&a, anim_done_cb);
    g_anim_active = true;
    lv_anim_start(&a);
}

static lv_obj_t * calc_active_readout(void)
{
    if (g_result && !lv_obj_has_flag(g_result, LV_OBJ_FLAG_HIDDEN)) return g_result;
    return g_expr_big;
}

static void display_pulse_exec_cb(void * var, int32_t v)
{
    lv_obj_t * card = (lv_obj_t *) var;
    if (!card || !lv_obj_is_valid(card)) return;
    uint32_t col = shelf_color_mix_hex(SHELF_COL_PRIMARY, SHELF_COL_OUTLINE_SUBTLE, (uint8_t) v);
    lv_obj_set_style_border_color(card, lv_color_hex(col), 0);
}

static void display_pulse_done_cb(lv_anim_t * a)
{
    lv_obj_t * card = (lv_obj_t *) a->var;
    if (card && lv_obj_is_valid(card)) {
        lv_obj_set_style_border_color(card, lv_color_hex(SHELF_COL_OUTLINE_SUBTLE), 0);
    }
}

static void display_swipe_cb(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        lv_indev_t * indev = lv_indev_active();
        if (!indev) return;
        lv_point_t pt;
        lv_indev_get_point(indev, &pt);
        g_swipe.tracking = true;
        g_swipe.active = false;
        g_swipe.start_x = pt.x;
        g_swipe.start_y = pt.y;
        g_swipe.last_dx = 0;
    } else if (code == LV_EVENT_PRESSING) {
        if (!g_swipe.tracking) return;
        lv_indev_t * indev = lv_indev_active();
        if (!indev) return;
        lv_point_t pt;
        lv_indev_get_point(indev, &pt);
        int32_t dx = pt.x - g_swipe.start_x;
        int32_t dy = pt.y - g_swipe.start_y;
        int32_t ady = dy < 0 ? -dy : dy;
        g_swipe.last_dx = dx;

        if (!g_swipe.active) {
            if (dx < -10 && (-dx) * 10 > ady * 14) {
                g_swipe.active = true;
                lv_obj_t * tgt = calc_active_readout();
                if (tgt) shelf_anim_cancel(tgt);
            } else {
                return;
            }
        }

        int32_t nudge = dx / 3;
        if (nudge < -24) nudge = -24;
        if (nudge > 0) nudge = 0;
        lv_obj_t * tgt = calc_active_readout();
        if (tgt) lv_obj_set_style_translate_x(tgt, nudge, 0);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (!g_swipe.tracking) return;
        bool was_active = g_swipe.active;
        int32_t dx = g_swipe.last_dx;
        g_swipe.tracking = false;
        g_swipe.active = false;
        g_swipe.last_dx = 0;
        if (!was_active) return;

        if (code == LV_EVENT_RELEASED && dx <= -48) {
            calculator_backspace(&g_calc);
            render_edit_ex(false);
            if (g_expr_big) {
                shelf_anim_translate_x(g_expr_big, -10, 0, 130, SHELF_CURVE_SPRING, NULL);
            }
            if (g_display_card) {
                lv_anim_delete(g_display_card, NULL);
                lv_anim_t pa;
                lv_anim_init(&pa);
                lv_anim_set_var(&pa, g_display_card);
                lv_anim_set_values(&pa, 100, 0);
                lv_anim_set_duration(&pa, 160);
                lv_anim_set_path_cb(&pa, lv_anim_path_ease_out);
                lv_anim_set_exec_cb(&pa, display_pulse_exec_cb);
                lv_anim_set_completed_cb(&pa, display_pulse_done_cb);
                lv_anim_start(&pa);
            }
        } else {
            lv_obj_t * tgt = calc_active_readout();
            if (tgt) shelf_anim_spring_reset(tgt, NULL);
        }
    }
}

static void button_cb(lv_event_t * e)
{
    int action = (int) (intptr_t) lv_event_get_user_data(e);
    bool equals = false;
    switch (action) {
    case ACT_CLEAR:   calculator_clear(&g_calc); break;
    case ACT_PAREN:   smart_paren(&g_calc); break;
    case ACT_PERCENT: calculator_percent(&g_calc); break;
    case ACT_DEL:     calculator_backspace(&g_calc); break;
    case ACT_DIV:     calculator_operator(&g_calc, '/'); break;
    case ACT_MUL:     calculator_operator(&g_calc, '*'); break;
    case ACT_SUB:     calculator_operator(&g_calc, '-'); break;
    case ACT_ADD:     calculator_operator(&g_calc, '+'); break;
    case ACT_DOT:     calculator_dot(&g_calc); break;
    case ACT_EQ:      calculator_equals(&g_calc); equals = true; break;
    case ACT_0:       calculator_digit(&g_calc, '0'); break;
    case ACT_1:       calculator_digit(&g_calc, '1'); break;
    case ACT_2:       calculator_digit(&g_calc, '2'); break;
    case ACT_3:       calculator_digit(&g_calc, '3'); break;
    case ACT_4:       calculator_digit(&g_calc, '4'); break;
    case ACT_5:       calculator_digit(&g_calc, '5'); break;
    case ACT_6:       calculator_digit(&g_calc, '6'); break;
    case ACT_7:       calculator_digit(&g_calc, '7'); break;
    case ACT_8:       calculator_digit(&g_calc, '8'); break;
    case ACT_9:       calculator_digit(&g_calc, '9'); break;
    default: break;
    }

    if (equals && (calculator_has_result(&g_calc) || calculator_is_error(&g_calc))) {
        render_result_animated();
    } else {
        render_edit_ex(true);
    }
}

static void make_key(lv_obj_t * parent, int index)
{
    const calc_key_def_t * k = &k_keys[index];
    int col = index % 4;
    int row = index / 4;
    int x = CALC_GRID_X + col * (CALC_KEY_W + CALC_GAP_X);
    int y = CALC_GRID_Y + row * (CALC_KEY_H + CALC_GAP_Y);

    lv_obj_t * btn = shelf_ui_box(parent, x, y, CALC_KEY_W, CALC_KEY_H);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_GESTURE_BUBBLE);

    uint32_t fg = CALC_INK_COLOR;
    lv_font_t * font = SHELF_FONT_TITLE_LG;

    switch (k->kind) {
    case KEY_DIGIT:
        lv_obj_add_style(btn, &g_shelf_styles.card_md, 0);
        lv_obj_add_style(btn, &s_key_digit_pressed, LV_STATE_PRESSED);
        fg = CALC_INK_COLOR;
        font = SHELF_FONT_TITLE_LG;
        break;
    case KEY_UTIL:
        lv_obj_add_style(btn, &g_shelf_styles.container_tonal, 0);
        lv_obj_add_style(btn, &g_shelf_styles.pressed_tonal, LV_STATE_PRESSED);
        fg = (k->action == ACT_CLEAR) ? SHELF_COL_PRIMARY : CALC_INK_COLOR;
        font = SHELF_FONT_TITLE_MD;
        break;
    case KEY_OP:
        lv_obj_add_style(btn, &s_key_op, 0);
        lv_obj_add_style(btn, &s_key_op_pressed, LV_STATE_PRESSED);
        fg = SHELF_COL_PRIMARY;
        font = SHELF_FONT_TITLE_LG;
        break;
    case KEY_EQ:
        lv_obj_add_style(btn, &s_key_eq, 0);
        lv_obj_add_style(btn, &g_shelf_styles.pressed_primary, LV_STATE_PRESSED);
        fg = SHELF_COL_ON_PRIMARY;
        font = SHELF_FONT_TITLE_LG;
        break;
    }

    shelf_ui_add_tactile(btn, SHELF_TACTILE_NUDGE);
    lv_obj_add_event_cb(btn, button_cb, LV_EVENT_SHORT_CLICKED, (void *) (intptr_t) k->action);

    if (k->icon) {
        lv_obj_t * ic = shelf_ui_icon(btn, k->icon, 0, 0, 26, fg);
        lv_obj_center(ic);
    } else if (k->label) {
        lv_obj_t * lbl = shelf_ui_label(btn, k->label, font, fg);
        lv_obj_center(lbl);
    }
}

static void build_view(lv_obj_t * parent, const shelf_app_t * app)
{
    ensure_calc_styles();
    shelf_ui_apply_page(parent, false);

    /* Compact Braun-inspired title header */
    const char * title = (app && app->name[0]) ? app->name : "计算器";
    lv_obj_t * hdr = shelf_ui_label(parent, title, SHELF_FONT_TITLE_LG, CALC_INK_COLOR);
    lv_obj_set_pos(hdr, SHELF_MARGIN_X, 48);

    /* Generous Porcelain expression & result display card (swipe-left to backspace) */
    lv_obj_t * display = shelf_ui_card_create(parent, SHELF_MARGIN_X, 96, SHELF_CONTENT_W, 204);
    g_display_card = display;
    lv_obj_add_flag(display, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(display, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_event_cb(display, display_swipe_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(display, display_swipe_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(display, display_swipe_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(display, display_swipe_cb, LV_EVENT_PRESS_LOST, NULL);

    g_expr_small = shelf_ui_label(display, "", SHELF_FONT_TITLE_MD, CALC_EXPR_COLOR);
    lv_obj_set_style_text_align(g_expr_small, LV_TEXT_ALIGN_RIGHT, 0);
    lv_label_set_long_mode(g_expr_small, LV_LABEL_LONG_DOT);
    lv_obj_set_pos(g_expr_small, 24, 28);
    lv_obj_set_size(g_expr_small, SHELF_CONTENT_W - 48, 36);
    lv_obj_add_flag(g_expr_small, LV_OBJ_FLAG_HIDDEN);

    g_expr_big = shelf_ui_label(display, "0", SHELF_FONT_DISPLAY, CALC_INK_COLOR);
    lv_obj_set_style_text_align(g_expr_big, LV_TEXT_ALIGN_RIGHT, 0);
    lv_label_set_long_mode(g_expr_big, LV_LABEL_LONG_DOT);
    lv_obj_set_pos(g_expr_big, 24, 102);
    lv_obj_set_size(g_expr_big, SHELF_CONTENT_W - 48, 72);

    g_result = shelf_ui_label(display, "", SHELF_FONT_DISPLAY, CALC_INK_COLOR);
    lv_obj_set_style_text_align(g_result, LV_TEXT_ALIGN_RIGHT, 0);
    lv_label_set_long_mode(g_result, LV_LABEL_LONG_DOT);
    lv_obj_set_pos(g_result, 24, 98);
    lv_obj_set_size(g_result, SHELF_CONTENT_W - 48, 76);
    lv_obj_add_flag(g_result, LV_OBJ_FLAG_HIDDEN);

    for (int i = 0; i < ACT_COUNT; i++) {
        make_key(parent, i);
    }
}

static void app_create(lv_obj_t * parent, const shelf_app_t * app)
{
    calculator_init(&g_calc);
    g_display_card = NULL;
    g_expr_big = NULL;
    g_expr_small = NULL;
    g_result = NULL;
    g_anim_active = false;
    memset(&g_swipe, 0, sizeof(g_swipe));
    build_view(parent, app);
    render_edit_ex(false);
}

static void app_destroy(void)
{
    cancel_anim();
    g_display_card = NULL;
    g_expr_big = NULL;
    g_expr_small = NULL;
    g_result = NULL;
    memset(&g_swipe, 0, sizeof(g_swipe));
}

static const shelf_app_ops_t g_calculator_ops = {
    .id = "calculator",
    .create = app_create,
    .destroy = app_destroy,
};
SHELF_APP_REGISTER(g_calculator_ops);
