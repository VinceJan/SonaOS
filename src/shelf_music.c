/* Music service for Shelf (shelf-musicd).
 *
 * Owns the playlist scanned from <SHELF_ROOT>/music and all decoders. It has
 * no ALSA/DSP/EQ/volume code: decoded interleaved s16le frames are handed to
 * the system audio service (shelf-audiod) over its PCM socket. The UI only
 * sends commands through /tmp/shelfd.fifo and reads /tmp/shelfd.state and
 * /tmp/shelfd.list, so playback continues while the launcher is on the home
 * screen (or any other foreground view).
 */
#define _GNU_SOURCE
#include "shelf.h"
#include "shelf_audio.h"
#include "shelf_audioc.h"
#include "shelf_library.h"
#include "shelf_aiff.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#define DR_WAV_IMPLEMENTATION
#include "dr_wav.h"
#define DR_FLAC_IMPLEMENTATION
#include "dr_flac.h"
#define DR_MP3_IMPLEMENTATION
#include "dr_mp3.h"

#include "vorbis_decoder.h"
#include "alac_decoder.h"
#include "mp4_demux.h"
#ifdef SHELF_TARGET_AUDIO_DECODERS
#include "aac_decoder.h"
#include "opus_decoder.h"
#endif

#define PERIOD_SIZE 1024

enum {
    MODE_SEQUENTIAL = 0,
    MODE_REPEAT_ALL = 1,
    MODE_REPEAT_ONE = 2,
    MODE_SHUFFLE = 3,
};

enum {
    RGAIN_OFF = 0,
    RGAIN_TRACK = 1,
    RGAIN_ALBUM = 2,
};

enum {
    SLEEP_OFF = 0,
    SLEEP_TRACK = 1,
    SLEEP_TIMER = 2,
};

#define SLEEP_FADE_MS 5000ull

typedef struct {
    pthread_mutex_t lock;
    pthread_mutex_t io_lock;
    pthread_cond_t cond;
    int state;
    int track;
    int total;
    int generation;
    int quit;
    int scanning;
    int scan_found;
    int mode;
    int rgain;
    int seek_req;
    uint64_t seek_ms;
    int * shuffle_order;
    int shuffle_pos;
    int * queue;
    int queue_count;
    int qpos;
    uint64_t position_ms;
    uint64_t duration_ms;
    int resume_pending;
    uint64_t resume_ms;
    char saved_path[SHELF_PATH_LEN];
    uint64_t saved_start_ms;
    uint64_t saved_pos_ms;
    char title[256];
    char error[256];
    shelf_track_t * tracks;
    int capacity;
    /* Sleep timer state */
    int sleep_mode;
    uint64_t sleep_end_ms;
    int sleep_shutdown;
    uint32_t sleep_fired;
    /* Background library rescan handoff */
    int rescan_running;
    int rescan_pending;
    int rescan_thread_active;
    pthread_t rescan_tid;
    shelf_library_t rescan_lib;
    int rescan_cap;
} daemon_t;

typedef struct {
    int type; /* 1 wav, 2 flac, 3 mp3, 4 aac, 5 m4a, 6 opus, 7 vorbis, 8 aiff, 9 alac */
    drwav wav;
    drflac * flac;
    drmp3 mp3;
    vorbis_decoder_wrap_t * vorbis;
    FILE * aiff_fp;
    shelf_aiff_info_t aiff;
    uint8_t * aiff_buf;
    uint64_t aiff_pos;
    alac_decoder_t * alac;
#ifdef SHELF_TARGET_AUDIO_DECODERS
    aac_decoder_t * aac;
    opus_decoder_wrap_t * opus;
#endif
    uint32_t channels;
    uint32_t rate;
    uint64_t total_frames;
    int16_t * tmp;
} decoder_t;

enum {
    TRACK_ENDED = 0,
    TRACK_ABORTED = 1,
    TRACK_FAILED = 2,
};

static uint64_t monotonic_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t) ts.tv_sec * 1000ull + (uint64_t) ts.tv_nsec / 1000000ull;
}

static void single_line(char * text)
{
    for (char * p = text; *p; p++)
        if (*p == '\n' || *p == '\r' || *p == '\t') *p = ' ';
}

static const char * mode_name(int mode)
{
    if (mode == MODE_SEQUENTIAL) return "sequential";
    if (mode == MODE_REPEAT_ONE) return "repeat_one";
    if (mode == MODE_SHUFFLE) return "shuffle";
    return "repeat_all";
}

static int parse_mode(const char * s)
{
    if (!s) return -1;
    if (strcmp(s, "sequential") == 0) return MODE_SEQUENTIAL;
    if (strcmp(s, "repeat_all") == 0) return MODE_REPEAT_ALL;
    if (strcmp(s, "repeat_one") == 0) return MODE_REPEAT_ONE;
    if (strcmp(s, "shuffle") == 0) return MODE_SHUFFLE;
    return -1;
}

static const char * rgain_name(int rgain)
{
    if (rgain == RGAIN_TRACK) return "track";
    if (rgain == RGAIN_ALBUM) return "album";
    return "off";
}

static int parse_rgain(const char * s)
{
    if (!s) return -1;
    if (strcmp(s, "off") == 0) return RGAIN_OFF;
    if (strcmp(s, "track") == 0) return RGAIN_TRACK;
    if (strcmp(s, "album") == 0) return RGAIN_ALBUM;
    return -1;
}

/* -------------------------------------------------------------- playlist */

static void write_list(daemon_t * d)
{
    pthread_mutex_lock(&d->lock);
    shelf_track_t * tracks = d->tracks;
    int total = d->total;
    pthread_mutex_unlock(&d->lock);

    FILE * f = fopen(SHELFD_LIST ".tmp", "w");
    if (!f) {
        shelf_log("cannot write list: %s", strerror(errno));
        return;
    }
    for (int i = 0; i < total; i++) {
        const shelf_track_t * t = &tracks[i];
        char path[SHELF_PATH_LEN], title[256], artist[192], album[192];
        char album_artist[192];
        snprintf(path, sizeof(path), "%s", t->path);
        snprintf(title, sizeof(title), "%s", t->tags.title);
        snprintf(artist, sizeof(artist), "%s", t->tags.artist);
        snprintf(album, sizeof(album), "%s", t->tags.album);
        snprintf(album_artist, sizeof(album_artist), "%s", t->tags.album_artist);
        single_line(path);
        single_line(title);
        single_line(artist);
        single_line(album);
        single_line(album_artist);
        fprintf(f, "%s\t%s\t%s\t%s\t%llu\t%s\t%d\t%s\t%d\t%d\n",
                path, title, artist, album,
                (unsigned long long) t->tags.duration_ms, t->format, t->tags.track,
                album_artist, t->tags.disc, t->tags.year);
    }
    fclose(f);
    rename(SHELFD_LIST ".tmp", SHELFD_LIST);
}

static void write_queue(daemon_t * d)
{
    int count, qpos;
    int * queue;
    pthread_mutex_lock(&d->lock);
    count = d->queue_count;
    qpos = d->qpos;
    queue = d->queue;
    pthread_mutex_unlock(&d->lock);
    (void) qpos;
    FILE * f = fopen(SHELFD_QUEUE ".tmp", "w");
    if (!f) return;
    for (int i = 0; i < count && queue; i++)
        fprintf(f, "%d\n", queue[i]);
    fclose(f);
    rename(SHELFD_QUEUE ".tmp", SHELFD_QUEUE);
}

static const char * sleep_mode_name(int mode)
{
    if (mode == SLEEP_TRACK) return "track";
    if (mode == SLEEP_TIMER) return "timer";
    return "off";
}

static int peek_step_locked(const daemon_t * d, int delta);

static void write_state(daemon_t * d)
{
    int state, track, total, scanning, scan_found, mode, rgain, queue, qpos;
    int sleep_mode, sleep_shutdown;
    uint64_t sleep_end_ms;
    uint32_t sleep_fired;
    uint64_t pos, duration;
    char title[256], error[256];
    char path[SHELF_PATH_LEN], artist[SHELF_ARTIST_LEN], album[SHELF_ALBUM_LEN];
    int prev_track = -1, next_track = -1;
    char prev_title[256], prev_artist[SHELF_ARTIST_LEN];
    char next_title[256], next_artist[SHELF_ARTIST_LEN];
    int track_no = 0;
    char * title_copy = title;
    char * error_copy = error;

    pthread_mutex_lock(&d->lock);
    state = d->state;
    track = d->track;
    total = d->total;
    scanning = d->scanning;
    scan_found = d->scan_found;
    pos = d->position_ms;
    duration = d->duration_ms;
    mode = d->mode;
    rgain = d->rgain;
    queue = d->queue_count;
    qpos = d->qpos;
    sleep_mode = d->sleep_mode;
    sleep_end_ms = d->sleep_end_ms;
    sleep_shutdown = d->sleep_shutdown;
    sleep_fired = d->sleep_fired;
    snprintf(title_copy, sizeof(title), "%s", d->title);
    snprintf(error_copy, sizeof(error), "%s", d->error);
    path[0] = '\0';
    artist[0] = '\0';
    album[0] = '\0';
    prev_title[0] = '\0';
    prev_artist[0] = '\0';
    next_title[0] = '\0';
    next_artist[0] = '\0';
    if (d->tracks && track >= 0 && track < total) {
        shelf_track_t * tr = &d->tracks[track];
        snprintf(path, sizeof(path), "%s", tr->path);
        snprintf(artist, sizeof(artist), "%s", tr->tags.artist);
        snprintf(album, sizeof(album), "%s", tr->tags.album);
        track_no = tr->tags.track;
    }
    prev_track = peek_step_locked(d, -1);
    next_track = peek_step_locked(d, +1);
    if (d->tracks && prev_track >= 0 && prev_track < total) {
        const shelf_track_t * pt = &d->tracks[prev_track];
        if (pt->tags.title[0]) snprintf(prev_title, sizeof(prev_title), "%s", pt->tags.title);
        else shelf_audio_track_title(pt->path, prev_title, sizeof(prev_title));
        snprintf(prev_artist, sizeof(prev_artist), "%s", pt->tags.artist);
    } else {
        prev_track = -1;
    }
    if (d->tracks && next_track >= 0 && next_track < total) {
        const shelf_track_t * nt = &d->tracks[next_track];
        if (nt->tags.title[0]) snprintf(next_title, sizeof(next_title), "%s", nt->tags.title);
        else shelf_audio_track_title(nt->path, next_title, sizeof(next_title));
        snprintf(next_artist, sizeof(next_artist), "%s", nt->tags.artist);
    } else {
        next_track = -1;
    }
    pthread_mutex_unlock(&d->lock);

    int sleep_rem = 0;
    if (sleep_mode == SLEEP_TIMER && sleep_end_ms > 0) {
        uint64_t now = monotonic_ms();
        if (sleep_end_ms > now)
            sleep_rem = (int) ((sleep_end_ms - now + 999ull) / 1000ull);
    } else if (sleep_mode == SLEEP_TRACK) {
        if (duration > pos)
            sleep_rem = (int) ((duration - pos + 999ull) / 1000ull);
    }

    single_line(title);
    single_line(error);
    single_line(path);
    single_line(artist);
    single_line(album);
    single_line(prev_title);
    single_line(prev_artist);
    single_line(next_title);
    single_line(next_artist);
    const char * st = state == SHELF_AUDIO_PLAYING ? "playing" :
                      state == SHELF_AUDIO_PAUSED ? "paused" : "stopped";

    pthread_mutex_lock(&d->io_lock);
    FILE * f = fopen(SHELFD_STATE ".tmp", "w");
    if (!f) {
        pthread_mutex_unlock(&d->io_lock);
        return;
    }
    fprintf(f, "state=%s\n", st);
    fprintf(f, "track=%d\n", track);
    fprintf(f, "total=%d\n", total);
    fprintf(f, "scanning=%d\n", scanning);
    fprintf(f, "scan_found=%d\n", scan_found);
    fprintf(f, "position_ms=%llu\n", (unsigned long long) pos);
    fprintf(f, "duration_ms=%llu\n", (unsigned long long) duration);
    fprintf(f, "title=%s\n", title);
    fprintf(f, "path=%s\n", path);
    fprintf(f, "artist=%s\n", artist);
    fprintf(f, "album=%s\n", album);
    fprintf(f, "track_no=%d\n", track_no);
    fprintf(f, "error=%s\n", error);
    fprintf(f, "mode=%s\n", mode_name(mode));
    fprintf(f, "rgain=%s\n", rgain_name(rgain));
    fprintf(f, "queue=%d\n", queue);
    fprintf(f, "qpos=%d\n", qpos);
    fprintf(f, "sleep_mode=%s\n", sleep_mode_name(sleep_mode));
    fprintf(f, "sleep_rem=%d\n", sleep_rem);
    fprintf(f, "sleep_shutdown=%d\n", sleep_shutdown ? 1 : 0);
    fprintf(f, "sleep_fired=%u\n", (unsigned) sleep_fired);
    fprintf(f, "prev_track=%d\n", prev_track);
    fprintf(f, "prev_title=%s\n", prev_title);
    fprintf(f, "prev_artist=%s\n", prev_artist);
    fprintf(f, "next_track=%d\n", next_track);
    fprintf(f, "next_title=%s\n", next_title);
    fprintf(f, "next_artist=%s\n", next_artist);
    fclose(f);
    rename(SHELFD_STATE ".tmp", SHELFD_STATE);
    pthread_mutex_unlock(&d->io_lock);
}

