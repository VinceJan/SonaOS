#ifndef SHELF_GALLERY_H
#define SHELF_GALLERY_H

#include "shelf.h"

/* Optional change notification invoked when the fullscreen viewer mutates
 * files on disk (e.g. deletes an image), so callers like Gallery/Files can
 * refresh their views cleanly. */
typedef void (*shelf_gallery_change_cb_t)(void * user_data);

/* Opens the full-screen image viewer on lv_layer_top(). `paths` is an array of
 * image paths; `index` selects the initial image. Duplicate paths are ignored
 * beyond the viewer's internal limit. */
void shelf_gallery_open_viewer(const char * const * paths, int count, int index);
bool shelf_gallery_viewer_is_open(void);
bool shelf_gallery_handle_back(void);
void shelf_gallery_close_viewer(void);
void shelf_gallery_set_change_cb(shelf_gallery_change_cb_t cb, void * user_data);
int  shelf_gallery_path_cmp(const char * a, const char * b);

#endif
