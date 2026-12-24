/* Host preview: renders a few Shelf states to raw RGB565 frames so layout and
 * animations can be checked on a PC without touching a device. */
#include "shelf.h"
#include "shelf_theme.h"
#include "shelf_services.h"
#include "shelf_music_style.h"
#include "shelf_music_ui.h"
#include "shelf_eq_ui.h"
#include "shelf_notify.h"
#include "shelf_notify_ui.h"
#include "shelf_drawer.h"
#include "shelf_ime.h"
#include "shelf_wifi.h"
#include "shelf_bt.h"
#include "shelf_otg.h"
#include "shelf_gallery.h"
#include "shelf_lockscreen.h"
#include "shelf_notes.h"

void shelf_settings_preview_scroll(int y);
void shelf_settings_preview_open(const char * page_id);

#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define W SHELF_W
#define H SHELF_H

static uint16_t frame[W * H];
static uint32_t fake_tick;
static uint32_t g_flush_count;

static uint32_t tick_cb(void)
{
    return fake_tick;
}

static void flush_noop(lv_display_t * disp, const lv_area_t * area, uint8_t * px_map)
{
    (void) area;
    (void) px_map;
    g_flush_count++;
    lv_display_flush_ready(disp);
}

static void advance(int ms)
{
    for (int t = 0; t < ms; t += 16) {
        fake_tick += 16;
        lv_timer_handler();
    }
    lv_refr_now(NULL);
}

static lv_obj_t * find_label(lv_obj_t * obj, const char * text)
{
    uint32_t n = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        lv_obj_t * child = lv_obj_get_child(obj, (int32_t) i);
        if (lv_obj_check_type(child, &lv_label_class) &&
            strcmp(lv_label_get_text(child), text) == 0)
            return child;
        lv_obj_t * found = find_label(child, text);
        if (found) return found;
    }
    return NULL;
}

static lv_obj_t * find_textarea(lv_obj_t * obj)
{
    uint32_t n = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < n; i++) {
        lv_obj_t * child = lv_obj_get_child(obj, (int32_t) i);
        if (lv_obj_check_type(child, &lv_textarea_class)) return child;
        lv_obj_t * found = find_textarea(child);
        if (found) return found;
    }
    return NULL;
}

static bool click_label(const char * text)
{
    lv_obj_t * l = find_label(lv_screen_active(), text);
    if (!l && lv_layer_top()) l = find_label(lv_layer_top(), text);
    if (!l) return false;
    lv_obj_t * p = lv_obj_get_parent(l);
    lv_obj_send_event(p ? p : l, LV_EVENT_SHORT_CLICKED, NULL);
    return true;
}

static bool click_at(int x, int y)
{
    /* Respect clipping and z-order, including the floating navigation bar. */
    lv_point_t point = {x, y};
    lv_obj_t * best = lv_indev_search_obj(lv_layer_top(), &point);
    if (!best) best = lv_indev_search_obj(lv_screen_active(), &point);
    if (!best) return false;
    lv_obj_send_event(best, LV_EVENT_SHORT_CLICKED, NULL);
    if (lv_obj_is_valid(best)) lv_obj_send_event(best, LV_EVENT_CLICKED, NULL);
    return true;
}

static bool open_settings_item(const char * group, const char * item)
{
    if (!click_label(group)) return false;
    advance(600);
    if (!click_label(item)) return false;
    advance(600);
    return true;
}

static void seed_preview_music_library(void)
{
    if (getenv("SHELF_PREVIEW_KEEP_STATE")) return;
    const char * root = shelf_root();
    if (!root || !root[0]) root = ".";

    typedef struct {
        const char * rel_path;
        const char * title;
        const char * artist;
        const char * album;
        unsigned long long dur_ms;
        const char * fmt;
        int track_no;
        const char * album_artist;
        int disc;
        int year;
    } seed_track_t;

    static const seed_track_t k_tracks[] = {
        {"music/Bill_Evans/01_Waltz_for_Debby.flac",   "Waltz for Debby",             "Bill Evans", "Waltz for Debby",              418000, "FLAC", 1, "Bill Evans", 1, 1961},
        {"music/Bill_Evans/02_My_Foolish_Heart.flac",  "My Foolish Heart",            "Bill Evans", "Waltz for Debby",              296000, "FLAC", 2, "Bill Evans", 1, 1961},
        {"music/Bill_Evans/03_Glorias_Step.flac",      "Gloria's Step",               "Bill Evans", "Sunday at the Village Vanguard", 369000, "FLAC", 1, "Bill Evans", 1, 1961},
        {"music/Bill_Evans/04_Solar.flac",             "Solar",                       "Bill Evans", "Sunday at the Village Vanguard", 536000, "FLAC", 2, "Bill Evans", 1, 1961},
        {"music/Jay_Chou/01_Nocturne.flac",            "夜曲",                        "周杰伦",     "十一月的萧邦",                  226000, "FLAC", 1, "周杰伦",     1, 2005},
        {"music/Jay_Chou/02_Coral_Sea.flac",           "珊瑚海",                      "周杰伦",     "十一月的萧邦",                  254000, "FLAC", 2, "周杰伦",     1, 2005},
        {"music/Jay_Chou/03_Simple_Love.flac",         "简单爱",                      "周杰伦",     "范特西",                        271000, "FLAC", 1, "周杰伦",     1, 2001},
        {"music/Jay_Chou/04_Love_Before_BC.flac",      "爱在西元前",                  "周杰伦",     "范特西",                        234000, "FLAC", 2, "周杰伦",     1, 2001},
        {"music/Miles_Davis/01_So_What.flac",          "So What",                     "Miles Davis","Kind of Blue",                 562000, "FLAC", 1, "Miles Davis",1, 1959},
        {"music/Miles_Davis/02_Blue_in_Green.flac",    "Blue in Green",               "Miles Davis","Kind of Blue",                 337000, "FLAC", 2, "Miles Davis",1, 1959},
        {"music/Eason_Chan/01_Fu_Kua.flac",            "浮夸",                        "陈奕迅",     "U87",                           283000, "FLAC", 1, "陈奕迅",     1, 2005},
        {"music/Ryuichi_Sakamoto/01_Merry_Xmas.flac",  "Merry Christmas Mr. Lawrence","坂本龙一",   "Merry Christmas Mr. Lawrence",  278000, "FLAC", 1, "坂本龙一",   1, 1983},
        {"music/Ryuichi_Sakamoto/02_Andata.flac",      "andata",                      "坂本龙一",   "async",                         271000, "FLAC", 1, "坂本龙一",   1, 2017},
        {"music/Adele/01_Rolling_in_the_Deep.flac",    "Rolling in the Deep",         "Adele",      "21",                            228000, "FLAC", 1, "Adele",      1, 2011},
        {"music/Radiohead/01_Paranoid_Android.flac",   "Paranoid Android",            "Radiohead",  "OK Computer",                   387000, "FLAC", 1, "Radiohead",  1, 1997},
        {"music/Faye_Wong/01_Cambrian.flac",           "寒武纪",                      "王菲",       "寓言",                          316000, "FLAC", 1, "王菲",       1, 2000},
        {"music/Bach/01_Goldberg_Aria.flac",           "Goldberg Variations: Aria",   "J.S. Bach",  "Goldberg Variations",           298000, "FLAC", 1, "J.S. Bach",  1, 1981},
    };
    const int n = (int) (sizeof(k_tracks) / sizeof(k_tracks[0]));

    FILE * lf = fopen("/tmp/shelfd.list", "w");
    if (lf) {
        for (int i = 0; i < n; i++) {
            const seed_track_t * t = &k_tracks[i];
            fprintf(lf, "%s/%s\t%s\t%s\t%s\t%llu\t%s\t%d\t%s\t%d\t%d\n",
                    root, t->rel_path, t->title, t->artist, t->album,
                    t->dur_ms, t->fmt, t->track_no, t->album_artist,
                    t->disc, t->year);
        }
        fclose(lf);
    }

    FILE * sf = fopen("/tmp/shelfd.state", "w");
    if (sf) {
        fprintf(sf,
                "state=playing\ntrack=0\ntotal=%d\nscanning=0\n"
                "position_ms=142000\nduration_ms=418000\n"
                "title=Waltz for Debby\n"
                "path=%s/music/Bill_Evans/01_Waltz_for_Debby.flac\n"
                "artist=Bill Evans\nalbum=Waltz for Debby\ntrack_no=1\n"
                "error=\nmode=repeat_all\nrgain=off\n"
                "queue=6\nqpos=0\n"
                "prev_track=8\nprev_title=So What\nprev_artist=Miles Davis\n"
                "next_track=4\nnext_title=夜曲\nnext_artist=周杰伦\n",
                n, root);
        fclose(sf);
    }

    FILE * qf = fopen("/tmp/shelfd.queue", "w");
    if (qf) {
        fprintf(qf, "0\n4\n8\n10\n11\n13\n");
        fclose(qf);
    }
    shelf_svc_invalidate_states();
}