/* ------------------------------------------------------------- settings */

static void save_config(daemon_t * d)
{
    int mode, rgain;
    bool have_track = false;
    uint64_t last_start = 0, last_pos = 0;
    char last_path[SHELF_PATH_LEN];
    last_path[0] = '\0';

    pthread_mutex_lock(&d->lock);
    mode = d->mode;
    rgain = d->rgain;
    if (d->tracks && d->track >= 0 && d->track < d->total) {
        have_track = true;
        snprintf(last_path, sizeof(last_path), "%s", d->tracks[d->track].path);
        last_start = d->tracks[d->track].start_ms;
        if (d->state != SHELF_AUDIO_STOPPED) last_pos = d->position_ms;
    }
    pthread_mutex_unlock(&d->lock);

    char path[SHELF_PATH_LEN], tmp[SHELF_PATH_LEN + 8];
    shelf_path(path, sizeof(path), "/music.cfg");
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    pthread_mutex_lock(&d->io_lock);
    FILE * f = fopen(tmp, "w");
    if (!f) {
        pthread_mutex_unlock(&d->io_lock);
        shelf_log("cannot write %s: %s", path, strerror(errno));
        return;
    }
    fprintf(f, "# shelf music\n");
    fprintf(f, "mode=%s\n", mode_name(mode));
    fprintf(f, "rgain=%s\n", rgain_name(rgain));
    if (have_track) {
        fprintf(f, "last_path=%s\n", last_path);
        fprintf(f, "last_start_ms=%llu\n", (unsigned long long) last_start);
        fprintf(f, "last_pos_ms=%llu\n", (unsigned long long) last_pos);
    }
    fclose(f);
    rename(tmp, path);
    pthread_mutex_unlock(&d->io_lock);
}

static void load_config(daemon_t * d)
{
    char path[SHELF_PATH_LEN];
    shelf_path(path, sizeof(path), "/music.cfg");
    FILE * f = fopen(path, "r");
    if (!f) return;
    char line[SHELF_PATH_LEN + 128];
    while (fgets(line, sizeof(line), f)) {
        char * nl = strpbrk(line, "\r\n");
        if (nl) *nl = '\0';
        char * eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        const char * key = line;
        const char * val = eq + 1;
        if (strcmp(key, "mode") == 0) {
            int m = parse_mode(val);
            if (m >= 0) d->mode = m;
        } else if (strcmp(key, "rgain") == 0) {
            int rg = parse_rgain(val);
            if (rg >= 0) d->rgain = rg;
        } else if (strcmp(key, "last_path") == 0) {
            snprintf(d->saved_path, sizeof(d->saved_path), "%s", val);
        } else if (strcmp(key, "last_start_ms") == 0) {
            d->saved_start_ms = strtoull(val, NULL, 10);
        } else if (strcmp(key, "last_pos_ms") == 0) {
            d->saved_pos_ms = strtoull(val, NULL, 10);
        }
    }
    fclose(f);
}

/* -------------------------------------------------------------- shuffle */

/* Caller holds d->lock. */
static bool shuffle_build(daemon_t * d)
{
    free(d->shuffle_order);
    d->shuffle_order = NULL;
    d->shuffle_pos = 0;
    int n = d->total;
    if (n <= 0) return false;
    int * ord = (int *) malloc((size_t) n * sizeof(int));
    if (!ord) return false;
    for (int i = 0; i < n; i++) ord[i] = i;
    for (int i = n - 1; i > 0; i--) {
        int j = rand() % (i + 1);
        int t = ord[i];
        ord[i] = ord[j];
        ord[j] = t;
    }
    d->shuffle_order = ord;
    for (int i = 0; i < n; i++)
        if (ord[i] == d->track) { d->shuffle_pos = i; break; }
    return true;
}

/* Caller holds d->lock. */
static void shuffle_sync(daemon_t * d)
{
    if (!d->shuffle_order || d->total <= 0) return;
    if (d->shuffle_pos >= 0 && d->shuffle_pos < d->total &&
        d->shuffle_order[d->shuffle_pos] == d->track)
        return;
    for (int i = 0; i < d->total; i++)
        if (d->shuffle_order[i] == d->track) { d->shuffle_pos = i; return; }
}

/* Next track after `index` finished naturally; -1 ends playback.
 * Caller holds d->lock. */
static int natural_next(daemon_t * d, int index)
{
    if (d->queue_count > 0 && d->queue) {
        if (d->mode == MODE_REPEAT_ONE) return index;
        int pos = d->qpos;
        if (pos < 0 || pos >= d->queue_count) pos = 0;
        if (d->mode == MODE_SHUFFLE) {
            int np = pos;
            if (d->queue_count > 1) {
                do { np = rand() % d->queue_count; } while (np == pos);
            }
            d->qpos = np;
            return d->queue[np];
        }
        int np = pos + 1;
        if (np >= d->queue_count) {
            if (d->mode == MODE_SEQUENTIAL) return -1;
            np = 0;
        }
        d->qpos = np;
        return d->queue[np];
    }
    if (d->total <= 0) return -1;
    if (d->mode == MODE_REPEAT_ONE) return index;
    if (d->mode == MODE_SHUFFLE) {
        if (!d->shuffle_order && !shuffle_build(d))
            return (index + 1) % d->total;
        shuffle_sync(d);
        d->shuffle_pos = (d->shuffle_pos + 1) % d->total;
        return d->shuffle_order[d->shuffle_pos];
    }
    if (index + 1 < d->total) return index + 1;
    if (d->mode == MODE_SEQUENTIAL) return -1;
    return 0;
}

/* Non-mutating preview of manual_step(d, delta); returns -1 if unavailable.
 * Caller holds d->lock. */
static int peek_step_locked(const daemon_t * d, int delta)
{
    if (!d || !d->tracks) return -1;
    int avail = (d->queue_count > 0 && d->queue) ? d->queue_count : d->total;
    if (avail <= 1) return -1;

    if (d->queue_count > 0 && d->queue) {
        int pos = d->qpos;
        if (pos < 0 || pos >= d->queue_count) pos = 0;
        int np = (pos + delta) % d->queue_count;
        if (np < 0) np += d->queue_count;
        int idx = d->queue[np];
        return (idx >= 0 && idx < d->total) ? idx : -1;
    }

    if (d->total <= 1) return -1;
    if (d->mode == MODE_SHUFFLE && d->shuffle_order) {
        int sp = d->shuffle_pos;
        if (sp < 0 || sp >= d->total || d->shuffle_order[sp] != d->track) {
            sp = -1;
            for (int i = 0; i < d->total; i++) {
                if (d->shuffle_order[i] == d->track) { sp = i; break; }
            }
            if (sp < 0) sp = 0;
        }
        int np = (sp + delta) % d->total;
        if (np < 0) np += d->total;
        int idx = d->shuffle_order[np];
        return (idx >= 0 && idx < d->total) ? idx : -1;
    }

    int base = (d->track >= 0 && d->track < d->total) ? d->track : 0;
    int np = (base + delta) % d->total;
    if (np < 0) np += d->total;
    return np;
}

/* Manual next/prev step; repeat_one behaves like repeat_all here.
 * Caller holds d->lock. */
static int manual_step(daemon_t * d, int delta)
{
    if (d->queue_count > 0 && d->queue) {
        int pos = d->qpos;
        if (pos < 0 || pos >= d->queue_count) pos = 0;
        int np = (pos + delta) % d->queue_count;
        if (np < 0) np += d->queue_count;
        d->qpos = np;
        int idx = d->queue[np];
        return (idx >= 0 && idx < d->total) ? idx : 0;
    }
    if (d->total <= 0) return 0;
    int base = (d->track >= 0 && d->track < d->total) ? d->track : 0;
    if (d->mode == MODE_SHUFFLE) {
        if (!d->shuffle_order && !shuffle_build(d)) {
            int np = (base + delta) % d->total;
            return np < 0 ? np + d->total : np;
        }
        shuffle_sync(d);
        int np = (d->shuffle_pos + delta) % d->total;
        if (np < 0) np += d->total;
        d->shuffle_pos = np;
        return d->shuffle_order[d->shuffle_pos];
    }
    int np = (base + delta) % d->total;
    return np < 0 ? np + d->total : np;
}

/* -------------------------------------------------------------- decoders */

