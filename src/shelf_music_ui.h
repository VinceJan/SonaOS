#ifndef SHELF_MUSIC_UI_H
#define SHELF_MUSIC_UI_H

#include "shelf.h"

/* Builds the music app inside an app view (created by shelf_ui.c). */
void shelf_music_ui_build(lv_obj_t * parent, const shelf_app_t * app);
void shelf_music_ui_update(void);
void shelf_music_ui_reset(void);

#ifdef HOST_PREVIEW
void shelf_music_ui_preview_scroll(int y);
void shelf_music_ui_preview_home_scroll(int y);
void shelf_music_ui_preview_style(int style);
void shelf_music_ui_preview_list(void);
void shelf_music_ui_preview_wps(void);
void shelf_music_ui_preview_wps_lyrics(void);
void shelf_music_ui_preview_wps_layout(int layout);
void shelf_music_ui_preview_queue(void);

/* v3 interaction & flagship preview hooks */
void shelf_music_ui_preview_browse_scroll(int y);
void shelf_music_ui_preview_hero_peek(int dx);
void shelf_music_ui_preview_mini_peek(int dx);
void shelf_music_ui_preview_wps_peek(int dx);
void shelf_music_ui_preview_artist_detail(int artist_idx);
#endif

#endif