static void write_fake_playing_state(void)
{
    seed_preview_music_library();
}

static void write_fake_home_state(void)
{
    seed_preview_music_library();
}

static void reset_preview_theme(void)
{
    if (shelf_theme_preset_get() != SHELF_THEME_PRESET_DAYLIGHT) {
        shelf_theme_preset_set(SHELF_THEME_PRESET_DAYLIGHT);
    }
    if (shelf_theme_accent_get() != SHELF_THEME_ACCENT_TERRACOTTA) {
        shelf_theme_accent_set(SHELF_THEME_ACCENT_TERRACOTTA);
    }
}

static void save(const char * dir, const char * name)
{
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    FILE * fp = fopen(path, "wb");
    if (!fp) {
        perror(path);
        return;
    }
    fwrite(frame, 1, sizeof(frame), fp);
    fclose(fp);
    fprintf(stderr, "wrote %s\n", path);
}

static uint64_t bench_now_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t) ts.tv_sec * 1000000ull + (uint64_t) ts.tv_nsec / 1000ull;
}

static int bench_count_objs(lv_obj_t * obj)
{
    if (!obj) return 0;
    int total = 1;
    uint32_t n = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < n; i++)
        total += bench_count_objs(lv_obj_get_child(obj, (int32_t) i));
    return total;
}

static int bench_count_all_objs(void)
{
    return bench_count_objs(lv_screen_active()) +
           bench_count_objs(lv_layer_top()) +
           bench_count_objs(lv_layer_sys());
}

static int bench_count_timers(void)
{
    int n = 0;
    lv_timer_t * t = lv_timer_get_next(NULL);
    while (t) { n++; t = lv_timer_get_next(t); }
    return n;
}

typedef struct {
    long rss_kb;
    long hwm_kb;
    long anon_kb;
    long file_kb;
    size_t heap_used;
    size_t heap_free;
    int frag_pct;
} bench_mem_t;

static void bench_read_mem(bench_mem_t * out)
{
    memset(out, 0, sizeof(*out));
    FILE * f = fopen("/proc/self/status", "r");
    if (f) {
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            if (strncmp(line, "VmRSS:", 6) == 0) out->rss_kb = strtol(line + 6, NULL, 10);
            else if (strncmp(line, "VmHWM:", 6) == 0) out->hwm_kb = strtol(line + 6, NULL, 10);
            else if (strncmp(line, "RssAnon:", 8) == 0) out->anon_kb = strtol(line + 8, NULL, 10);
            else if (strncmp(line, "RssFile:", 8) == 0) out->file_kb = strtol(line + 8, NULL, 10);
        }
        fclose(f);
    }
    struct mallinfo2 mi = mallinfo2();
    out->heap_used = mi.uordblks + mi.hblkhd;
    out->heap_free = mi.fordblks;
    size_t arena_tot = mi.uordblks + mi.fordblks;
    out->frag_pct = arena_tot > 0 ? (int) ((mi.fordblks * 100ull) / arena_tot) : 0;
}

#define BENCH_MAX_SAMPLES 65536
static uint32_t g_bench_us[BENCH_MAX_SAMPLES];
static size_t   g_bench_n;
static size_t   g_bench_heap_peak;

static int cmp_u32(const void * a, const void * b)
{
    uint32_t x = *(const uint32_t *) a;
    uint32_t y = *(const uint32_t *) b;
    return (x > y) - (x < y);
}

static void bench_advance(int ms, bool record)
{
    for (int t = 0; t < ms; t += 16) {
        fake_tick += 16;
        uint64_t t0 = bench_now_us();
        lv_timer_handler();
        uint64_t dt = bench_now_us() - t0;
        if (record && g_bench_n < BENCH_MAX_SAMPLES)
            g_bench_us[g_bench_n++] = (uint32_t) dt;
    }
    struct mallinfo2 mi = mallinfo2();
    size_t used = mi.uordblks + mi.hblkhd;
    if (used > g_bench_heap_peak) g_bench_heap_peak = used;
}

static void bench_close_app(void)
{
    shelf_ui_close_app();
    bench_advance(600, true);
}

static void bench_log_step(int c, const char * tag)
{
    if (!getenv("SHELF_BENCH_VERBOSE")) return;
    bench_mem_t m;
    bench_read_mem(&m);
    printf("  STEP c=%d %-12s rss=%ld anon=%ld file=%ld heap=%zuB objs=%d\n",
           c, tag, m.rss_kb, m.anon_kb, m.file_kb, m.heap_used, bench_count_all_objs());
}