static uint32_t aiff_read_pcm(decoder_t * dec, uint32_t frames)
{
    const shelf_aiff_info_t * ai = &dec->aiff;
    if (!dec->aiff_fp || !dec->aiff_buf) return 0;
    if (frames > PERIOD_SIZE) frames = PERIOD_SIZE;
    if (ai->frames > 0) {
        if (dec->aiff_pos >= ai->frames) return 0;
        uint64_t remain = ai->frames - dec->aiff_pos;
        if (frames > remain) frames = (uint32_t) remain;
    }
    size_t bytes = (size_t) (ai->bits / 8);
    size_t frame_bytes = bytes * (size_t) ai->channels;
    if (frame_bytes == 0 || frames == 0) return 0;
    size_t got = fread(dec->aiff_buf, 1, (size_t) frames * frame_bytes, dec->aiff_fp);
    uint32_t nframes = (uint32_t) (got / frame_bytes);
    dec->aiff_pos += nframes;
    size_t samples = (size_t) nframes * (size_t) ai->channels;
    const uint8_t * p = dec->aiff_buf;
    for (size_t i = 0; i < samples; i++) {
        int32_t v;
        if (bytes == 1) {
            v = (int32_t) ((int8_t) p[i]) << 8;
        } else if (bytes == 2) {
            uint16_t u = ai->little_endian
                ? (uint16_t) ((uint16_t) p[i * 2] | ((uint16_t) p[i * 2 + 1] << 8))
                : (uint16_t) (((uint16_t) p[i * 2] << 8) | p[i * 2 + 1]);
            dec->tmp[i] = (int16_t) u;
            continue;
        } else if (bytes == 3) {
            const uint8_t * q = p + i * 3;
            uint32_t u = ai->little_endian
                ? ((uint32_t) q[0] | ((uint32_t) q[1] << 8) | ((uint32_t) q[2] << 16))
                : (((uint32_t) q[0] << 16) | ((uint32_t) q[1] << 8) | q[2]);
            v = (int32_t) (u << 8) >> 16;
        } else {
            const uint8_t * q = p + i * 4;
            uint32_t u = ai->little_endian
                ? ((uint32_t) q[0] | ((uint32_t) q[1] << 8) |
                   ((uint32_t) q[2] << 16) | ((uint32_t) q[3] << 24))
                : (((uint32_t) q[0] << 24) | ((uint32_t) q[1] << 16) |
                   ((uint32_t) q[2] << 8) | q[3]);
            v = (int32_t) u >> 16;
        }
        dec->tmp[i] = (int16_t) v;
    }
    return nframes;
}

static void decoder_close(decoder_t * dec)
{
    if (!dec) return;
    if (dec->type == 1) drwav_uninit(&dec->wav);
    else if (dec->type == 2 && dec->flac) drflac_close(dec->flac);
    else if (dec->type == 3) drmp3_uninit(&dec->mp3);
    else if (dec->type == 7 && dec->vorbis) vorbis_close(dec->vorbis);
    else if (dec->type == 8) {
        if (dec->aiff_fp) fclose(dec->aiff_fp);
        free(dec->aiff_buf);
    } else if (dec->type == 9 && dec->alac) alac_close(dec->alac);
#ifdef SHELF_TARGET_AUDIO_DECODERS
    else if ((dec->type == 4 || dec->type == 5) && dec->aac) aac_close(dec->aac);
    else if (dec->type == 6 && dec->opus) opus_close(dec->opus);
#endif
    free(dec->tmp);
    memset(dec, 0, sizeof(*dec));
}

static bool decoder_open(decoder_t * dec, const char * path)
{
    memset(dec, 0, sizeof(*dec));
    const char * dot = strrchr(path, '.');
    if (!dot) return false;

    if (strcasecmp(dot, ".wav") == 0) {
        if (!drwav_init_file(&dec->wav, path, NULL)) {
            shelf_log("decode: cannot open WAV %s", path);
            return false;
        }
        dec->type = 1;
        dec->channels = dec->wav.channels;
        dec->rate = dec->wav.sampleRate;
        drwav_uint64 frames = 0;
        if (drwav_get_length_in_pcm_frames(&dec->wav, &frames) == DRWAV_SUCCESS)
            dec->total_frames = frames;
    } else if (strcasecmp(dot, ".aif") == 0 || strcasecmp(dot, ".aiff") == 0) {
        dec->aiff_fp = fopen(path, "rb");
        if (!dec->aiff_fp || !shelf_aiff_read_info(dec->aiff_fp, &dec->aiff)) {
            shelf_log("decode: cannot open AIFF %s", path);
            if (dec->aiff_fp) fclose(dec->aiff_fp);
            dec->aiff_fp = NULL;
            return false;
        }
        dec->type = 8;
        dec->channels = (uint32_t) dec->aiff.channels;
        dec->rate = dec->aiff.sample_rate;
        dec->total_frames = dec->aiff.frames;
        dec->aiff_pos = 0;
        if (fseeko(dec->aiff_fp, (off_t) dec->aiff.data_offset, SEEK_SET) != 0) {
            shelf_log("decode: cannot seek AIFF data %s", path);
            fclose(dec->aiff_fp);
            dec->aiff_fp = NULL;
            return false;
        }
        size_t frame_bytes = (size_t) dec->aiff.channels *
                             (size_t) (dec->aiff.bits / 8);
        dec->aiff_buf = (uint8_t *) malloc((size_t) PERIOD_SIZE * frame_bytes);
        if (!dec->aiff_buf) {
            shelf_log("decode: out of memory for AIFF %s", path);
            fclose(dec->aiff_fp);
            dec->aiff_fp = NULL;
            return false;
        }
    } else if (strcasecmp(dot, ".flac") == 0) {
        dec->flac = drflac_open_file(path, NULL);
        if (!dec->flac) {
            shelf_log("decode: cannot open FLAC %s", path);
            return false;
        }
        dec->type = 2;
        dec->channels = dec->flac->channels;
        dec->rate = dec->flac->sampleRate;
        dec->total_frames = dec->flac->totalPCMFrameCount;
    } else if (strcasecmp(dot, ".mp3") == 0) {
        if (!drmp3_init_file(&dec->mp3, path, NULL)) {
            shelf_log("decode: cannot open MP3 %s", path);
            return false;
        }
        dec->type = 3;
        dec->channels = dec->mp3.channels;
        dec->rate = dec->mp3.sampleRate;
        dec->total_frames = drmp3_get_pcm_frame_count(&dec->mp3);
    } else if (strcasecmp(dot, ".ogg") == 0 || strcasecmp(dot, ".oga") == 0) {
        dec->vorbis = vorbis_open_file(path);
        if (!dec->vorbis) {
            shelf_log("decode: cannot open Vorbis %s", path);
            return false;
        }
        dec->type = 7;
        dec->channels = vorbis_get_channels(dec->vorbis);
        dec->rate = vorbis_get_sample_rate(dec->vorbis);
        dec->total_frames = vorbis_get_total_pcm_frame_count(dec->vorbis);
    } else if (strcasecmp(dot, ".m4a") == 0) {
        char fourcc[5] = "";
        bool is_alac = mp4_demux_peek_codec(path, fourcc) && strcmp(fourcc, "alac") == 0;
        if (is_alac) {
            dec->alac = alac_open_file_mp4(path);
            if (!dec->alac) {
                shelf_log("decode: cannot open ALAC %s", path);
                return false;
            }
            dec->type = 9;
            dec->channels = alac_get_channels(dec->alac);
            dec->rate = alac_get_sample_rate(dec->alac);
            dec->total_frames = alac_get_total_pcm_frame_count(dec->alac);
#ifdef SHELF_TARGET_AUDIO_DECODERS
        } else if (strcmp(fourcc, "mp4a") == 0) {
            dec->aac = aac_open_file_mp4(path);
            if (!dec->aac) {
                shelf_log("decode: cannot open M4A AAC %s", path);
                return false;
            }
            dec->type = 5;
            dec->channels = aac_get_channels(dec->aac);
            dec->rate = aac_get_sample_rate(dec->aac);
            dec->total_frames = aac_get_total_pcm_frame_count(dec->aac);
#endif
        } else {
            shelf_log("decode: unsupported M4A codec %s in %s",
                      fourcc[0] ? fourcc : "?", path);
            return false;
        }
#ifdef SHELF_TARGET_AUDIO_DECODERS
    } else if (strcasecmp(dot, ".aac") == 0) {
        dec->aac = aac_open_file(path);
        if (!dec->aac) {
            shelf_log("decode: cannot open AAC %s", path);
            return false;
        }
        dec->type = 4;
        dec->channels = aac_get_channels(dec->aac);
        dec->rate = aac_get_sample_rate(dec->aac);
        dec->total_frames = aac_get_total_pcm_frame_count(dec->aac);
    } else if (strcasecmp(dot, ".opus") == 0) {
        dec->opus = opus_open_file(path);
        if (!dec->opus) {
            shelf_log("decode: cannot open Opus %s", path);
            return false;
        }
        dec->type = 6;
        dec->channels = opus_get_channels(dec->opus);
        dec->rate = opus_get_sample_rate(dec->opus);
        dec->total_frames = opus_get_total_pcm_frame_count(dec->opus);
#else
    } else if (strcasecmp(dot, ".aac") == 0 || strcasecmp(dot, ".opus") == 0) {
        shelf_log("decode: %s: AAC/Opus is only available in the target build", path);
        return false;
#endif
    } else {
        return false;
    }

    if (dec->channels == 0 || dec->rate == 0) {
        shelf_log("decode: %s has no channels/rate", path);
        decoder_close(dec);
        return false;
    }
    dec->tmp = (int16_t *) malloc((size_t) PERIOD_SIZE * dec->channels * sizeof(int16_t));
    if (!dec->tmp) {
        decoder_close(dec);
        return false;
    }
    return true;
}

static uint32_t decoder_read_stereo(decoder_t * dec, int16_t * out, uint32_t frames)
{
    if (dec->type == 9)
        return alac_read_pcm_frames_stereo(dec->alac, out, frames);
    uint64_t got = 0;
    if (dec->type == 1)
        got = drwav_read_pcm_frames_s16(&dec->wav, frames, dec->tmp);
    else if (dec->type == 2)
        got = drflac_read_pcm_frames_s16(dec->flac, frames, dec->tmp);
    else if (dec->type == 3)
        got = drmp3_read_pcm_frames_s16(&dec->mp3, frames, dec->tmp);
    else if (dec->type == 7) {
        decoder_read_result_t r = vorbis_read_pcm_frames_s16(dec->vorbis, frames, dec->tmp);
        got = r.frames;
    } else if (dec->type == 8) {
        got = aiff_read_pcm(dec, frames);
    }
#ifdef SHELF_TARGET_AUDIO_DECODERS
    else if (dec->type == 4 || dec->type == 5) {
        decoder_read_result_t r = aac_read_pcm_frames_s16(dec->aac, frames, dec->tmp);
        got = r.frames;
    } else if (dec->type == 6) {
        decoder_read_result_t r = opus_read_pcm_frames_s16(dec->opus, frames, dec->tmp);
        got = r.frames;
    }
#endif
    if (got == 0) return 0;

    if (dec->channels == 1) {
        for (uint64_t i = 0; i < got; i++) {
            out[i * 2] = dec->tmp[i];
            out[i * 2 + 1] = dec->tmp[i];
        }
    } else if (dec->channels == 2) {
        memcpy(out, dec->tmp, (size_t) got * 2 * sizeof(int16_t));
    } else {
        for (uint64_t i = 0; i < got; i++) {
            out[i * 2] = dec->tmp[i * dec->channels];
            out[i * 2 + 1] = dec->tmp[i * dec->channels + 1];
        }
    }
    return (uint32_t) got;
}

