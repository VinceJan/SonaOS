#ifndef SHELF_AUDIO_H
#define SHELF_AUDIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "shelf_tags.h"

/* Files exchanged with the background music service on tmpfs. */
#define SHELFD_FIFO  "/tmp/shelfd.fifo"
#define SHELFD_STATE "/tmp/shelfd.state"
#define SHELFD_LIST  "/tmp/shelfd.list"
#define SHELFD_QUEUE "/tmp/shelfd.queue"
#define SHELFD_QUEUE_REQ "/tmp/shelfd.queue.req"

#define SHELF_AUDIO_PATH_LEN 768

enum {
    SHELF_AUDIO_STOPPED = 0,
    SHELF_AUDIO_PLAYING = 1,
    SHELF_AUDIO_PAUSED  = 2,
};

typedef struct {
    int state;
    int track;
    int total;
    bool scanning;
    uint64_t position_ms;
    uint64_t duration_ms;
    char title[256];
    char path[SHELF_AUDIO_PATH_LEN];
    char artist[SHELF_ARTIST_LEN];
    char album[SHELF_ALBUM_LEN];
    int track_no;
    char error[256];
    char mode[16];     /* sequential, repeat_all, repeat_one, shuffle */
    char rgain[8];     /* off, track, album */
    int queue;         /* active playback queue length, 0 = use whole library */
    int qpos;          /* current position inside the queue */
    int scan_found;    /* files discovered so far during scan/rescan */
    char sleep_mode[12];  /* "off", "track", "timer" */
    int sleep_rem;        /* remaining seconds (timer or current track) */
    bool sleep_shutdown;  /* true if shutdown requested on sleep fire */
    uint32_t sleep_fired; /* monotonically incremented when sleep fires */
    int prev_track;       /* -1 if unavailable */
    int next_track;       /* -1 if unavailable */
    char prev_title[256];
    char prev_artist[SHELF_ARTIST_LEN];
    char next_title[256];
    char next_artist[SHELF_ARTIST_LEN];
} shelf_audio_state_t;

/* One row of /tmp/shelfd.list. */
typedef struct {
    char path[SHELF_AUDIO_PATH_LEN];
    char title[SHELF_TITLE_LEN];
    char artist[SHELF_ARTIST_LEN];
    char album[SHELF_ALBUM_LEN];
    char album_artist[SHELF_ALBUM_ARTIST_LEN];
    uint64_t duration_ms;
    char format[8];
    int track;
    int disc;
    int year;
} shelf_audio_track_t;

/* Send one command line to shelf-musicd. Returns 0 when accepted. */
int shelf_audio_command(const char * fmt, ...);
bool shelf_audio_read_state(shelf_audio_state_t * out);
int shelf_audio_read_list(shelf_audio_track_t ** tracks, int * count);
void shelf_audio_free_list(shelf_audio_track_t * tracks, int count);

/* Independent playback queue: global track indices in play order. */
int shelf_audio_write_queue(const int * indices, int count);
int shelf_audio_read_queue(int * indices, int max, int * count);

/* v2 music daemon controls: sleep timer, live rescan, play-next / append queue. */
int shelf_audio_sleep_off(void);
int shelf_audio_sleep_track(bool shutdown);
int shelf_audio_sleep_timer(int minutes, bool shutdown);
int shelf_audio_rescan(void);
int shelf_audio_queue_insert_next(int lib_idx);
int shelf_audio_queue_append(int lib_idx);

void shelf_audio_track_title(const char * path, char * out, size_t size);
void shelf_audio_format_time(uint64_t ms, char * out, size_t size);

#endif