static int run_bench(int cycles)
{
    bench_mem_t m0, mcur;
    g_bench_n = 0;
    g_bench_heap_peak = 0;

    shelf_preview_show_page(0);
    bench_advance(400, false);
    bench_read_mem(&m0);
    printf("BENCH_START rss_kb=%ld hwm_kb=%ld anon_kb=%ld file_kb=%ld heap_kb=%zu frag_pct=%d objs=%d timers=%d anims=%u\n",
           m0.rss_kb, m0.hwm_kb, m0.anon_kb, m0.file_kb,
           m0.heap_used / 1024, m0.frag_pct,
           bench_count_all_objs(), bench_count_timers(),
           (unsigned) lv_anim_count_running());

    /* Idle measurement on Home (4000ms = 250 ticks) */
    uint32_t idle_flushes_0 = g_flush_count;
    uint64_t idle_sum_us = 0, idle_max_us = 0;
    uint32_t idle_samples[260];
    int idle_n = 0;
    for (int i = 0; i < 250; i++) {
        fake_tick += 16;
        uint64_t t0 = bench_now_us();
        lv_timer_handler();
        uint64_t dt = bench_now_us() - t0;
        idle_sum_us += dt;
        if (dt > idle_max_us) idle_max_us = dt;
        if (idle_n < 260) idle_samples[idle_n++] = (uint32_t) dt;
    }
    qsort(idle_samples, (size_t) idle_n, sizeof(uint32_t), cmp_u32);
    printf("BENCH_IDLE_HOME frames=%d flushes=%u avg_us=%.1f p95_us=%u max_us=%llu\n",
           idle_n, (unsigned) (g_flush_count - idle_flushes_0),
           idle_n ? (double) idle_sum_us / idle_n : 0.0,
           idle_n ? idle_samples[(idle_n * 95) / 100] : 0u,
           (unsigned long long) idle_max_us);

    uint64_t drawer_open_us_sum = 0;
    int drawer_open_n = 0;
    uint32_t music_idle_flushes = 0;
    uint32_t clock_idle_flushes = 0;
    uint32_t drawer_idle_flushes = 0;

    for (int c = 1; c <= cycles; c++) {
        /* 1. Music: Home -> Artists A-Z -> WPS -> Close */
        shelf_preview_open_app("music");
        bench_advance(900, true);
        if (!click_label("艺人")) click_at(184, 712);
        bench_advance(400, true);
        shelf_music_ui_preview_wps();
        bench_advance(400, true);
        if (c == 1) {
            uint32_t f0 = g_flush_count;
            bench_advance(2000, false);
            music_idle_flushes = g_flush_count - f0;
        }
        click_at(44, 52); /* close WPS overlay cleanly */
        bench_advance(300, true);
        bench_close_app();
        bench_log_step(c, "after_music");
        uint64_t dt0 = bench_now_us();
        shelf_drawer_open();
        drawer_open_us_sum += (bench_now_us() - dt0);
        drawer_open_n++;
        bench_advance(400, true);
        if (c == 1) {
            uint32_t f0 = g_flush_count;
            bench_advance(2000, false);
            drawer_idle_flushes = g_flush_count - f0;
        }
        click_label("通知");
        bench_advance(300, true);
        shelf_drawer_close();
        bench_advance(400, true);
        bench_log_step(c, "after_drawer");

        /* 3. Settings: Root -> EQ -> PEQ -> MSEB -> FX -> Close */
        shelf_preview_open_app("settings");
        bench_advance(600, true);
        open_settings_item("音频", "音效");
        bench_advance(300, true);
        click_at(44, 60); /* back */
        bench_advance(300, true);
        click_label("参数均衡");
        bench_advance(300, true);
        click_at(44, 60);
        bench_advance(300, true);
        click_label("MSEB");
        bench_advance(300, true);
        bench_close_app();
        bench_log_step(c, "after_settings");

        /* 4. Calculator */
        shelf_preview_open_app("calculator");
        bench_advance(600, true);
        static const char * const seq[] = {"1", "2", "×", "3", "+", "4", "="};
        for (size_t i = 0; i < sizeof(seq) / sizeof(seq[0]); i++) {
            click_label(seq[i]);
            bench_advance(64, true);
        }
        bench_advance(300, true);
        bench_close_app();
        bench_log_step(c, "after_calc");

        /* 5. Notes + IME */
        shelf_preview_open_app("notes");
        bench_advance(600, true);
        click_label("新建");
        bench_advance(300, true);
        lv_obj_t * ta = find_textarea(lv_screen_active());
        if (ta) lv_obj_send_event(ta, LV_EVENT_CLICKED, NULL);
        bench_advance(300, true);
        shelf_ime_preview_set_cn(true);
        shelf_ime_preview_type("ni");
        bench_advance(200, true);
        shelf_ime_hide();
        bench_close_app();
        bench_log_step(c, "after_notes");

        /* 6. Clock -> Timer */
        shelf_preview_open_app("clock");
        bench_advance(600, true);
        if (c == 1) {
            uint32_t f0 = g_flush_count;
            bench_advance(2000, false);
            clock_idle_flushes = g_flush_count - f0;
        }
        click_label("计时");
        bench_advance(300, true);
        bench_close_app();
        bench_log_step(c, "after_clock");

        /* 7. Files */
        shelf_preview_open_app("files");
        bench_advance(600, true);
        bench_close_app();
        bench_log_step(c, "after_files");

        /* 8. Gallery + Viewer */
        shelf_preview_open_app("photos");
        bench_advance(800, true);
        const char * env = getenv("SHELF_ROOT");
        if (!env || !env[0]) env = "/tmp/shelf_preview_root";
        char p1[640], p2[640], p3[640];
        snprintf(p1, sizeof(p1), "%s/Pictures/sample-sunset.jpg", env);
        snprintf(p2, sizeof(p2), "%s/Pictures/sample-ocean.jpg", env);
        snprintf(p3, sizeof(p3), "%s/Pictures/sample-portrait.png", env);
        const char * paths[3] = { p1, p2, p3 };
        shelf_gallery_open_viewer(paths, 3, 0);
        bench_advance(300, true);
        click_label("信息");
        bench_advance(200, true);
        shelf_gallery_close_viewer();
        bench_advance(200, true);
        bench_close_app();
        bench_log_step(c, "after_gallery");

        /* 9. Video */
        shelf_preview_open_app("video");
        bench_advance(600, true);
        bench_close_app();
        bench_log_step(c, "after_video");

        /* 10. Lockscreen */
        shelf_lockscreen_lock_now();
        bench_advance(300, true);
        shelf_lockscreen_set_locked(false);
        bench_advance(300, true);

        /* Settle back on Home */
        bench_advance(400, false);
        bench_read_mem(&mcur);
        printf("BENCH_CYCLE c=%d rss_kb=%ld hwm_kb=%ld anon_kb=%ld file_kb=%ld heap_kb=%zu heap_peak_kb=%zu frag_pct=%d objs=%d timers=%d anims=%u\n",
               c, mcur.rss_kb, mcur.hwm_kb, mcur.anon_kb, mcur.file_kb,
               mcur.heap_used / 1024, g_bench_heap_peak / 1024, mcur.frag_pct,
               bench_count_all_objs(), bench_count_timers(),
               (unsigned) lv_anim_count_running());
    }

    uint64_t sum_us = 0;
    for (size_t i = 0; i < g_bench_n; i++) sum_us += g_bench_us[i];
    qsort(g_bench_us, g_bench_n, sizeof(uint32_t), cmp_u32);
    printf("BENCH_SUMMARY frames=%zu avg_us=%.1f p50_us=%u p95_us=%u p99_us=%u max_us=%u drawer_open_avg_us=%.1f idle_flushes_music_wps=%u idle_flushes_drawer=%u idle_flushes_clock=%u\n",
           g_bench_n,
           g_bench_n ? (double) sum_us / (double) g_bench_n : 0.0,
           g_bench_n ? g_bench_us[g_bench_n / 2] : 0u,
           g_bench_n ? g_bench_us[(g_bench_n * 95) / 100] : 0u,
           g_bench_n ? g_bench_us[(g_bench_n * 99) / 100] : 0u,
           g_bench_n ? g_bench_us[g_bench_n - 1] : 0u,
           drawer_open_n ? (double) drawer_open_us_sum / drawer_open_n : 0.0,
           (unsigned) music_idle_flushes,
           (unsigned) drawer_idle_flushes,
           (unsigned) clock_idle_flushes);
    return 0;
}