static bool decoder_seek(decoder_t * dec, uint64_t frame)
{
    if (dec->total_frames && frame > dec->total_frames) frame = dec->total_frames;
    if (dec->type == 1)
        return drwav_seek_to_pcm_frame(&dec->wav, frame) == DRWAV_TRUE;
    if (dec->type == 2)
        return drflac_seek_to_pcm_frame(dec->flac, frame) == DRFLAC_TRUE;
    if (dec->type == 3)
        return drmp3_seek_to_pcm_frame(&dec->mp3, frame) == DRMP3_TRUE;
    if (dec->type == 7)
        return vorbis_seek_to_pcm_frame(dec->vorbis, frame);
    if (dec->type == 8) {
        if (!dec->aiff_fp) return false;
        size_t frame_bytes = (size_t) dec->aiff.channels *
                             (size_t) (dec->aiff.bits / 8);
        uint64_t off = dec->aiff.data_offset + frame * frame_bytes;
        if (fseeko(dec->aiff_fp, (off_t) off, SEEK_SET) != 0) return false;
        dec->aiff_pos = frame;
        return true;
    }
    if (dec->type == 9)
        return alac_seek_to_pcm_frame(dec->alac, frame);
#ifdef SHELF_TARGET_AUDIO_DECODERS
    if (dec->type == 4 || dec->type == 5)
        return aac_seek_to_pcm_frame(dec->aac, frame);
    if (dec->type == 6)
        return opus_seek_to_pcm_frame(dec->opus, frame);
#endif
    return false;
}

/* -------------------------------------------------------------- replaygain */

/* Gain in dB chosen from the configured mode; 0 dB when the file carries no
 * usable tag or ReplayGain is off. */
static float track_gain_db(const daemon_t * d, const shelf_tags_t * tags)
{
    float db = 0.0f;
    if (d->rgain == RGAIN_TRACK) {
        if (tags->has_rg_track) db = tags->rg_track_gain;
        else if (tags->has_rg_album) db = tags->rg_album_gain;
    } else if (d->rgain == RGAIN_ALBUM) {
        if (tags->has_rg_album) db = tags->rg_album_gain;
        else if (tags->has_rg_track) db = tags->rg_track_gain;
    }
    if (db < -60.0f) db = -60.0f;
    if (db > 18.0f) db = 18.0f;
    if (fabsf(db) < 0.005f) return 0.0f;
    return db;
}

static int32_t gain_q16_from_db(float db)
{
    if (db == 0.0f) return 65536;
    float lin = powf(10.0f, db / 20.0f);
    int32_t q = (int32_t) (lin * 65536.0f + 0.5f);
    return q > 0 ? q : 65536;
}

static void apply_gain(int16_t * samples, uint32_t frames, int32_t gain_q16)
{
    if (gain_q16 == 65536) return;
    uint32_t n = frames * 2;
    for (uint32_t i = 0; i < n; i++) {
        int64_t v = ((int64_t) samples[i] * gain_q16) >> 16;
        if (v > 32767) v = 32767;
        else if (v < -32768) v = -32768;
        samples[i] = (int16_t) v;
    }
}

/* -------------------------------------------------------------- playback */

/* Waiting for shelf-audiod to finish draining a closed stream so the next
 * open does not see the previous one still active. */
static void wait_stream_end(void)
{
    uint64_t deadline = monotonic_ms() + 2000;
    shelf_audioc_state_t st;
    while (monotonic_ms() < deadline) {
        if (!shelf_audioc_read_state(&st) ||
            !st.streaming || strcmp(st.source, "music") != 0)
            break;
        usleep(10000);
    }
}

typedef struct {
    uint64_t start_frame;
    uint64_t limit_frames; /* frames from start when limited */
    bool limited;
    uint64_t duration_ms;
} segment_t;

static segment_t track_segment(const shelf_track_t * tr, uint32_t rate, uint64_t total_frames)
{
    segment_t s;
    memset(&s, 0, sizeof(s));
    if (!tr || rate == 0) return s;
    bool has_range = tr->cue || tr->start_ms != 0 || tr->end_ms != 0;
    if (!has_range) {
        s.duration_ms = total_frames ? total_frames * 1000ull / rate
                                     : tr->tags.duration_ms;
        return s;
    }
    uint64_t total = total_frames;
    uint64_t start = tr->start_ms * rate / 1000ull;
    if (total && start > total) start = total;
    s.start_frame = start;
    if (tr->end_ms > tr->start_ms) {
        uint64_t end = tr->end_ms * rate / 1000ull;
        if (total && end > total) end = total;
        s.limited = true;
        s.limit_frames = end > start ? end - start : 0;
    } else if (total) {
        s.limited = true;
        s.limit_frames = total > start ? total - start : 0;
    }
    if (s.limited)
        s.duration_ms = s.limit_frames * 1000ull / rate;
    else if (tr->end_ms > tr->start_ms)
        s.duration_ms = tr->end_ms - tr->start_ms;
    else if (total > start)
        s.duration_ms = (total - start) * 1000ull / rate;
    else
        s.duration_ms = tr->tags.duration_ms;
    return s;
}

static uint64_t segment_total_frames(const segment_t * seg, const decoder_t * dec)
{
    if (seg->limited) return seg->limit_frames;
    if (dec->total_frames > seg->start_frame)
        return dec->total_frames - seg->start_frame;
    return 0;
}

static uint32_t fade_frames_for(uint32_t rate)
{
    if (rate == 0) return 0;
    shelf_audioc_state_t st;
    if (!shelf_audioc_read_state(&st) || !st.fade_enabled || st.fade_ms <= 0)
        return 0;
    int ms = st.fade_ms;
    if (ms > 2000) ms = 2000;
    uint32_t f = (uint32_t) ((uint64_t) rate * (uint32_t) ms / 1000ull);
    return f < 2 ? 2 : f;
}

static void apply_fade_frames(int16_t * out, uint32_t frames, uint32_t fade_frames,
                              uint32_t * fade_in_left, uint64_t pos_frames,
                              uint64_t total_seg_frames)
{
    for (uint32_t k = 0; k < frames; k++) {
        float g = 1.0f;
        if (*fade_in_left > 0) {
            uint64_t done = (uint64_t) fade_frames - *fade_in_left;
            float gi = (float) (done + 1) / (float) fade_frames;
            if (gi < g) g = gi;
            (*fade_in_left)--;
        }
        if (total_seg_frames) {
            uint64_t cur = pos_frames + k;
            if (cur < total_seg_frames) {
                uint64_t rem = total_seg_frames - cur;
                if (rem <= fade_frames) {
                    float go = (float) rem / (float) fade_frames;
                    if (go < g) g = go;
                }
            }
        }
        if (g < 1.0f) {
            int32_t l = (int32_t) ((float) out[k * 2] * g);
            int32_t r = (int32_t) ((float) out[k * 2 + 1] * g);
            if (l > 32767) l = 32767;
            else if (l < -32768) l = -32768;
            if (r > 32767) r = 32767;
            else if (r < -32768) r = -32768;
            out[k * 2] = (int16_t) l;
            out[k * 2 + 1] = (int16_t) r;
        }
    }
}

