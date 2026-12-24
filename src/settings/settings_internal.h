#ifndef SHELF_SETTINGS_INTERNAL_H
#define SHELF_SETTINGS_INTERNAL_H

#include "shelf_ui_kit.h"
#include "shelf_services.h"
#include "shelf_theme.h"

#include <stdbool.h>
#include <stdint.h>

enum {
    PAGE_ROOT = 0,
    PAGE_EQ,
    PAGE_PEQ,
    PAGE_MSEB,
    PAGE_FX,
    PAGE_AUDIO,
    PAGE_PLAY,
    PAGE_ARTIST,
    PAGE_MUSIC_UI,
    PAGE_WPS,
    PAGE_KEYS,
    PAGE_WIFI,
    PAGE_BT,
    PAGE_OTG,
    PAGE_LOCK,
    PAGE_DISPLAY,
    PAGE_THEME,
    PAGE_ABOUT,
    PAGE_GROUP_AUDIO,
    PAGE_GROUP_MUSIC,
    PAGE_GROUP_CONNECT,
    PAGE_GROUP_SYSTEM,
};

enum {
    CAT_AUDIO = 0,
    CAT_MUSIC,
    CAT_CONNECT,
    CAT_SYSTEM,
};

#define SETTINGS_BACK_STACK_MAX 6

typedef struct {
    lv_obj_t * parent;
    lv_obj_t * root;
    lv_obj_t * active_scroll;
    lv_obj_t * confirm_modal;
    int        page;
    int        pending_page;
    int        pending_dir;
    int        back_stack[SETTINGS_BACK_STACK_MAX];
    int        back_depth;
    uint32_t   last_refresh;
} settings_ctx_t;

extern settings_ctx_t g_settings;

/* Shared UI & routing helpers implemented in src/app_settings.c */
void       settings_category_colors(int cat, uint32_t * bg, uint32_t * fg);
lv_obj_t * settings_make_cat_badge(lv_obj_t * parent, int x, int y,
                                   const char * icon_name, uint32_t bg, uint32_t fg);
lv_obj_t * settings_make_radio_check(lv_obj_t * parent, int x, int y,
                                     uint32_t col, bool selected);
void       settings_set_radio_row_state(lv_obj_t * row, lv_obj_t * check, bool selected);
void       settings_set_label_changed(lv_obj_t * lbl, const char * text);
void       settings_build_header(const char * title_text, const char * subtitle_text);
lv_obj_t * settings_build_scroll(void);
void       settings_request_page(int page, int dir);
void       settings_push_page(int page);
void       settings_pop_page(void);
void       settings_open_confirm(const char * title, const char * body,
                                 const char * confirm_text, bool destructive,
                                 lv_event_cb_t on_confirm, void * ud);
void       settings_close_confirm(void);

/* Audio & Music subpages (src/settings/settings_audio.c) */
void settings_audio_reset(void);
void settings_audio_tick(void);
void settings_build_eq_page(void);
void settings_build_peq_page(void);
void settings_build_mseb_page(void);
void settings_build_fx_page(void);
void settings_build_audio_page(void);
void settings_build_play_page(void);
void settings_build_artist_page(void);
void settings_build_music_ui_page(void);
void settings_build_wps_page(void);

/* Connectivity subpages (src/settings/settings_connect.c) */
void settings_connect_reset(void);
void settings_connect_destroy(void);
void settings_connect_tick(void);
bool settings_connect_handle_back(void);
void settings_build_wifi_page(void);
void settings_build_bt_page(void);
void settings_build_otg_page(void);

/* System & Appearance subpages (src/settings/settings_system.c) */
void settings_system_reset(void);
void settings_build_theme_page(void);
void settings_build_keys_page(void);
void settings_build_lock_page(void);
void settings_build_display_page(void);
void settings_build_about_page(void);

#endif /* SHELF_SETTINGS_INTERNAL_H */
