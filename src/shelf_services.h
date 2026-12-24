#ifndef SHELF_SERVICES_H
#define SHELF_SERVICES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "shelf_audio.h"
#include "shelf_audioc.h"

#define SHELF_SVC_MAX_BG_TICKS  8
#define SHELF_SVC_MAX_THEME_CBS 16

/* Shell operations registered once by shelf_ui.c at startup so apps and
 * subsystems never need extern declarations into shelf_ui.c. */
typedef struct {
    void (*show_toast)(const char * msg);
    void (*show_volume_hud)(int vol_pct, bool muted, int max_cap);
    void (*screen_off)(void);
    void (*open_app)(const char * app_id, const char * subpage);
} shelf_shell_ops_t;

void shelf_svc_register_shell(const shelf_shell_ops_t * ops);

/* Public shell service calls (safe no-ops when shell is unregistered). */
void shelf_svc_toast(const char * msg);
void shelf_svc_volume_hud(int vol_pct, bool muted, int max_cap);
void shelf_svc_screen_off(void);
void shelf_svc_open_app(const char * app_id, const char * subpage);
void shelf_svc_open_settings(const char * subpage);

/* Consumes and returns a pending subpage route targeting app_id, or NULL.
 * Returned pointer stays valid until the next call to this function. */
const char * shelf_svc_take_pending_subpage(const char * app_id);

/* Active foreground back handler slot (returns true if back was consumed). */
void shelf_svc_set_back_handler(bool (*fn)(void));
bool shelf_svc_dispatch_back(void);

/* Fixed-size static background tick registry (0 heap allocations). */
bool shelf_svc_register_bg_tick(void (*fn)(void));
void shelf_svc_unregister_bg_tick(void (*fn)(void));
void shelf_svc_run_bg_ticks(void);

/* Fixed-size static theme change listener registry (0 heap allocations). */
bool shelf_svc_add_theme_listener(void (*fn)(void *), void * ud);
void shelf_svc_remove_theme_listener(void (*fn)(void *), void * ud);
void shelf_svc_notify_theme_changed(void);

/* Single-point stat()-cached daemon state readers.
 * Re-reads /tmp/shelfd.state or /tmp/shelf-audiod.state only when stat()
 * (dev, ino, size, mtime) changed or force_reload is true. out may be NULL. */
bool shelf_svc_music_state(shelf_audio_state_t * out, bool force_reload);
bool shelf_svc_audio_state(shelf_audioc_state_t * out, bool force_reload);
void shelf_svc_invalidate_states(void);

#endif