static int play_from(daemon_t * d, int index, int generation)
{
    shelf_track_t * cur_tr = (shelf_track_t *) malloc(sizeof(*cur_tr));
    if (!cur_tr) return TRACK_FAILED;

    int total_snap = 0;
    pthread_mutex_lock(&d->lock);
    if (!d->tracks || index < 0 || index >= d->total) {
        pthread_mutex_unlock(&d->lock);
        free(cur_tr);
        return TRACK_FAILED;
    }
    *cur_tr = d->tracks[index];
    total_snap = d->total;
    pthread_mutex_unlock(&d->lock);

    decoder_t dec;
    if (!decoder_open(&dec, cur_tr->path)) {
        pthread_mutex_lock(&d->lock);
        snprintf(d->error, sizeof(d->error), "cannot open %.200s", cur_tr->tags.title);
        pthread_mutex_unlock(&d->lock);
        free(cur_tr);
        return TRACK_FAILED;
    }

    segment_t seg = track_segment(cur_tr, dec.rate, dec.total_frames);
    uint64_t duration_ms = seg.duration_ms;
    uint64_t start_offset_frames = 0;
    pthread_mutex_lock(&d->lock);
    if (d->resume_pending && index == d->track && !d->quit && d->generation == generation) {
        uint64_t rms = d->resume_ms;
        d->resume_pending = 0;
        d->resume_ms = 0;
        if (duration_ms && rms > duration_ms) rms = duration_ms;
        start_offset_frames = dec.rate ? rms * dec.rate / 1000ull : 0;
        if (seg.limited && start_offset_frames > seg.limit_frames)
            start_offset_frames = seg.limit_frames;
    }
    pthread_mutex_unlock(&d->lock);
    uint64_t seek_frame = seg.start_frame + start_offset_frames;
    if (seek_frame > 0 && !decoder_seek(&dec, seek_frame)) {
        shelf_log("seek: decoder could not seek to frame %llu",
                  (unsigned long long) seek_frame);
        decoder_close(&dec);
        pthread_mutex_lock(&d->lock);
        snprintf(d->error, sizeof(d->error), "cannot seek %.200s", cur_tr->tags.title);
        pthread_mutex_unlock(&d->lock);
        free(cur_tr);
        return TRACK_FAILED;
    }
    uint64_t initial_pos_ms = dec.rate ? start_offset_frames * 1000ull / dec.rate : 0;
    int stream = shelf_audioc_stream_open(dec.rate, 2, "s16le", "music", 0);
    if (stream < 0) {
        decoder_close(&dec);
        pthread_mutex_lock(&d->lock);
        snprintf(d->error, sizeof(d->error), "audio service unavailable");
        pthread_mutex_unlock(&d->lock);
        free(cur_tr);
        return TRACK_FAILED;
    }

    pthread_mutex_lock(&d->lock);
    if (d->quit || d->generation != generation) {
        pthread_mutex_unlock(&d->lock);
        shelf_audioc_stream_abort();
        close(stream);
        decoder_close(&dec);
        free(cur_tr);
        return TRACK_ABORTED;
    }
    d->position_ms = initial_pos_ms;
    d->duration_ms = duration_ms;
    snprintf(d->title, sizeof(d->title), "%s", cur_tr->tags.title);
    d->error[0] = '\0';
    float gain_db = track_gain_db(d, &cur_tr->tags);
    int32_t gain_q16 = gain_q16_from_db(gain_db);
    int last_rgain = d->rgain;
    pthread_mutex_unlock(&d->lock);

    shelf_log("play [%d/%d] %s (%uHz, %u ch, %llu ms)",
              index + 1, total_snap, cur_tr->tags.title, dec.rate, dec.channels,
              (unsigned long long) duration_ms);
    if (gain_db != 0.0f) shelf_log("replaygain: %+.2f dB", gain_db);

    int16_t * out = (int16_t *) malloc((size_t) PERIOD_SIZE * 2 * sizeof(int16_t));
    if (!out) {
        shelf_audioc_stream_abort();
        close(stream);
        decoder_close(&dec);
        free(cur_tr);
        pthread_mutex_lock(&d->lock);
        snprintf(d->error, sizeof(d->error), "out of memory");
        pthread_mutex_unlock(&d->lock);
        return TRACK_FAILED;
    }

    int result = TRACK_ABORTED;
    uint64_t pos_frames = start_offset_frames;
    uint32_t fade_frames = fade_frames_for(dec.rate);
    uint32_t fade_in_left = fade_frames;
    uint64_t total_seg_frames = segment_total_frames(&seg, &dec);
    bool was_paused = false;
    for (;;) {
        pthread_mutex_lock(&d->lock);
        int quit = d->quit;
        int cur_gen = d->generation;
        int state = d->state;
        bool seek = d->seek_req;
        uint64_t seek_ms = d->seek_ms;
        int sleep_mode = d->sleep_mode;
        uint64_t sleep_end_ms = d->sleep_end_ms;
        if (d->rgain != last_rgain) {
            last_rgain = d->rgain;
            gain_db = track_gain_db(d, &cur_tr->tags);
            gain_q16 = gain_q16_from_db(gain_db);
        }
        if (seek) d->seek_req = 0;
        pthread_mutex_unlock(&d->lock);

        if (quit || cur_gen != generation || state == SHELF_AUDIO_STOPPED) {
            result = TRACK_ABORTED;
            break;
        }

        if (seek) {
            if (duration_ms && seek_ms > duration_ms) seek_ms = duration_ms;
            uint64_t target_frame = dec.rate ? seek_ms * dec.rate / 1000ull : 0;
            if (seg.limited && target_frame > seg.limit_frames)
                target_frame = seg.limit_frames;
            /* Restart the PCM stream so audio queued at the old position is
             * dropped instead of played before the new one. */
            shelf_audioc_stream_abort();
            close(stream);
            stream = shelf_audioc_stream_open(dec.rate, 2, "s16le", "music", 0);
            if (stream < 0) {
                pthread_mutex_lock(&d->lock);
                if (d->generation == generation && d->error[0] == '\0')
                    snprintf(d->error, sizeof(d->error), "audio service unavailable");
                pthread_mutex_unlock(&d->lock);
                result = TRACK_FAILED;
                break;
            }
            if (!decoder_seek(&dec, seg.start_frame + target_frame))
                shelf_log("seek: decoder could not seek to frame %llu",
                          (unsigned long long) (seg.start_frame + target_frame));
            pos_frames = target_frame;
            fade_in_left = fade_frames;
            was_paused = false;
            uint64_t pos_ms = dec.rate ? pos_frames * 1000ull / dec.rate : 0;
            if (duration_ms && pos_ms > duration_ms) pos_ms = duration_ms;
            pthread_mutex_lock(&d->lock);
            if (d->generation == generation) d->position_ms = pos_ms;
            pthread_mutex_unlock(&d->lock);
            shelf_log("seek to %llu ms", (unsigned long long) pos_ms);
            continue;
        }

        if (state == SHELF_AUDIO_PAUSED) {
            was_paused = true;
            usleep(20000);
            continue;
        }
        if (was_paused) {
            was_paused = false;
            fade_in_left = fade_frames;
        }

        /* Timed sleep timer check before decoding the next chunk. */
        if (sleep_mode == SLEEP_TIMER && sleep_end_ms > 0) {
            uint64_t now_t = monotonic_ms();
            if (now_t >= sleep_end_ms) {
                bool fired = false;
                pthread_mutex_lock(&d->lock);
                if (d->sleep_mode == SLEEP_TIMER && d->sleep_end_ms == sleep_end_ms) {
                    d->sleep_mode = SLEEP_OFF;
                    d->sleep_end_ms = 0;
                    d->sleep_fired++;
                    if (d->state == SHELF_AUDIO_PLAYING)
                        d->state = SHELF_AUDIO_PAUSED;
                    fired = true;
                }
                pthread_mutex_unlock(&d->lock);
                if (fired) {
                    shelf_log("sleep: timer expired, paused");
                    save_config(d);
                    write_state(d);
                }
                continue;
            }
        }

        uint32_t want = PERIOD_SIZE;
        if (seg.limited) {
            uint64_t remain = seg.limit_frames > pos_frames ? seg.limit_frames - pos_frames : 0;
            if (remain < want) want = (uint32_t) remain;
        }
        uint32_t frames = want ? decoder_read_stereo(&dec, out, want) : 0;
        if (frames == 0) {
            /* End of track: choose the next one under the lock so commands
             * arriving at the boundary are not lost. */
            int next = -1;
            bool sleep_track_fired = false;
            pthread_mutex_lock(&d->lock);
            if (!d->quit && d->generation == generation && d->state != SHELF_AUDIO_STOPPED) {
                int cur_idx = (d->track >= 0 && d->track < d->total) ? d->track : index;
                next = natural_next(d, cur_idx);
                d->seek_req = 0;
                if (d->sleep_mode == SLEEP_TRACK) {
                    d->sleep_mode = SLEEP_OFF;
                    d->sleep_end_ms = 0;
                    d->sleep_fired++;
                    sleep_track_fired = true;
                    if (next >= 0 && d->tracks && next < d->total) {
                        d->track = next;
                        d->position_ms = 0;
                        d->duration_ms = d->tracks[next].tags.duration_ms;
                        snprintf(d->title, sizeof(d->title), "%s", d->tracks[next].tags.title);
                        d->state = SHELF_AUDIO_PAUSED;
                        d->resume_pending = 1;
                        d->resume_ms = 0;
                        d->generation++;
                    } else {
                        d->state = SHELF_AUDIO_STOPPED;
                        d->position_ms = 0;
                        d->resume_pending = 0;
                        d->resume_ms = 0;
                    }
                    next = -1;
                } else if (next < 0 || !d->tracks || next >= d->total) {
                    d->state = SHELF_AUDIO_STOPPED;
                    d->position_ms = 0;
                    d->resume_pending = 0;
                    d->resume_ms = 0;
                    next = -1;
                } else {
                    d->track = next;
                    d->generation++;
                    generation = d->generation;
                    *cur_tr = d->tracks[next];
                    total_snap = d->total;
                }
            }
            pthread_mutex_unlock(&d->lock);

            if (sleep_track_fired) {
                shelf_log("sleep: end-of-track reached, paused");
                save_config(d);
                write_state(d);
                result = TRACK_ENDED;
                break;
            }
            if (next < 0) {
                result = TRACK_ENDED;
                break;
            }

            decoder_t ndec;
            if (!decoder_open(&ndec, cur_tr->path)) {
                pthread_mutex_lock(&d->lock);
                if (d->generation == generation) {
                    snprintf(d->error, sizeof(d->error), "cannot open %.200s",
                             cur_tr->tags.title);
                    d->state = SHELF_AUDIO_STOPPED;
                }
                pthread_mutex_unlock(&d->lock);
                result = TRACK_FAILED;
                break;
            }
            segment_t nseg = track_segment(cur_tr, ndec.rate, ndec.total_frames);
            if (nseg.start_frame > 0 && !decoder_seek(&ndec, nseg.start_frame)) {
                shelf_log("seek: decoder could not seek to track start frame %llu",
                          (unsigned long long) nseg.start_frame);
                decoder_close(&ndec);
                pthread_mutex_lock(&d->lock);
                if (d->generation == generation) {
                    snprintf(d->error, sizeof(d->error), "cannot seek %.200s",
                             cur_tr->tags.title);
                    d->state = SHELF_AUDIO_STOPPED;
                }
                pthread_mutex_unlock(&d->lock);
                result = TRACK_FAILED;
                break;
            }
            uint64_t ndur = nseg.duration_ms;
            bool same_rate = ndec.rate == dec.rate;
            if (!same_rate) {
                close(stream);
                wait_stream_end();
                stream = shelf_audioc_stream_open(ndec.rate, 2, "s16le", "music", 0);
                if (stream < 0) {
                    decoder_close(&ndec);
                    pthread_mutex_lock(&d->lock);
                    if (d->generation == generation && d->error[0] == '\0') {
                        snprintf(d->error, sizeof(d->error), "audio service unavailable");
                        d->state = SHELF_AUDIO_STOPPED;
                    }
                    pthread_mutex_unlock(&d->lock);
                    result = TRACK_FAILED;
                    break;
                }
            }
            decoder_close(&dec);
            dec = ndec;
            seg = nseg;
            index = next;
            pos_frames = 0;
            duration_ms = ndur;
            fade_frames = fade_frames_for(dec.rate);
            fade_in_left = fade_frames;
            total_seg_frames = segment_total_frames(&seg, &dec);
            was_paused = false;
            pthread_mutex_lock(&d->lock);
            if (d->generation == generation) {
                d->position_ms = 0;
                d->duration_ms = ndur;
                snprintf(d->title, sizeof(d->title), "%s", cur_tr->tags.title);
                last_rgain = d->rgain;
                gain_db = track_gain_db(d, &cur_tr->tags);
                gain_q16 = gain_q16_from_db(gain_db);
            }
            pthread_mutex_unlock(&d->lock);
            shelf_log("play [%d/%d] %s (%uHz, %u ch, %llu ms)%s",
                      index + 1, total_snap, cur_tr->tags.title, dec.rate, dec.channels,
                      (unsigned long long) ndur, same_rate ? " (gapless)" : "");
            if (gain_db != 0.0f) shelf_log("replaygain: %+.2f dB", gain_db);
            continue;
        }

        if (frames > 0 && fade_frames > 0)
            apply_fade_frames(out, frames, fade_frames, &fade_in_left,
                              pos_frames, total_seg_frames);
        if (gain_q16 != 65536) apply_gain(out, frames, gain_q16);

        /* 5-second smooth software fade-out as timed sleep timer approaches zero. */
        if (frames > 0 && sleep_mode == SLEEP_TIMER && sleep_end_ms > 0) {
            uint64_t now_t = monotonic_ms();
            uint64_t rem_ms = sleep_end_ms > now_t ? sleep_end_ms - now_t : 0;
            if (rem_ms <= SLEEP_FADE_MS) {
                float chunk_ms = dec.rate ? ((float) frames * 1000.0f / (float) dec.rate) : 0.0f;
                float g0 = (float) rem_ms / (float) SLEEP_FADE_MS;
                float rem_end = (float) rem_ms - chunk_ms;
                if (rem_end < 0.0f) rem_end = 0.0f;
                float g1 = rem_end / (float) SLEEP_FADE_MS;
                if (g0 > 1.0f) g0 = 1.0f;
                if (g1 > 1.0f) g1 = 1.0f;
                float inv = 1.0f / (float) frames;
                for (uint32_t k = 0; k < frames; k++) {
                    float g = g0 + (g1 - g0) * ((float) k * inv);
                    out[k * 2] = (int16_t) ((float) out[k * 2] * g);
                    out[k * 2 + 1] = (int16_t) ((float) out[k * 2 + 1] * g);
                }
            }
        }

        if (shelf_audioc_stream_write(stream, out, frames, 2) != 0) {
            result = TRACK_FAILED;
            break;
        }
        pos_frames += frames;

        uint64_t pos_ms = dec.rate ? pos_frames * 1000ull / dec.rate : 0;
        if (duration_ms && pos_ms > duration_ms) pos_ms = duration_ms;
        pthread_mutex_lock(&d->lock);
        if (d->generation == generation && !d->quit && d->state != SHELF_AUDIO_STOPPED)
            d->position_ms = pos_ms;
        pthread_mutex_unlock(&d->lock);
    }

    if (result == TRACK_ABORTED) {
        /* Drop the stream immediately so stop/next/skip does not drain the
         * buffered tail. */
        shelf_audioc_stream_abort();
    }
    if (result == TRACK_FAILED) {
        pthread_mutex_lock(&d->lock);
        if (d->generation == generation) {
            if (d->error[0] == '\0')
                snprintf(d->error, sizeof(d->error), "playback failed");
            d->state = SHELF_AUDIO_STOPPED;
        }
        pthread_mutex_unlock(&d->lock);
    }

    close(stream);
    if (result == TRACK_ENDED) wait_stream_end();
    decoder_close(&dec);
    free(out);
    free(cur_tr);
    return result;
}

