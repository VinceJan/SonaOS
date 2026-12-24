#define _GNU_SOURCE
#include "shelf_services.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

typedef void (*bg_tick_fn_t)(void);
typedef void (*theme_cb_fn_t)(void *);

typedef struct {
    theme_cb_fn_t fn;
    void * ud;
} theme_cb_slot_t;

typedef struct {
    bool checked;
    bool valid;
    dev_t dev;
    ino_t ino;
    off_t size;
    time_t mtime_sec;
    long mtime_nsec;
} state_stat_sig_t;

static shelf_shell_ops_t s_shell_ops;
static bool (*s_back_handler)(void);

static char s_pending_app[64];
static char s_pending_subpage[64];
static char s_taken_subpage[64];

static bg_tick_fn_t s_bg_ticks[SHELF_SVC_MAX_BG_TICKS];
static theme_cb_slot_t s_theme_cbs[SHELF_SVC_MAX_THEME_CBS];
static bool s_in_theme_notify;

static state_stat_sig_t s_music_sig;
static shelf_audio_state_t s_music_cache;

static state_stat_sig_t s_audio_sig;
static shelf_audioc_state_t s_audio_cache;

void shelf_svc_register_shell(const shelf_shell_ops_t * ops)
{
    if (!ops) {
        memset(&s_shell_ops, 0, sizeof(s_shell_ops));
        return;
    }
    s_shell_ops = *ops;
}

void shelf_svc_toast(const char * msg)
{
    if (!msg || !msg[0]) return;
    if (s_shell_ops.show_toast) s_shell_ops.show_toast(msg);
}

void shelf_svc_volume_hud(int vol_pct, bool muted, int max_cap)
{
    if (vol_pct < 0) vol_pct = 0;
    else if (vol_pct > 100) vol_pct = 100;
    if (max_cap < 0) max_cap = 0;
    else if (max_cap > 100) max_cap = 100;
    if (s_shell_ops.show_volume_hud)
        s_shell_ops.show_volume_hud(vol_pct, muted, max_cap);
}

void shelf_svc_screen_off(void)
{
    if (s_shell_ops.screen_off) s_shell_ops.screen_off();
}

void shelf_svc_open_app(const char * app_id, const char * subpage)
{
    if (!app_id || !app_id[0]) return;
    if (subpage && subpage[0]) {
        snprintf(s_pending_app, sizeof(s_pending_app), "%s", app_id);
        snprintf(s_pending_subpage, sizeof(s_pending_subpage), "%s", subpage);
    } else {
        s_pending_app[0] = '\0';
        s_pending_subpage[0] = '\0';
    }
    if (s_shell_ops.open_app) s_shell_ops.open_app(app_id, subpage);
}

void shelf_svc_open_settings(const char * subpage)
{
    shelf_svc_open_app("settings", subpage);
}

const char * shelf_svc_take_pending_subpage(const char * app_id)
{
    if (!app_id || !app_id[0]) return NULL;
    if (!s_pending_app[0] || !s_pending_subpage[0]) return NULL;
    if (strcmp(s_pending_app, app_id) != 0) return NULL;

    snprintf(s_taken_subpage, sizeof(s_taken_subpage), "%s", s_pending_subpage);
    s_pending_app[0] = '\0';
    s_pending_subpage[0] = '\0';
    return s_taken_subpage;
}

void shelf_svc_set_back_handler(bool (*fn)(void))
{
    s_back_handler = fn;
}

bool shelf_svc_dispatch_back(void)
{
    if (!s_back_handler) return false;
    return s_back_handler();
}

bool shelf_svc_register_bg_tick(void (*fn)(void))
{
    if (!fn) return false;
    int free_idx = -1;
    for (int i = 0; i < SHELF_SVC_MAX_BG_TICKS; i++) {
        if (s_bg_ticks[i] == fn) return true;
        if (!s_bg_ticks[i] && free_idx < 0) free_idx = i;
    }
    if (free_idx < 0) return false;
    s_bg_ticks[free_idx] = fn;
    return true;
}

void shelf_svc_unregister_bg_tick(void (*fn)(void))
{
    if (!fn) return;
    for (int i = 0; i < SHELF_SVC_MAX_BG_TICKS; i++) {
        if (s_bg_ticks[i] == fn) s_bg_ticks[i] = NULL;
    }
}