int main(int argc, char ** argv)
{
    const char * dir = argc > 1 ? argv[1] : "/tmp";
    const char * only = argc > 2 ? argv[2] : "all";

    lv_init();
    lv_tick_set_cb(tick_cb);

    lv_display_t * disp = lv_display_create(W, H);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(disp, frame, NULL, sizeof(frame), LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(disp, flush_noop);

    seed_preview_music_library();
    shelf_ui_init(disp);

    if (strcmp(only, "bench") == 0) {
        int cycles = argc > 3 ? atoi(argv[3]) : 5;
        if (cycles < 1) cycles = 1;
        return run_bench(cycles);
    }

    /* ---------------- v3 Theme Suite ---------------- */
    if (strcmp(only, "theme-page") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("settings");
        advance(800);
        shelf_settings_preview_open("theme");
        advance(400);
        save(dir, "theme_page.raw");
        return 0;
    }

    if (strcmp(only, "dark-home") == 0 || strcmp(only, "dark-drawer") == 0 ||
        strcmp(only, "dark-music") == 0 || strcmp(only, "dark-artists") == 0 ||
        strcmp(only, "dark-settings") == 0 || strcmp(only, "dark-theme-page") == 0 ||
        strcmp(only, "dark-notes") == 0 || strcmp(only, "dark-clock") == 0 ||
        strcmp(only, "dark-files") == 0 || strcmp(only, "dark-calc") == 0 ||
        strcmp(only, "dark-gallery") == 0 ||
        strcmp(only, "studio-music") == 0 || strcmp(only, "paper-home") == 0) {
        int preset = SHELF_THEME_PRESET_OBSIDIAN;
        if (strcmp(only, "studio-music") == 0) preset = SHELF_THEME_PRESET_STUDIO;
        else if (strcmp(only, "paper-home") == 0) preset = SHELF_THEME_PRESET_PAPER;

        shelf_theme_preset_set(preset);
        shelf_preview_show_page(0);
        advance(300);

        if (strcmp(only, "dark-home") == 0) {
            save(dir, "dark_home.raw");
        } else if (strcmp(only, "paper-home") == 0) {
            save(dir, "paper_home.raw");
        } else if (strcmp(only, "dark-drawer") == 0) {
            shelf_drawer_open();
            advance(500);
            save(dir, "dark_drawer.raw");
        } else if (strcmp(only, "dark-music") == 0 || strcmp(only, "studio-music") == 0) {
            shelf_preview_open_app("music");
            advance(1400);
            save(dir, strcmp(only, "studio-music") == 0 ? "studio_music.raw" : "dark_music.raw");
        } else if (strcmp(only, "dark-artists") == 0) {
            shelf_preview_open_app("music");
            advance(1000);
            if (!click_label("艺人")) click_at(184, 712);
            advance(1200);
            save(dir, "dark_artists.raw");
        } else if (strcmp(only, "dark-settings") == 0) {
            shelf_preview_open_app("settings");
            advance(800);
            save(dir, "dark_settings.raw");
        } else if (strcmp(only, "dark-theme-page") == 0) {
            shelf_preview_open_app("settings");
            advance(800);
            shelf_settings_preview_open("theme");
            advance(400);
            save(dir, "dark_theme_page.raw");
        } else if (strcmp(only, "dark-notes") == 0) {
            shelf_notes_init();
            shelf_note_info_t existing[4];
            if (shelf_notes_list(existing, 4) == 0) {
                shelf_notes_save(NULL, "HiBy R1 调音记录",
                                 "IE200 搭配 Warm Alabaster 曲线：低频 +1.5dB，人声微前凸。",
                                 NULL, 0);
            }
            shelf_preview_open_app("notes");
            advance(900);
            save(dir, "dark_notes.raw");
        } else if (strcmp(only, "dark-clock") == 0) {
            shelf_preview_open_app("clock");
            advance(900);
            save(dir, "dark_clock.raw");
        } else if (strcmp(only, "dark-files") == 0) {
            shelf_preview_open_app("files");
            advance(900);
            save(dir, "dark_files.raw");
        } else if (strcmp(only, "dark-calc") == 0) {
            shelf_preview_open_app("calculator");
            advance(800);
            save(dir, "dark_calc.raw");
        } else if (strcmp(only, "dark-gallery") == 0) {
            shelf_preview_open_app("photos");
            advance(1400);
            save(dir, "dark_gallery.raw");
        }
        reset_preview_theme();
        return 0;
    }

    /* ---------------- v3 Flagship Interactions ---------------- */
    if (strcmp(only, "music-artist-detail") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("music");
        advance(1000);
        shelf_music_ui_preview_artist_detail(1); /* Bill Evans (2 albums + active spotlight) */
        advance(1200);
        save(dir, "music_artist_detail.raw");
        return 0;
    }

    if (strcmp(only, "music-browse-collapsed") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("music");
        advance(1000);
        shelf_music_ui_preview_browse_scroll(140);
        advance(400);
        save(dir, "music_browse_collapsed.raw");
        return 0;
    }

    if (strcmp(only, "music-hero-peek") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("music");
        advance(1200);
        shelf_music_ui_preview_hero_peek(-145);
        advance(200);
        save(dir, "music_hero_peek.raw");
        return 0;
    }

    if (strcmp(only, "music-mini-peek") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("music");
        advance(1000);
        shelf_music_ui_preview_mini_peek(-145);
        advance(200);
        save(dir, "music_mini_peek.raw");
        return 0;
    }

    if (strcmp(only, "music-wps-peek") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("music");
        advance(1000);
        shelf_music_ui_preview_wps_peek(-145);
        advance(300);
        save(dir, "music_wps_peek.raw");
        return 0;
    }

    if (strcmp(only, "eq-drag-loupe") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("settings");
        advance(800);
        open_settings_item("音频", "音效");
        advance(600);
        shelf_eq_ui_preview_drag_band(2);
        advance(200);
        save(dir, "eq_drag_loupe.raw");
        return 0;
    }

    if (strcmp(only, "ime-key-popup") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("notes");
        advance(900);
        click_label("新建");
        advance(600);
        lv_obj_t * ta = find_textarea(lv_screen_active());
        if (ta) lv_obj_send_event(ta, LV_EVENT_CLICKED, NULL);
        advance(500);
        shelf_ime_preview_press_key("g");
        advance(200);
        save(dir, "ime_key_popup.raw");
        return 0;
    }

    if (strcmp(only, "volume-hud") == 0) {
        shelf_preview_show_page(0);
        advance(300);
        shelf_ui_preview_volume_hud(76, false, 85);
        advance(150);
        save(dir, "volume_hud.raw");
        return 0;
    }

    if (strcmp(only, "drawer-peek") == 0) {
        shelf_preview_show_page(0);
        advance(300);
        shelf_drawer_open();
        advance(500);
        shelf_drawer_preview_peek(-145);
        advance(200);
        save(dir, "drawer_peek.raw");
        return 0;
    }

    if (strcmp(only, "notify-swipe") == 0) {
        shelf_preview_show_page(0);
        advance(300);
        shelf_notify_clear_all();
        shelf_notify_post("music", NULL, "音乐", "已切换至 Bill Evans · Waltz for Debby", 1);
        shelf_notify_post("calculator", NULL, "计算器", "12 × 3 + 4 = 40", 1);
        advance(400);
        shelf_drawer_open_notifications();
        advance(600);
        shelf_notify_preview_swipe(0, -145);
        advance(200);
        save(dir, "notify_swipe.raw");
        return 0;
    }

    if (strcmp(only, "lock-peek") == 0) {
        shelf_preview_show_page(0);
        advance(300);
        shelf_lockscreen_lock_now();
        advance(500);
        shelf_lockscreen_preview_peek(-145);
        advance(200);
        save(dir, "lock_peek.raw");
        return 0;
    }

    if (strcmp(only, "home-cc") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        bool hit = click_at(248, 24);
        advance(400);
        shelf_log("preview: home control-center hit=%d open=%d", hit ? 1 : 0,
                  shelf_drawer_is_open() ? 1 : 0);
        save(dir, "home_control_center.raw");
        return 0;
    }

    if (strcmp(only, "app-chrome") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("settings");
        advance(900);
        shelf_log("preview: app chrome before close");
        shelf_ui_close_app();
        advance(900);
        save(dir, "app_chrome_closed.raw");
        return 0;
    }

    if (strcmp(only, "eq") == 0 || strcmp(only, "settings-eq") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("settings");
        advance(800);
        open_settings_item("音频", "音效");
        advance(800);
        save(dir, strcmp(only, "eq") == 0 ? "eq.raw" : "settings_eq.raw");
        return 0;
    }

    if (strcmp(only, "settings-peq") == 0 ||
        strcmp(only, "settings-mseb") == 0 ||
        strcmp(only, "settings-fx") == 0) {
        const char * item = strcmp(only, "settings-peq") == 0 ? "参数均衡" :
                            strcmp(only, "settings-mseb") == 0 ? "MSEB" : "音质增强";
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("settings");
        advance(800);
        open_settings_item("音频", item);
        advance(800);
        save(dir, strcmp(only, "settings-peq") == 0 ? "settings_peq.raw" :
                   strcmp(only, "settings-mseb") == 0 ? "settings_mseb.raw" :
                                                        "settings_fx.raw");
        return 0;
    }

    if (strcmp(only, "settings-audio") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("settings");
        advance(800);
        open_settings_item("音频", "音频输出");
        advance(800);
        save(dir, "settings_audio.raw");
        return 0;
    }

    if (strcmp(only, "settings-scrolled") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("settings");
        advance(1000);
        shelf_settings_preview_scroll(140);
        advance(400);
        save(dir, "settings_scrolled.raw");
        return 0;
    }

    if (strcmp(only, "settings-music-ui") == 0 ||
        strcmp(only, "settings-music-ui-qq") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("settings");
        advance(800);
        open_settings_item("音乐与界面", "音乐界面");
        advance(800);
        if (strcmp(only, "settings-music-ui-qq") == 0) {
            lv_obj_t * row = find_label(lv_screen_active(), "QQ 音乐风格");
            if (row)
                lv_obj_send_event(lv_obj_get_parent(row), LV_EVENT_SHORT_CLICKED, NULL);
            advance(400);
            save(dir, "settings_music_ui_qq.raw");
        } else {
            save(dir, "settings_music_ui.raw");
        }
        return 0;
    }

    if (strcmp(only, "music-browse") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("music");
        advance(1200);
        const char * pages[] = {"artists.raw", "library.raw", "folders.raw", "music.raw"};
        for (int i = 0; i < 4; i++) {
            if (!click_at(72 + ((i + 1) % 4) * 112, 720)) return 1;
            advance(300);
            save(dir, pages[i]);
        }
        return 0;
    }

    if (strcmp(only, "music-home-playing") == 0) {
        write_fake_home_state();
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("music");
        advance(1200);
        save(dir, "music_home_playing.raw");
        return 0;
    }

    if (strcmp(only, "music-home-scrolled") == 0) {
        write_fake_home_state();
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("music");
        advance(1200);
        shelf_music_ui_preview_home_scroll(368);
        advance(600);
        save(dir, "music_home_scrolled.raw");
        return 0;
    }

    if (strcmp(only, "music-home-scrollback") == 0) {
        write_fake_home_state();
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("music");
        advance(1200);
        shelf_music_ui_preview_home_scroll(368);
        advance(600);
        shelf_music_ui_preview_home_scroll(0);
        advance(600);
        save(dir, "music_home_scrollback.raw");
        return 0;
    }

    if (strcmp(only, "music-qq") == 0 || strcmp(only, "music-classic") == 0 ||
        strcmp(only, "music-apple-scrolled") == 0) {
        if (strcmp(only, "music-qq") == 0)
            shelf_music_ui_preview_style(SHELF_MUSIC_STYLE_QQ);
        else if (strcmp(only, "music-classic") == 0)
            shelf_music_ui_preview_style(SHELF_MUSIC_STYLE_CLASSIC);
        else
            shelf_music_ui_preview_style(SHELF_MUSIC_STYLE_APPLE);
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("music");
        advance(1200);
        if (strcmp(only, "music-apple-scrolled") == 0) {
            shelf_music_ui_preview_scroll(140);
            advance(400);
            save(dir, "music_apple_scrolled.raw");
        } else {
            save(dir, strcmp(only, "music-qq") == 0 ? "music_qq.raw" : "music_classic.raw");
        }
        return 0;
    }

    if (strcmp(only, "settings-artist") == 0 ||
        strcmp(only, "settings-artist-toggle") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("settings");
        advance(800);
        open_settings_item("音乐与界面", "歌手");
        advance(800);
        if (strcmp(only, "settings-artist-toggle") == 0) {
            lv_obj_t * row = find_label(lv_screen_active(), "拆分专辑艺术家");
            if (row)
                lv_obj_send_event(lv_obj_get_parent(row), LV_EVENT_SHORT_CLICKED, NULL);
            advance(300);
            lv_obj_t * xpill = find_label(lv_screen_active(), "x");
            if (xpill)
                lv_obj_send_event(lv_obj_get_parent(xpill), LV_EVENT_SHORT_CLICKED, NULL);
            advance(300);
            save(dir, "settings_artist_toggled.raw");
        } else {
            save(dir, "settings_artist.raw");
        }
        return 0;
    }

    if (strcmp(only, "music-albums") == 0 || strcmp(only, "music-lyrics") == 0 ||
        strcmp(only, "music-album-detail") == 0 ||
        strcmp(only, "music-singers") == 0 ||
        strcmp(only, "music-singer-detail") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("music");
        advance(1200);
        if (strcmp(only, "music-albums") == 0) {
            lv_obj_t * label = find_label(lv_screen_active(), "专辑");
            if (label)
                lv_obj_send_event(lv_obj_get_parent(label), LV_EVENT_SHORT_CLICKED, NULL);
            advance(500);
            save(dir, "music_albums.raw");
        } else if (strcmp(only, "music-album-detail") == 0) {
            lv_obj_t * tab = find_label(lv_screen_active(), "专辑");
            if (tab)
                lv_obj_send_event(lv_obj_get_parent(tab), LV_EVENT_SHORT_CLICKED, NULL);
            advance(400);
            lv_obj_t * album = find_label(lv_screen_active(), "First Album");
            if (album)
                lv_obj_send_event(lv_obj_get_parent(album), LV_EVENT_SHORT_CLICKED, NULL);
            advance(500);
            save(dir, "music_album_detail.raw");
        } else if (strcmp(only, "music-singers") == 0 ||
                   strcmp(only, "music-singer-detail") == 0) {
            lv_obj_t * tab = find_label(lv_screen_active(), "歌手");
            if (tab)
                lv_obj_send_event(lv_obj_get_parent(tab), LV_EVENT_SHORT_CLICKED, NULL);
            advance(400);
            if (strcmp(only, "music-singer-detail") == 0) {
                lv_obj_t * singer = find_label(lv_screen_active(), "Beta");
                if (singer)
                    lv_obj_send_event(lv_obj_get_parent(singer), LV_EVENT_SHORT_CLICKED, NULL);
                advance(500);
                save(dir, "music_singer_detail.raw");
            } else {
                advance(500);
                save(dir, "music_singers.raw");
            }
        } else {
            lv_obj_t * label = find_label(lv_screen_active(), "歌词");
            if (label)
                lv_obj_send_event(lv_obj_get_parent(label), LV_EVENT_SHORT_CLICKED, NULL);
            advance(500);
            save(dir, "music_lyrics.raw");
        }
        return 0;
    }

    if (strcmp(only, "music-home-list") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("music");
        advance(1200);
        click_label("曲库");
        advance(700);
        save(dir, "music_home_list.raw");
        return 0;
    }

    if (strcmp(only, "music-list-home") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("music");
        advance(900);
        shelf_music_ui_preview_list();
        advance(400);
        bool hit = click_at(60, 22);
        advance(500);
        shelf_log("preview: music list home hit=%d", hit ? 1 : 0);
        save(dir, "music_list_home.raw");
        return 0;
    }

    if (strcmp(only, "music-wps-queue") == 0) {
        write_fake_playing_state();
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("music");
        advance(900);
        shelf_music_ui_preview_wps();
        advance(500);
        bool hit = click_at(436, 52);
        advance(500);
        shelf_log("preview: music WPS queue hit=%d", hit ? 1 : 0);
        save(dir, "music_wps_queue.raw");
        return 0;
    }

    if (strcmp(only, "music-list") == 0 || strcmp(only, "music-wps") == 0 ||
        strcmp(only, "music-wps-lyrics") == 0 ||
        strcmp(only, "music-wps-compas") == 0 ||
        strcmp(only, "music-wps-minimal") == 0 ||
        strcmp(only, "music-queue") == 0) {
        write_fake_playing_state();
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("music");
        advance(900);
        if (strcmp(only, "music-wps") == 0 || strcmp(only, "music-wps-lyrics") == 0 ||
            strcmp(only, "music-wps-compas") == 0 ||
            strcmp(only, "music-wps-minimal") == 0) {
            shelf_music_ui_preview_wps();
            if (strcmp(only, "music-wps-compas") == 0)
                shelf_music_ui_preview_wps_layout(1);
            else if (strcmp(only, "music-wps-minimal") == 0)
                shelf_music_ui_preview_wps_layout(2);
            if (strcmp(only, "music-wps-lyrics") == 0)
                shelf_music_ui_preview_wps_lyrics();
            advance(500);
        } else if (strcmp(only, "music-queue") == 0) {
            shelf_music_ui_preview_list();
            advance(400);
            shelf_music_ui_preview_queue();
            advance(500);
        } else {
            shelf_music_ui_preview_list();
            advance(500);
        }
        save(dir, only);
        return 0;
    }

    if (strcmp(only, "calc-result") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("calculator");
        advance(800);
        static const char * const seq[] = {"1", "2", "×", "3", "+", "4"};
        for (size_t i = 0; i < sizeof(seq) / sizeof(seq[0]); i++) {
            click_label(seq[i]);
            advance(80);
        }
        click_label("=");
        advance(500);
        save(dir, "calc_result.raw");
        return 0;
    }

    if (strcmp(only, "ime-notes") == 0 || strcmp(only, "ime-cn") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("notes");
        advance(900);
        click_label("新建");
        advance(600);
        lv_obj_t * ta = find_textarea(lv_screen_active());
        if (ta) lv_obj_send_event(ta, LV_EVENT_CLICKED, NULL);
        advance(600);
        if (strcmp(only, "ime-cn") == 0) {
            shelf_ime_preview_set_cn(true);
            advance(200);
            shelf_ime_preview_type("ni");
            advance(400);
        }
        save(dir, strcmp(only, "ime-cn") == 0 ? "ime_cn.raw" : "ime_notes.raw");
        return 0;
    }

    if (strcmp(only, "settings-wifi") == 0 || strcmp(only, "settings-bt") == 0 ||
        strcmp(only, "settings-bt-dac") == 0 || strcmp(only, "settings-otg") == 0) {
        if (strcmp(only, "settings-wifi") == 0) {
            shelf_wifi_state_t ws;
            memset(&ws, 0, sizeof(ws));
            ws.enabled = true;
            ws.associated = true;
            snprintf(ws.ssid, sizeof(ws.ssid), "HomeWiFi");
            snprintf(ws.ip, sizeof(ws.ip), "192.168.1.23");
            ws.signal = 3;
            ws.ap_count = 3;
            snprintf(ws.aps[0].ssid, sizeof(ws.aps[0].ssid), "HomeWiFi");
            ws.aps[0].signal = 4; ws.aps[0].secured = true; ws.aps[0].saved = true;
            snprintf(ws.aps[1].ssid, sizeof(ws.aps[1].ssid), "ChinaNet-5G");
            ws.aps[1].signal = 3; ws.aps[1].secured = true;
            snprintf(ws.aps[2].ssid, sizeof(ws.aps[2].ssid), "Guest");
            ws.aps[2].signal = 1; ws.aps[2].secured = false;
            ws.saved_count = 1;
            snprintf(ws.saved[0].ssid, sizeof(ws.saved[0].ssid), "HomeWiFi");
            ws.saved[0].id = 0; ws.saved[0].current = true;
            shelf_wifi_preview_set(&ws);
        } else if (strcmp(only, "settings-bt") == 0) {
            shelf_bt_state_t bs;
            memset(&bs, 0, sizeof(bs));
            bs.enabled = true;
            bs.adapter_present = true;
            bs.connected = true;
            bs.audio_connected = true;
            snprintf(bs.conn_mac, sizeof(bs.conn_mac), "30:21:40:AA:BB:CC");
            snprintf(bs.conn_name, sizeof(bs.conn_name), "WH-1000XM5");
            bs.dev_count = 3;
            bs.transmit_enabled = true;
            bs.transmit_active = true;
            snprintf(bs.message, sizeof(bs.message), "蓝牙发射已开启");
            snprintf(bs.devs[0].mac, sizeof(bs.devs[0].mac), "30:21:40:AA:BB:CC");
            snprintf(bs.devs[0].name, sizeof(bs.devs[0].name), "WH-1000XM5");
            bs.devs[0].paired = true; bs.devs[0].connected = true; bs.devs[0].rssi = -45;
            snprintf(bs.devs[1].mac, sizeof(bs.devs[1].mac), "40:11:22:33:44:55");
            snprintf(bs.devs[1].name, sizeof(bs.devs[1].name), "Redmi Buds 5");
            bs.devs[1].rssi = -62;
            snprintf(bs.devs[2].mac, sizeof(bs.devs[2].mac), "50:66:77:88:99:AA");
            snprintf(bs.devs[2].name, sizeof(bs.devs[2].name), "JBL Flip 6");
            bs.devs[2].paired = true; bs.devs[2].rssi = -70;
            shelf_bt_preview_set(&bs);
        } else if (strcmp(only, "settings-bt-dac") == 0) {
            shelf_bt_state_t bs;
            memset(&bs, 0, sizeof(bs));
            bs.enabled = true;
            bs.adapter_present = true;
            bs.dac_mode = true;
            bs.dac_receiving = true;
            bs.connected = true;
            bs.dac_phone_control = true;
            snprintf(bs.conn_mac, sizeof(bs.conn_mac), "7C:11:22:33:44:55");
            snprintf(bs.conn_name, sizeof(bs.conn_name), "Xiaomi 14");
            snprintf(bs.dac_mac, sizeof(bs.dac_mac), "7C:11:22:33:44:55");
            snprintf(bs.dac_status, sizeof(bs.dac_status), "playing");
            snprintf(bs.dac_title, sizeof(bs.dac_title), "夜曲");
            snprintf(bs.dac_artist, sizeof(bs.dac_artist), "周杰伦");
            snprintf(bs.dac_album, sizeof(bs.dac_album), "十一月的萧邦");
            bs.dac_duration_ms = 225000;
            bs.dac_position_ms = 47000;
            if (access("/r1fw/work/shelf_preview/bt_cover.jpg", R_OK) == 0)
                snprintf(bs.dac_art_path, sizeof(bs.dac_art_path),
                         "/r1fw/work/shelf_preview/bt_cover.jpg");
            snprintf(bs.message, sizeof(bs.message), "蓝牙 DAC 正在接收：Xiaomi 14");
            shelf_bt_preview_set(&bs);
        } else {
            shelf_otg_state_t os;
            memset(&os, 0, sizeof(os));
            os.enabled = true;
            os.count = 1;
            snprintf(os.drives[0].device, sizeof(os.drives[0].device), "sda1");
            snprintf(os.drives[0].mount, sizeof(os.drives[0].mount), "/card/USB1");
            snprintf(os.drives[0].label, sizeof(os.drives[0].label), "SANDISK");
            snprintf(os.drives[0].fstype, sizeof(os.drives[0].fstype), "exfat");
            shelf_otg_preview_set(&os);
        }
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("settings");
        advance(800);
        click_label("连接");
        advance(600);
        click_label(strcmp(only, "settings-wifi") == 0 ? "无线网络" :
                    (strcmp(only, "settings-bt") == 0 || strcmp(only, "settings-bt-dac") == 0) ? "蓝牙" :
                    "USB OTG");
        advance(600);
        const char * name = strcmp(only, "settings-wifi") == 0 ? "settings_wifi.raw" :
                            strcmp(only, "settings-bt") == 0 ? "settings_bt.raw" :
                            strcmp(only, "settings-bt-dac") == 0 ? "settings_bt_dac.raw" :
                                                              "settings_otg.raw";
        save(dir, name);
        return 0;
    }

    if (strcmp(only, "settings-wps") == 0 || strcmp(only, "settings-keys") == 0 ||
        strcmp(only, "settings-search") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("settings");
        advance(800);
        if (strcmp(only, "settings-wps") == 0) {
            click_label("音乐与界面");
            advance(600);
            click_label("播放界面");
            advance(600);
            save(dir, "settings_wps.raw");
        } else if (strcmp(only, "settings-keys") == 0) {
            click_label("系统");
            advance(600);
            click_label("按键设置");
            advance(600);
            save(dir, "settings_keys.raw");
        } else {
            lv_obj_t * ta = find_textarea(lv_screen_active());
            if (ta) lv_textarea_set_text(ta, "按键");
            advance(400);
            save(dir, "settings_search.raw");
        }
        return 0;
    }

    if (strcmp(only, "gallery-view") == 0 || strcmp(only, "gallery-info") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("photos");
        advance(1600);
        const char * env = getenv("SHELF_ROOT");
        if (!env || !env[0]) env = "/r1fw/work/shelf_card";
        char p1[640], p2[640], p3[640];
        snprintf(p1, sizeof(p1), "%s/Pictures/sample-sunset.jpg", env);
        snprintf(p2, sizeof(p2), "%s/Pictures/sample-ocean.jpg", env);
        snprintf(p3, sizeof(p3), "%s/Pictures/sample-portrait.png", env);
        const char * paths[3] = { p1, p2, p3 };
        shelf_gallery_open_viewer(paths, 3, 0);
        advance(500);
        if (strcmp(only, "gallery-info") == 0) {
            click_label("信息");
            advance(400);
            save(dir, "gallery_info.raw");
        } else {
            save(dir, "gallery_view.raw");
        }
        return 0;
    }

    if (strcmp(only, "lock") == 0) {
        shelf_preview_show_page(0);
        advance(300);
        shelf_lockscreen_lock_now();
        advance(500);
        save(dir, "lock.raw");
        return 0;
    }

    if (strcmp(only, "lock-unlock") == 0) {
        shelf_preview_show_page(0);
        advance(300);
        shelf_lockscreen_lock_now();
        advance(300);
        click_label("上滑解锁");
        advance(500);
        save(dir, "lock_unlock.raw");
        return 0;
    }

    if (strcmp(only, "settings-lock") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("settings");
        advance(800);
        click_label("系统");
        advance(600);
        click_label("锁屏");
        advance(600);
        save(dir, "settings_lock.raw");
        return 0;
    }

    if (strcmp(only, "settings-display") == 0 || strcmp(only, "settings-about") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("settings");
        advance(800);
        open_settings_item("系统",
                           strcmp(only, "settings-display") == 0 ? "显示" : "关于本机");
        advance(600);
        save(dir, strcmp(only, "settings-display") == 0 ? "settings_display.raw"
                                                        : "settings_about.raw");
        return 0;
    }

    if (strcmp(only, "music-artists") == 0 || strcmp(only, "music-library") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("music");
        advance(1200);
        if (!click_label(strcmp(only, "music-artists") == 0 ? "艺人" : "曲库"))
            click_at(strcmp(only, "music-artists") == 0 ? 184 : 296, 712);
        advance(1200);
        save(dir, strcmp(only, "music-artists") == 0 ? "music_artists.raw"
                                                     : "music_library.raw");
        return 0;
    }

    if (strcmp(only, "clock-alarm") == 0 || strcmp(only, "clock-timer") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("clock");
        advance(1000);
        click_label(strcmp(only, "clock-alarm") == 0 ? "闹钟" : "计时");
        advance(600);
        save(dir, strcmp(only, "clock-alarm") == 0 ? "clock_alarm.raw"
                                                   : "clock_timer.raw");
        return 0;
    }

    if (strcmp(only, "notes-populated") == 0) {
        shelf_notes_init();
        shelf_note_info_t existing[4];
        if (shelf_notes_list(existing, 4) == 0) {
            shelf_notes_save(NULL, "HiBy R1 调音记录",
                             "IE200 搭配 Warm Alabaster 曲线：低频 +1.5dB，人声微前凸，高频顺滑耐听。",
                             NULL, 0);
            shelf_notes_save(NULL, "爵士唱片收藏清单",
                             "Bill Evans - Waltz for Debby\nMiles Davis - Kind of Blue\nRyuichi Sakamoto - async",
                             NULL, 0);
            shelf_notes_save(NULL, "周末出行准备",
                             "便携耳放、4.4mm 平衡线、256GB TF 卡与备用耳机套。",
                             NULL, 0);
        }
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("notes");
        advance(1000);
        save(dir, "notes_populated.raw");
        return 0;
    }

    if (strncmp(only, "open:", 5) == 0) {
        char name[96];
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app(only + 5);
        advance(1500);
        snprintf(name, sizeof(name), "%s.raw", only + 5);
        save(dir, name);
        return 0;
    }

    if (strcmp(only, "drawer") == 0 || strcmp(only, "drawer-music") == 0) {
        shelf_preview_show_page(0);
        advance(300);
        if (strcmp(only, "drawer-music") == 0) {
            shelf_preview_open_app("music");
            advance(1000);
        }
        shelf_drawer_open();
        advance(500);
        save(dir, strcmp(only, "drawer-music") == 0 ? "drawer_music.raw" : "drawer.raw");
        return 0;
    }

    if (strcmp(only, "drawer-notify") == 0) {
        shelf_preview_show_page(0);
        advance(300);
        shelf_drawer_open();
        advance(500);
        click_label("通知");
        advance(600);
        save(dir, "drawer_notify.raw");
        return 0;
    }

    if (strcmp(only, "drawer-notify-item") == 0) {
        shelf_preview_show_page(0);
        advance(300);
        shelf_notify_clear_all();
        shelf_notify_post("calculator", NULL, "计算器", "12 + 3 = 15", 1);
        advance(500);
        shelf_drawer_open_notifications();
        advance(700);
        save(dir, "drawer_notify_item.raw");
        click_label("计算器");
        advance(700);
        save(dir, "drawer_notify_opened.raw");
        return 0;
    }

    if (strcmp(only, "notify") == 0) {
        advance(500);
        shelf_drawer_open_notifications();
        advance(500);
        save(dir, "notify.raw");
        return 0;
    }

    if (strcmp(only, "notes-save") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("notes");
        advance(1200);
        lv_obj_t * label = find_label(lv_screen_active(), "保存");
        if (label) {
            lv_obj_send_event(lv_obj_get_parent(label), LV_EVENT_SHORT_CLICKED, NULL);
            shelf_log("preview: notes save clicked");
        } else {
            shelf_log("preview: notes save button not found");
        }
        advance(800);
        shelf_drawer_open_notifications();
        advance(500);
        save(dir, "notes_notify.raw");
        return 0;
    }

    if (strcmp(only, "banner") == 0) {
        advance(300);
        shelf_notify_post("calculator", NULL, "计算器", "12 + 3 = 15", 1);
        advance(600);
        save(dir, "banner.raw");
        return 0;
    }

    if (strcmp(only, "app") == 0) {
        shelf_preview_show_page(0);
        advance(200);
        shelf_preview_open_app("music");
        advance(700);
        save(dir, "app.raw");
        return 0;
    }

    advance(400);
    save(dir, "home.raw");

    shelf_preview_show_page(1);
    advance(250);
    save(dir, "page2.raw");

    shelf_preview_show_page(0);
    advance(250);
    shelf_preview_open_app("music");
    advance(700);
    save(dir, "app.raw");

    return 0;
}