static void * play_thread(void * arg)
{
    daemon_t * d = (daemon_t *) arg;
    for (;;) {
        pthread_mutex_lock(&d->lock);
        while (!d->quit &&
               (d->state == SHELF_AUDIO_STOPPED ||
                (d->state == SHELF_AUDIO_PAUSED && d->resume_pending)))
            pthread_cond_wait(&d->cond, &d->lock);
        if (d->quit) {
            pthread_mutex_unlock(&d->lock);
            break;
        }
        int generation = d->generation;
        int index = d->track;
        int total = d->total;
        pthread_mutex_unlock(&d->lock);

        if (index < 0 || index >= total) {
            pthread_mutex_lock(&d->lock);
            if (d->generation == generation) d->state = SHELF_AUDIO_STOPPED;
            pthread_mutex_unlock(&d->lock);
            continue;
        }

        int result = play_from(d, index, generation);

        pthread_mutex_lock(&d->lock);
        if (d->quit) {
            pthread_mutex_unlock(&d->lock);
            break;
        }
        if (d->generation == generation && result != TRACK_ABORTED)
            d->state = SHELF_AUDIO_STOPPED;
        pthread_mutex_unlock(&d->lock);
    }
    return NULL;
}

/* -------------------------------------------------------------- commands */

/* Caller holds d->lock. */
static int queue_find_locked(const daemon_t * d, int global_index)
{
    for (int i = 0; i < d->queue_count; i++)
        if (d->queue && d->queue[i] == global_index) return i;
    return -1;
}

/* Caller holds d->lock. */
static void queue_drop_locked(daemon_t * d)
{
    free(d->queue);
    d->queue = NULL;
    d->queue_count = 0;
    d->qpos = 0;
}

/* Caller holds d->lock. */
static bool queue_load_file_locked(daemon_t * d)
{
    FILE * f = fopen(SHELFD_QUEUE_REQ, "r");
    if (!f) return false;
    int cap = 64, n = 0;
    int * list = (int *) malloc((size_t) cap * sizeof(int));
    if (!list) { fclose(f); return false; }
    char line[64];
    while (fgets(line, sizeof(line), f)) {
        int idx = atoi(line);
        if (idx < 0 || idx >= d->total) continue;
        if (n == cap) {
            int ncap = cap * 2;
            int * grown = (int *) realloc(list, (size_t) ncap * sizeof(int));
            if (!grown) break;
            list = grown;
            cap = ncap;
        }
        list[n++] = idx;
    }
    fclose(f);
    unlink(SHELFD_QUEUE_REQ);
    free(d->queue);
    d->queue = list;
    d->queue_count = n;
    d->qpos = 0;
    if (n <= 0) {
        free(d->queue);
        d->queue = NULL;
        d->queue_count = 0;
        return true;
    }
    int pos = queue_find_locked(d, d->track);
    d->qpos = pos >= 0 ? pos : 0;
    return true;
}

static void path_format_name(const char * path, char out[8])
{
    const char * dot = path ? strrchr(path, '.') : NULL;
    if (!dot) { snprintf(out, 8, "%s", "pcm"); return; }
    if (strcasecmp(dot, ".flac") == 0) snprintf(out, 8, "flac");
    else if (strcasecmp(dot, ".mp3") == 0) snprintf(out, 8, "mp3");
    else if (strcasecmp(dot, ".wav") == 0) snprintf(out, 8, "wav");
    else if (strcasecmp(dot, ".aif") == 0 || strcasecmp(dot, ".aiff") == 0) snprintf(out, 8, "aiff");
    else if (strcasecmp(dot, ".aac") == 0) snprintf(out, 8, "aac");
    else if (strcasecmp(dot, ".m4a") == 0) snprintf(out, 8, "m4a");
    else if (strcasecmp(dot, ".opus") == 0) snprintf(out, 8, "opus");
    else if (strcasecmp(dot, ".ogg") == 0 || strcasecmp(dot, ".oga") == 0) snprintf(out, 8, "ogg");
    else snprintf(out, 8, "pcm");
}

/* Caller holds d->lock. Inserts `lib_idx` right after current track or appends
 * at tail without interrupting active playback. */
static bool queue_add_track_locked(daemon_t * d, int lib_idx, bool insert_next)
{
    if (lib_idx < 0 || lib_idx >= d->total || !d->tracks) return false;
    if (d->queue_count <= 0 || !d->queue) {
        if ((d->state == SHELF_AUDIO_PLAYING || d->state == SHELF_AUDIO_PAUSED) &&
            d->track >= 0 && d->track < d->total) {
            int * q = (int *) malloc(2 * sizeof(int));
            if (!q) return false;
            q[0] = d->track;
            q[1] = lib_idx;
            free(d->queue);
            d->queue = q;
            d->queue_count = 2;
            d->qpos = 0;
        } else {
            int * q = (int *) malloc(sizeof(int));
            if (!q) return false;
            q[0] = lib_idx;
            free(d->queue);
            d->queue = q;
            d->queue_count = 1;
            d->qpos = 0;
            d->track = lib_idx;
            d->position_ms = 0;
            d->resume_pending = 0;
            d->resume_ms = 0;
            d->duration_ms = d->tracks[lib_idx].tags.duration_ms;
            snprintf(d->title, sizeof(d->title), "%s", d->tracks[lib_idx].tags.title);
        }
        return true;
    }
    int * grown = (int *) realloc(d->queue, (size_t) (d->queue_count + 1) * sizeof(int));
    if (!grown) return false;
    d->queue = grown;
    if (insert_next) {
        int pos = d->qpos;
        if (pos < 0) pos = 0;
        if (pos >= d->queue_count) pos = d->queue_count - 1;
        int ins = pos + 1;
        if (ins < d->queue_count) {
            memmove(&d->queue[ins + 1], &d->queue[ins],
                    (size_t) (d->queue_count - ins) * sizeof(int));
        }
        d->queue[ins] = lib_idx;
        d->queue_count++;
    } else {
        d->queue[d->queue_count++] = lib_idx;
    }
    return true;
}

/* ----------------------------------------------------- background rescan */

static bool rescan_progress_cb(int found, void * user)
{
    daemon_t * d = (daemon_t *) user;
    pthread_mutex_lock(&d->lock);
    d->scan_found = found;
    int quit = d->quit;
    pthread_mutex_unlock(&d->lock);
    write_state(d);
    return !quit;
}

static void * rescan_thread(void * arg)
{
    daemon_t * d = (daemon_t *) arg;
    shelf_library_t lib;
    memset(&lib, 0, sizeof(lib));
    bool ok = shelf_library_scan_ex(&lib, rescan_progress_cb, d);
    int cap = lib.count;
    if (ok) {
        int ncap = lib.count + 64;
        shelf_track_t * grown = (shelf_track_t *) realloc(lib.tracks,
                                                          (size_t) ncap * sizeof(*grown));
        if (grown) {
            lib.tracks = grown;
            cap = ncap;
            memset(grown + lib.count, 0, 64 * sizeof(*grown));
        }
    }
    bool notify_abort = false;
    pthread_mutex_lock(&d->lock);
    if (ok && !d->quit) {
        d->rescan_lib = lib;
        d->rescan_cap = cap;
        d->scan_found = lib.count;
        d->rescan_pending = 1;
    } else {
        shelf_library_free(&lib);
        d->scanning = 0;
        notify_abort = !d->quit;
    }
    d->rescan_running = 0;
    pthread_mutex_unlock(&d->lock);
    if (notify_abort) write_state(d);
    return NULL;
}

static int find_track_match(const shelf_track_t * list, int count,
                            const char * path, uint64_t start_ms)
{
    if (!list || !path || !path[0]) return -1;
    int fallback = -1;
    for (int i = 0; i < count; i++) {
        if (strcmp(list[i].path, path) != 0) continue;
        if (fallback < 0) fallback = i;
        if (list[i].start_ms == start_ms) return i;
    }
    return fallback;
}

static void apply_rescan_result(daemon_t * d)
{
    if (d->rescan_thread_active) {
        pthread_join(d->rescan_tid, NULL);
        d->rescan_thread_active = 0;
    }
    shelf_track_t * old_tracks = NULL;
    bool queue_changed = false;

    pthread_mutex_lock(&d->lock);
    if (!d->rescan_pending) {
        pthread_mutex_unlock(&d->lock);
        return;
    }
    shelf_track_t * new_tracks = d->rescan_lib.tracks;
    int new_count = d->rescan_lib.count;
    int new_cap = d->rescan_cap;
    d->rescan_lib.tracks = NULL;
    d->rescan_lib.count = 0;
    d->rescan_cap = 0;
    d->rescan_pending = 0;

    char cur_path[SHELF_PATH_LEN] = "";
    uint64_t cur_start = 0;
    if (d->tracks && d->track >= 0 && d->track < d->total) {
        snprintf(cur_path, sizeof(cur_path), "%s", d->tracks[d->track].path);
        cur_start = d->tracks[d->track].start_ms;
    }

    /* Remap active playback queue indices to the new library ordering. */
    if (d->queue && d->queue_count > 0 && d->tracks) {
        int * nq = (int *) malloc((size_t) d->queue_count * sizeof(int));
        if (nq) {
            int nn = 0;
            int new_qpos = 0;
            bool qpos_mapped = false;
            for (int i = 0; i < d->queue_count; i++) {
                int old_idx = d->queue[i];
                if (old_idx < 0 || old_idx >= d->total) continue;
                int mapped = find_track_match(new_tracks, new_count,
                                              d->tracks[old_idx].path,
                                              d->tracks[old_idx].start_ms);
                if (mapped < 0) continue;
                if (i == d->qpos) {
                    new_qpos = nn;
                    qpos_mapped = true;
                }
                nq[nn++] = mapped;
            }
            free(d->queue);
            if (nn > 0) {
                d->queue = nq;
                d->queue_count = nn;
                d->qpos = qpos_mapped ? new_qpos : (d->qpos < nn ? d->qpos : 0);
            } else {
                free(nq);
                d->queue = NULL;
                d->queue_count = 0;
                d->qpos = 0;
            }
            queue_changed = true;
        } else {
            queue_drop_locked(d);
            queue_changed = true;
        }
    }

    old_tracks = d->tracks;
    d->tracks = new_tracks;
    d->total = new_count;
    d->capacity = new_cap;

    int mapped_cur = find_track_match(new_tracks, new_count, cur_path, cur_start);
    bool idle_or_pending = (d->state == SHELF_AUDIO_STOPPED) ||
                           (d->state == SHELF_AUDIO_PAUSED && d->resume_pending);
    if (mapped_cur >= 0) {
        d->track = mapped_cur;
        if (idle_or_pending && new_tracks) {
            d->duration_ms = new_tracks[mapped_cur].tags.duration_ms;
            snprintf(d->title, sizeof(d->title), "%s", new_tracks[mapped_cur].tags.title);
            if (d->duration_ms && d->position_ms > d->duration_ms)
                d->position_ms = d->duration_ms;
            if (d->duration_ms && d->resume_ms > d->duration_ms)
                d->resume_ms = d->duration_ms;
        }
    } else if (new_count <= 0) {
        d->track = 0;
        if (idle_or_pending) {
            d->state = SHELF_AUDIO_STOPPED;
            d->position_ms = 0;
            d->duration_ms = 0;
            d->resume_pending = 0;
            d->resume_ms = 0;
            d->title[0] = '\0';
        }
    } else if (idle_or_pending) {
        int next_idx = (d->queue && d->queue_count > 0 &&
                        d->qpos >= 0 && d->qpos < d->queue_count)
                       ? d->queue[d->qpos] : 0;
        if (next_idx < 0 || next_idx >= new_count) next_idx = 0;
        d->track = next_idx;
        d->state = SHELF_AUDIO_STOPPED;
        d->position_ms = 0;
        d->resume_pending = 0;
        d->resume_ms = 0;
        d->duration_ms = new_tracks[next_idx].tags.duration_ms;
        snprintf(d->title, sizeof(d->title), "%s", new_tracks[next_idx].tags.title);
    } else if (d->track < 0 || d->track >= new_count) {
        d->track = 0;
    }

    if (d->mode == MODE_SHUFFLE) {
        shuffle_build(d);
    } else {
        free(d->shuffle_order);
        d->shuffle_order = NULL;
        d->shuffle_pos = 0;
    }
    int logged_track = d->track;
    d->scanning = 0;
    d->scan_found = new_count;
    pthread_mutex_unlock(&d->lock);

    free(old_tracks);
    write_list(d);
    if (queue_changed) write_queue(d);
    write_state(d);
    shelf_log("rescan: applied %d tracks (current track=%d)", new_count, logged_track);
}