void shelf_svc_run_bg_ticks(void)
{
    for (int i = 0; i < SHELF_SVC_MAX_BG_TICKS; i++) {
        bg_tick_fn_t fn = s_bg_ticks[i];
        if (fn) fn();
    }
}

bool shelf_svc_add_theme_listener(void (*fn)(void *), void * ud)
{
    if (!fn) return false;
    int free_idx = -1;
    for (int i = 0; i < SHELF_SVC_MAX_THEME_CBS; i++) {
        if (s_theme_cbs[i].fn == fn && s_theme_cbs[i].ud == ud) return true;
        if (!s_theme_cbs[i].fn && free_idx < 0) free_idx = i;
    }
    if (free_idx < 0) return false;
    s_theme_cbs[free_idx].fn = fn;
    s_theme_cbs[free_idx].ud = ud;
    return true;
}

void shelf_svc_remove_theme_listener(void (*fn)(void *), void * ud)
{
    if (!fn) return;
    for (int i = 0; i < SHELF_SVC_MAX_THEME_CBS; i++) {
        if (s_theme_cbs[i].fn == fn && s_theme_cbs[i].ud == ud) {
            s_theme_cbs[i].fn = NULL;
            s_theme_cbs[i].ud = NULL;
        }
    }
}

void shelf_svc_notify_theme_changed(void)
{
    if (s_in_theme_notify) return;
    s_in_theme_notify = true;
    for (int i = 0; i < SHELF_SVC_MAX_THEME_CBS; i++) {
        theme_cb_fn_t fn = s_theme_cbs[i].fn;
        void * ud = s_theme_cbs[i].ud;
        if (fn) fn(ud);
    }
    s_in_theme_notify = false;
}

static bool stat_matches(const state_stat_sig_t * sig, const struct stat * st)
{
    return sig->checked && sig->valid &&
           st->st_dev == sig->dev &&
           st->st_ino == sig->ino &&
           st->st_size == sig->size &&
           st->st_mtim.tv_sec == sig->mtime_sec &&
           st->st_mtim.tv_nsec == sig->mtime_nsec;
}

static void stat_record(state_stat_sig_t * sig, const struct stat * st)
{
    sig->checked = true;
    sig->valid = true;
    sig->dev = st->st_dev;
    sig->ino = st->st_ino;
    sig->size = st->st_size;
    sig->mtime_sec = st->st_mtim.tv_sec;
    sig->mtime_nsec = st->st_mtim.tv_nsec;
}

bool shelf_svc_music_state(shelf_audio_state_t * out, bool force_reload)
{
    struct stat st;
    if (stat(SHELFD_STATE, &st) != 0) {
        s_music_sig.checked = false;
        s_music_sig.valid = false;
        if (out) {
            memset(out, 0, sizeof(*out));
            out->prev_track = -1;
            out->next_track = -1;
        }
        return false;
    }

    if (force_reload || !stat_matches(&s_music_sig, &st)) {
        shelf_audio_state_t fresh;
        if (!shelf_audio_read_state(&fresh)) {
            s_music_sig.checked = false;
            s_music_sig.valid = false;
            if (out) *out = fresh;
            return false;
        }
        s_music_cache = fresh;
        stat_record(&s_music_sig, &st);
    }

    if (out) *out = s_music_cache;
    return true;
}

bool shelf_svc_audio_state(shelf_audioc_state_t * out, bool force_reload)
{
    struct stat st;
    if (stat(SHELF_AUDIOD_STATE, &st) != 0) {
        s_audio_sig.checked = false;
        s_audio_sig.valid = false;
        if (out) memset(out, 0, sizeof(*out));
        return false;
    }

    if (force_reload || !stat_matches(&s_audio_sig, &st)) {
        shelf_audioc_state_t fresh;
        if (!shelf_audioc_read_state(&fresh)) {
            s_audio_sig.checked = false;
            s_audio_sig.valid = false;
            if (out) *out = fresh;
            return false;
        }
        s_audio_cache = fresh;
        stat_record(&s_audio_sig, &st);
    }

    if (out) *out = s_audio_cache;
    return true;
}

void shelf_svc_invalidate_states(void)
{
    s_music_sig.checked = false;
    s_music_sig.valid = false;
    s_audio_sig.checked = false;
    s_audio_sig.valid = false;
}