static bool parse_int_arg(const char * s, int * out)
{
    if (!s || !out) return false;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return false;
    char * end = NULL;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (end == s || errno == ERANGE || v < INT_MIN || v > INT_MAX) return false;
    while (*end == ' ' || *end == '\t') end++;
    if (*end != '\0') return false;
    *out = (int) v;
    return true;
}

static void handle_command(daemon_t * d, char * line)
{
    char * nl = strpbrk(line, "\r\n");
    if (nl) *nl = '\0';
    if (!line[0]) return;
    shelf_log("command: %s", line);

    bool save = false;
    bool save_queue = false;
    bool save_list = false;
    bool start_rescan = false;
    pthread_mutex_lock(&d->lock);
    if (strcmp(line, "play") == 0) {
        if (d->total > 0) {
            if (d->queue_count > 0) {
                int pos = queue_find_locked(d, d->track);
                if (pos >= 0) d->qpos = pos;
            }
            d->state = SHELF_AUDIO_PLAYING;
            d->generation++;
            d->seek_req = 0;
            save = true;
        } else {
            snprintf(d->error, sizeof(d->error), "no tracks");
        }
    } else if (strncmp(line, "play ", 5) == 0) {
        int index = -1;
        if (parse_int_arg(line + 5, &index) && index >= 0 && index < d->total) {
            if (d->queue_count > 0) {
                int pos = queue_find_locked(d, index);
                if (pos >= 0) {
                    d->qpos = pos;
                } else {
                    queue_drop_locked(d);
                    save_queue = true;
                }
            }
            d->track = index;
            d->state = SHELF_AUDIO_PLAYING;
            d->generation++;
            d->seek_req = 0;
            d->resume_pending = 0;
            d->resume_ms = 0;
            d->position_ms = 0;
            d->duration_ms = d->tracks[index].tags.duration_ms;
            snprintf(d->title, sizeof(d->title), "%s", d->tracks[index].tags.title);
            if (d->mode == MODE_SHUFFLE) shuffle_sync(d);
            save = true;
        } else {
            snprintf(d->error, sizeof(d->error), "bad track index");
        }
    } else if (strncmp(line, "play_path ", 10) == 0) {
        const char * path = line + 10;
        struct stat pst;
        if (path[0] && stat(path, &pst) == 0 && S_ISREG(pst.st_mode)) {
            int index = -1;
            for (int i = 0; i < d->total; i++) {
                if (strcmp(d->tracks[i].path, path) == 0) { index = i; break; }
            }
            bool added = false;
            if (index < 0 && d->total < d->capacity) {
                index = d->total;
                shelf_track_t * tr = &d->tracks[index];
                memset(tr, 0, sizeof(*tr));
                if (snprintf(tr->path, sizeof(tr->path), "%s", path) < (int) sizeof(tr->path)) {
                    tr->size = (uint64_t) pst.st_size;
                    tr->mtime = (int64_t) pst.st_mtime;
                    path_format_name(path, tr->format);
                    shelf_tags_read(path, &tr->tags);
                    if (!tr->tags.title[0]) {
                        const char * base = strrchr(path, '/');
                        base = base ? base + 1 : path;
                        snprintf(tr->tags.title, sizeof(tr->tags.title), "%s", base);
                        char * dot = strrchr(tr->tags.title, '.');
                        if (dot && dot != tr->tags.title) *dot = '\0';
                    }
                    d->total++;
                    free(d->shuffle_order);
                    d->shuffle_order = NULL;
                    d->shuffle_pos = 0;
                    added = true;
                    save_list = true;
                } else {
                    index = -1;
                }
            }
            if (index >= 0) {
                queue_drop_locked(d);
                save_queue = true;
                d->track = index;
                d->state = SHELF_AUDIO_PLAYING;
                d->generation++;
                d->seek_req = 0;
                d->resume_pending = 0;
                d->resume_ms = 0;
                d->position_ms = 0;
                d->duration_ms = d->tracks[index].tags.duration_ms;
                snprintf(d->title, sizeof(d->title), "%s", d->tracks[index].tags.title);
                if (d->mode == MODE_SHUFFLE) {
                    if (added || !d->shuffle_order) shuffle_build(d);
                    else shuffle_sync(d);
                }
                save = true;
            } else {
                snprintf(d->error, sizeof(d->error), "path queue full");
            }
        } else {
            snprintf(d->error, sizeof(d->error), "file not found");
        }
    } else if (strcmp(line, "queue_load") == 0) {
        if (queue_load_file_locked(d)) {
            save = true;
            save_queue = true;
        }
    } else if (strncmp(line, "queue_play ", 11) == 0) {
        int pos = -1;
        if (parse_int_arg(line + 11, &pos) && d->queue_count > 0 && pos >= 0 && pos < d->queue_count) {
            int index = d->queue[pos];
            if (index >= 0 && index < d->total) {
                d->qpos = pos;
                d->track = index;
                d->state = SHELF_AUDIO_PLAYING;
                d->generation++;
                d->seek_req = 0;
                d->resume_pending = 0;
                d->resume_ms = 0;
                d->position_ms = 0;
                d->duration_ms = d->tracks[index].tags.duration_ms;
                snprintf(d->title, sizeof(d->title), "%s", d->tracks[index].tags.title);
                if (d->mode == MODE_SHUFFLE) shuffle_sync(d);
                save = true;
            }
        } else {
            snprintf(d->error, sizeof(d->error), "bad queue index");
        }
    } else if (strncmp(line, "queue_remove ", 13) == 0) {
        int pos = -1;
        if (parse_int_arg(line + 13, &pos) && d->queue_count > 0 && pos >= 0 && pos < d->queue_count) {
            for (int i = pos; i + 1 < d->queue_count; i++)
                d->queue[i] = d->queue[i + 1];
            d->queue_count--;
            if (d->queue_count == 0) {
                queue_drop_locked(d);
                d->state = SHELF_AUDIO_STOPPED;
                d->generation++;
                d->seek_req = 0;
                d->position_ms = 0;
                d->resume_pending = 0;
                d->resume_ms = 0;
            } else if (pos < d->qpos) {
                d->qpos--;
            } else if (pos == d->qpos) {
                if (d->qpos >= d->queue_count) d->qpos = d->queue_count - 1;
                int index = d->queue[d->qpos];
                if (index >= 0 && index < d->total) {
                    d->track = index;
                    d->generation++;
                    d->seek_req = 0;
                    d->resume_pending = 0;
                    d->resume_ms = 0;
                    d->position_ms = 0;
                    d->duration_ms = d->tracks[index].tags.duration_ms;
                    snprintf(d->title, sizeof(d->title), "%s", d->tracks[index].tags.title);
                }
            }
            save = true;
            save_queue = true;
        }
    } else if (strcmp(line, "queue_clear") == 0) {
        queue_drop_locked(d);
        d->state = SHELF_AUDIO_STOPPED;
        d->generation++;
        d->seek_req = 0;
        d->position_ms = 0;
        d->resume_pending = 0;
        d->resume_ms = 0;
        if (d->sleep_mode == SLEEP_TRACK) {
            d->sleep_mode = SLEEP_OFF;
            d->sleep_end_ms = 0;
            d->sleep_shutdown = 0;
        }
        save = true;
        save_queue = true;
    } else if (strncmp(line, "queue_insert_next ", 18) == 0) {
        int idx = -1;
        if (parse_int_arg(line + 18, &idx) && queue_add_track_locked(d, idx, true)) {
            d->error[0] = '\0';
            save = true;
            save_queue = true;
        } else {
            snprintf(d->error, sizeof(d->error), "bad track index");
        }
    } else if (strncmp(line, "queue_append ", 13) == 0) {
        int idx = -1;
        if (parse_int_arg(line + 13, &idx) && queue_add_track_locked(d, idx, false)) {
            d->error[0] = '\0';
            save = true;
            save_queue = true;
        } else {
            snprintf(d->error, sizeof(d->error), "bad track index");
        }
    } else if (strncmp(line, "sleep ", 6) == 0) {
        const char * arg = line + 6;
        while (*arg == ' ' || *arg == '\t') arg++;
        if (strcmp(arg, "off") == 0) {
            d->sleep_mode = SLEEP_OFF;
            d->sleep_end_ms = 0;
            d->sleep_shutdown = 0;
            d->error[0] = '\0';
        } else if (strncmp(arg, "track", 5) == 0 &&
                   (arg[5] == '\0' || arg[5] == ' ' || arg[5] == '\t')) {
            int sd = 0;
            if (arg[5] != '\0') (void) sscanf(arg + 5, "%d", &sd);
            d->sleep_mode = SLEEP_TRACK;
            d->sleep_end_ms = 0;
            d->sleep_shutdown = sd != 0 ? 1 : 0;
            d->error[0] = '\0';
        } else {
            int mins = 0, sd = 0;
            int n = sscanf(arg, "%d %d", &mins, &sd);
            if (n >= 1) {
                if (mins <= 0) {
                    d->sleep_mode = SLEEP_OFF;
                    d->sleep_end_ms = 0;
                    d->sleep_shutdown = 0;
                } else {
                    if (mins > 480) mins = 480;
                    d->sleep_mode = SLEEP_TIMER;
                    d->sleep_end_ms = monotonic_ms() + (uint64_t) mins * 60000ull;
                    d->sleep_shutdown = (n >= 2 && sd != 0) ? 1 : 0;
                }
                d->error[0] = '\0';
            } else {
                snprintf(d->error, sizeof(d->error), "bad sleep");
            }
        }
    } else if (strcmp(line, "rescan") == 0) {
        if (!d->scanning && !d->rescan_running && !d->rescan_pending) {
            d->scanning = 1;
            d->scan_found = 0;
            d->rescan_running = 1;
            d->error[0] = '\0';
            start_rescan = true;
        }
    } else if (strcmp(line, "toggle") == 0) {
        if (d->state == SHELF_AUDIO_STOPPED) {
            if (d->total > 0) {
                d->state = SHELF_AUDIO_PLAYING;
                d->generation++;
                d->seek_req = 0;
                save = true;
            }
        } else if (d->state == SHELF_AUDIO_PLAYING) {
            d->state = SHELF_AUDIO_PAUSED;
            save = true;
        } else {
            d->state = SHELF_AUDIO_PLAYING;
            save = true;
        }
    } else if (strcmp(line, "pause") == 0) {
        if (d->state == SHELF_AUDIO_PLAYING) {
            d->state = SHELF_AUDIO_PAUSED;
            save = true;
        }
    } else if (strcmp(line, "resume") == 0) {
        if (d->state == SHELF_AUDIO_PAUSED) {
            d->state = SHELF_AUDIO_PLAYING;
            save = true;
        }
    } else if (strcmp(line, "stop") == 0) {
        d->state = SHELF_AUDIO_STOPPED;
        d->generation++;
        d->seek_req = 0;
        d->position_ms = 0;
        d->resume_pending = 0;
        d->resume_ms = 0;
        if (d->sleep_mode == SLEEP_TRACK) {
            d->sleep_mode = SLEEP_OFF;
            d->sleep_end_ms = 0;
            d->sleep_shutdown = 0;
        }
        save = true;
    } else if (strcmp(line, "next") == 0 || strcmp(line, "prev") == 0) {
        if (d->total > 0) {
            int delta = strcmp(line, "next") == 0 ? 1 : -1;
            d->track = manual_step(d, delta);
            d->generation++;
            d->seek_req = 0;
            d->resume_pending = 0;
            d->resume_ms = 0;
            d->position_ms = 0;
            d->duration_ms = d->tracks[d->track].tags.duration_ms;
            snprintf(d->title, sizeof(d->title), "%s", d->tracks[d->track].tags.title);
            if (d->state == SHELF_AUDIO_STOPPED) d->state = SHELF_AUDIO_PLAYING;
            save = true;
        }
    } else if (strncmp(line, "seek ", 5) == 0 || strncmp(line, "seek_rel ", 9) == 0) {
        long long ms = atoll(line + (line[4] == '_' ? 9 : 5));
        if (d->state != SHELF_AUDIO_STOPPED) {
            long long cur = (long long) d->position_ms;
            if (line[4] == '_') ms = cur + ms;
            if (ms < 0) ms = 0;
            uint64_t target = (uint64_t) ms;
            if (d->duration_ms && target > d->duration_ms) target = d->duration_ms;
            if (d->resume_pending && d->state == SHELF_AUDIO_PAUSED) {
                d->resume_ms = target;
                d->position_ms = target;
                d->seek_req = 0;
            } else {
                d->seek_req = 1;
                d->seek_ms = target;
                d->position_ms = target;
            }
            save = true;
        }
    } else if (strncmp(line, "set_mode ", 9) == 0 || strncmp(line, "mode ", 5) == 0) {
        const char * val = strncmp(line, "set_mode ", 9) == 0 ? line + 9 : line + 5;
        char arg[32];
        int m = sscanf(val, "%31s", arg) == 1 ? parse_mode(arg) : -1;
        if (m < 0) {
            snprintf(d->error, sizeof(d->error), "bad mode");
        } else {
            d->mode = m;
            if (m == MODE_SHUFFLE) {
                shuffle_build(d);
            } else {
                free(d->shuffle_order);
                d->shuffle_order = NULL;
                d->shuffle_pos = 0;
            }
            d->error[0] = '\0';
            save = true;
        }
    } else if (strncmp(line, "rgain ", 6) == 0 || strncmp(line, "set_rgain ", 10) == 0) {
        const char * val = strncmp(line, "rgain ", 6) == 0 ? line + 6 : line + 10;
        char arg[32];
        int rg = sscanf(val, "%31s", arg) == 1 ? parse_rgain(arg) : -1;
        if (rg < 0) {
            snprintf(d->error, sizeof(d->error), "bad rgain");
        } else {
            d->rgain = rg;
            d->error[0] = '\0';
            save = true;
        }
    } else if (strcmp(line, "quit") == 0) {
        d->quit = 1;
        d->generation++;
        d->seek_req = 0;
        save = true;
    } else {
        snprintf(d->error, sizeof(d->error), "unknown command");
    }
    pthread_cond_broadcast(&d->cond);
    pthread_mutex_unlock(&d->lock);
    if (start_rescan) {
        if (d->rescan_thread_active) {
            pthread_join(d->rescan_tid, NULL);
            d->rescan_thread_active = 0;
        }
        if (pthread_create(&d->rescan_tid, NULL, rescan_thread, d) == 0) {
            d->rescan_thread_active = 1;
            shelf_log("rescan: background scan started");
        } else {
            pthread_mutex_lock(&d->lock);
            d->scanning = 0;
            d->rescan_running = 0;
            snprintf(d->error, sizeof(d->error), "rescan failed");
            pthread_mutex_unlock(&d->lock);
        }
    }
    if (save_queue) write_queue(d);
    if (save_list) write_list(d);
    if (save) save_config(d);
    write_state(d);
}

int main(void)
{
    signal(SIGPIPE, SIG_IGN);
    srand((unsigned int) time(NULL) ^ (unsigned int) getpid());

    daemon_t d;
    memset(&d, 0, sizeof(d));
    pthread_mutex_init(&d.lock, NULL);
    pthread_mutex_init(&d.io_lock, NULL);
    pthread_cond_init(&d.cond, NULL);
    d.state = SHELF_AUDIO_STOPPED;
    d.mode = MODE_REPEAT_ALL;
    d.rgain = RGAIN_OFF;

    shelf_log("=== shelf-musicd starting (root=%s)", shelf_root());
    load_config(&d);

    unlink(SHELFD_LIST);
    unlink(SHELFD_QUEUE);
    unlink(SHELFD_QUEUE_REQ);
    unlink(SHELFD_FIFO);
    if (mkfifo(SHELFD_FIFO, 0666) != 0) {
        shelf_log("mkfifo %s failed: %s", SHELFD_FIFO, strerror(errno));
        return 1;
    }
    int fifo = open(SHELFD_FIFO, O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (fifo < 0) {
        shelf_log("open %s failed: %s", SHELFD_FIFO, strerror(errno));
        return 1;
    }

    d.scanning = 1;
    write_state(&d);

    pthread_t worker;
    if (pthread_create(&worker, NULL, play_thread, &d) != 0) {
        shelf_log("pthread_create failed");
        close(fifo);
        return 1;
    }

    shelf_library_t library;
    memset(&library, 0, sizeof(library));
    if (!shelf_library_scan_ex(&library, rescan_progress_cb, &d))
        shelf_log("library scan incomplete (out of memory)");

    pthread_mutex_lock(&d.lock);
    d.tracks = library.tracks;
    d.total = library.count;
    d.capacity = library.count;
    d.scan_found = library.count;
    {
        int ncap = library.count + 64;
        shelf_track_t * grown = (shelf_track_t *) realloc(library.tracks,
                                                          (size_t) ncap * sizeof(*grown));
        if (grown) {
            library.tracks = grown;
            d.tracks = grown;
            d.capacity = ncap;
            memset(grown + library.count, 0, 64 * sizeof(*grown));
        }
    }
    library.tracks = NULL;
    library.count = 0;
    d.track = 0;
    d.scanning = 0;
    d.state = SHELF_AUDIO_STOPPED;
    int restore_idx = -1, fallback_idx = -1;
    if (d.saved_path[0] && d.total > 0 && d.tracks) {
        for (int i = 0; i < d.total; i++) {
            if (strcmp(d.tracks[i].path, d.saved_path) != 0) continue;
            if (fallback_idx < 0) fallback_idx = i;
            if (d.tracks[i].start_ms == d.saved_start_ms) {
                restore_idx = i;
                break;
            }
        }
        if (restore_idx < 0) restore_idx = fallback_idx;
    }
    if (restore_idx >= 0) {
        const shelf_track_t * tr = &d.tracks[restore_idx];
        d.track = restore_idx;
        d.duration_ms = tr->tags.duration_ms;
        snprintf(d.title, sizeof(d.title), "%s", tr->tags.title);
        uint64_t pos = d.saved_pos_ms;
        if (d.duration_ms && pos > d.duration_ms) pos = d.duration_ms;
        if (pos > 0) {
            d.state = SHELF_AUDIO_PAUSED;
            d.position_ms = pos;
            d.resume_pending = 1;
            d.resume_ms = pos;
        } else {
            d.state = SHELF_AUDIO_STOPPED;
            d.position_ms = 0;
        }
        shelf_log("session: restore track %d (%s) at %llu ms%s", restore_idx,
                  tr->tags.title, (unsigned long long) pos,
                  pos > 0 ? " (paused)" : "");
    }
    if (d.mode == MODE_SHUFFLE) shuffle_build(&d);
    if (d.state != SHELF_AUDIO_STOPPED)
        pthread_cond_broadcast(&d.cond);
    pthread_mutex_unlock(&d.lock);
    write_list(&d);
    write_state(&d);

    char pending[2048];
    size_t pending_len = 0;
    uint64_t last_state = monotonic_ms();
    uint64_t last_session_save = last_state;
    for (;;) {
        struct pollfd pfd;
        pfd.fd = fifo;
        pfd.events = POLLIN;
        pfd.revents = 0;
        int pr = poll(&pfd, 1, 100);
        if (pr > 0 && (pfd.revents & POLLIN)) {
            char buf[512];
            ssize_t n = read(fifo, buf, sizeof(buf));
            for (ssize_t i = 0; i < n; i++) {
                if (buf[i] == '\n') {
                    pending[pending_len] = '\0';
                    handle_command(&d, pending);
                    pending_len = 0;
                } else if (pending_len + 1 < sizeof(pending)) {
                    pending[pending_len++] = buf[i];
                }
            }
        }

        pthread_mutex_lock(&d.lock);
        int quit = d.quit;
        int rescan_done = d.rescan_pending;
        pthread_mutex_unlock(&d.lock);
        if (quit) break;

        if (rescan_done) apply_rescan_result(&d);

        uint64_t now = monotonic_ms();
        {
            bool sleep_fired_idle = false;
            pthread_mutex_lock(&d.lock);
            if (d.sleep_mode == SLEEP_TIMER && d.sleep_end_ms > 0 && now >= d.sleep_end_ms) {
                d.sleep_mode = SLEEP_OFF;
                d.sleep_end_ms = 0;
                d.sleep_fired++;
                if (d.state == SHELF_AUDIO_PLAYING) d.state = SHELF_AUDIO_PAUSED;
                sleep_fired_idle = true;
            }
            pthread_mutex_unlock(&d.lock);
            if (sleep_fired_idle) {
                shelf_log("sleep: timer expired (idle/main loop)");
                save_config(&d);
                write_state(&d);
            }
        }
        if (now - last_state >= 250) {
            write_state(&d);
            last_state = now;
        }
        if (now - last_session_save >= 10000) {
            int playing;
            pthread_mutex_lock(&d.lock);
            playing = d.state == SHELF_AUDIO_PLAYING;
            pthread_mutex_unlock(&d.lock);
            if (playing) save_config(&d);
            last_session_save = now;
        }
    }

    pthread_mutex_lock(&d.lock);
    d.quit = 1;
    d.state = SHELF_AUDIO_STOPPED;
    d.generation++;
    pthread_cond_broadcast(&d.cond);
    pthread_mutex_unlock(&d.lock);
    pthread_join(worker, NULL);
    if (d.rescan_thread_active) {
        pthread_join(d.rescan_tid, NULL);
        d.rescan_thread_active = 0;
    }
    shelf_library_free(&d.rescan_lib);
    close(fifo);
    unlink(SHELFD_FIFO);
    free(d.shuffle_order);
    free(d.queue);
    free(d.tracks);
    pthread_cond_destroy(&d.cond);
    pthread_mutex_destroy(&d.io_lock);
    pthread_mutex_destroy(&d.lock);
    shelf_log("shelf-musicd exited");
    return 0;
}
