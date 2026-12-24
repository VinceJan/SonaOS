#include "shelf_power.h"
#include "shelf.h"

#include <dirent.h>
#include <errno.h>
#ifndef HOST_PREVIEW
#include <fcntl.h>
#include <linux/fb.h>
#include <sys/ioctl.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/reboot.h>
#include <time.h>
#include <unistd.h>

#define BACKLIGHT_DIR "/sys/class/backlight"
#define FB_BLANK_PATH "/sys/class/graphics/fb0/blank"
#define POWER_MIN_PERCENT 5
#define POWER_DEFAULT_SCREEN_OFF_SEC 60
#define POWER_DEFAULT_IDLE_SHUTDOWN_MIN 30

static char g_bl_path[320];
static int g_bl_max;
static bool g_have_backlight;
static int g_brightness = 62;
static bool g_screen_on = true;
static bool g_brightness_dirty;
static uint64_t g_dirty_since;
static shelf_power_config_t g_power_cfg = {
    POWER_DEFAULT_SCREEN_OFF_SEC,
    POWER_DEFAULT_IDLE_SHUTDOWN_MIN
};
static uint64_t g_last_activity_ms;

static uint64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t) ts.tv_sec * 1000ull + (uint64_t) ts.tv_nsec / 1000000ull;
}

static int read_int_path(const char * path)
{
    FILE * f = fopen(path, "r");
    if (!f) return -1;
    int v = -1;
    if (fscanf(f, "%d", &v) != 1) v = -1;
    fclose(f);
    return v;
}

static void write_fb_blank(bool blank)
{
    FILE * f = fopen(FB_BLANK_PATH, "w");
    if (f) {
        fprintf(f, "%d\n", blank ? 4 : 0);
        fflush(f);
        fclose(f);
        return;
    }
#ifndef HOST_PREVIEW
    int fd = open("/dev/fb0", O_RDWR);
    if (fd >= 0) {
        (void) ioctl(fd, FBIOBLANK, blank ? FB_BLANK_POWERDOWN : FB_BLANK_UNBLANK);
        close(fd);
    }
#endif
}

static void write_backlight_raw(int raw)
{
    if (!g_have_backlight || !g_bl_path[0]) return;
    FILE * f = fopen(g_bl_path, "w");
    if (!f) return;
    fprintf(f, "%d\n", raw < 0 ? 0 : raw);
    fflush(f);
    fclose(f);
}

#ifndef HOST_PREVIEW
static void wake_flush_fb_buffers(void)
{
    static bool s_in_wake_flush;
    if (s_in_wake_flush) return;

    lv_display_t * disp = lv_display_get_default();
    if (!disp || !lv_display_is_invalidation_enabled(disp)) return;

    s_in_wake_flush = true;
    lv_obj_t * scr = lv_screen_active();
    lv_obj_t * top = lv_layer_top();
    /* Paint both front and back /dev/fb0 buffers AFTER FB_BLANK_UNBLANK while
     * backlight is still 0, so panel power-on/DMA reset never exposes a
     * half-black or stale frame. */
    for (int pass = 0; pass < 2; pass++) {
        if (scr) lv_obj_invalidate(scr);
        if (top) lv_obj_invalidate(top);
        lv_refr_now(disp);
    }
    s_in_wake_flush = false;
}
#endif

static int percent_to_raw(int pct)
{
    if (pct < POWER_MIN_PERCENT) pct = POWER_MIN_PERCENT;
    if (pct > 100) pct = 100;
    if (g_bl_max <= 0) return 0;
    int raw = (g_bl_max * pct + 50) / 100;
    if (raw < 1) raw = 1;
    if (raw > g_bl_max) raw = g_bl_max;
    return raw;
}

static void probe_backlight(void)
{
    g_have_backlight = false;
    g_bl_path[0] = '\0';
    g_bl_max = 0;
    DIR * d = opendir(BACKLIGHT_DIR);
    if (!d) return;
    struct dirent * ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        char maxp[320], brp[320];
        snprintf(maxp, sizeof(maxp), "%s/%s/max_brightness", BACKLIGHT_DIR, ent->d_name);
        snprintf(brp, sizeof(brp), "%s/%s/brightness", BACKLIGHT_DIR, ent->d_name);
        int maxv = read_int_path(maxp);
        if (maxv <= 0) continue;
        g_bl_max = maxv;
        snprintf(g_bl_path, sizeof(g_bl_path), "%s", brp);
        g_have_backlight = true;
        int raw = read_int_path(brp);
        if (raw >= 0) {
            g_brightness = (raw * 100 + maxv / 2) / maxv;
            if (g_brightness < POWER_MIN_PERCENT) g_brightness = POWER_MIN_PERCENT;
            if (g_brightness > 100) g_brightness = 100;
        }
        break;
    }
    closedir(d);
}

static void load_brightness_cfg(void)
{
    char path[512];
    shelf_path(path, sizeof(path), "/display.cfg");
    FILE * f = fopen(path, "r");
    if (!f) return;
    char line[128];
    while (fgets(line, sizeof(line), f)) {
        char * nl = strpbrk(line, "\r\n");
        if (nl) *nl = '\0';
        if (strncmp(line, "brightness=", 11) == 0) {
            int v = atoi(line + 11);
            if (v < POWER_MIN_PERCENT) v = POWER_MIN_PERCENT;
            if (v > 100) v = 100;
            g_brightness = v;
        }
    }
    fclose(f);
}

static void save_brightness_cfg(void)
{
    char path[512], tmp[540];
    shelf_path(path, sizeof(path), "/display.cfg");
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE * f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "# shelf display\nbrightness=%d\n", g_brightness);
    fflush(f);
    fclose(f);
    rename(tmp, path);
    g_brightness_dirty = false;
}

static int sanitize_screen_off_sec(int sec)
{
    if (sec <= 0) return 0;
    if (sec < 10) return 10;
    if (sec > 3600) return 3600;
    return sec;
}

static int sanitize_idle_shutdown_min(int min)
{
    if (min <= 0) return 0;
    if (min > 1440) return 1440;
    return min;
}

void shelf_power_load_config(void)
{
    g_power_cfg.auto_screen_off_sec = POWER_DEFAULT_SCREEN_OFF_SEC;
    g_power_cfg.idle_shutdown_min = POWER_DEFAULT_IDLE_SHUTDOWN_MIN;
    char path[512];
    shelf_path(path, sizeof(path), "/power.cfg");
    FILE * f = fopen(path, "r");
    if (!f) return;
    char line[128];
    while (fgets(line, sizeof(line), f)) {
        char * nl = strpbrk(line, "\r\n");
        if (nl) *nl = '\0';
        if (!line[0] || line[0] == '#') continue;
        char * eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        if (strcmp(line, "auto_screen_off_sec") == 0) {
            g_power_cfg.auto_screen_off_sec = sanitize_screen_off_sec(atoi(eq + 1));
        } else if (strcmp(line, "idle_shutdown_min") == 0) {
            g_power_cfg.idle_shutdown_min = sanitize_idle_shutdown_min(atoi(eq + 1));
        }
    }
    fclose(f);
}

bool shelf_power_save_config(void)
{
    char path[512], tmp[540];
    shelf_path(path, sizeof(path), "/power.cfg");
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE * f = fopen(tmp, "w");
    if (!f) return false;
    fprintf(f, "# shelf power\n");
    fprintf(f, "auto_screen_off_sec=%d\n", g_power_cfg.auto_screen_off_sec);
    fprintf(f, "idle_shutdown_min=%d\n", g_power_cfg.idle_shutdown_min);
    fflush(f);
    int fd = fileno(f);
    if (fd >= 0) fsync(fd);
    fclose(f);
    return rename(tmp, path) == 0;
}

const shelf_power_config_t * shelf_power_config(void)
{
    return &g_power_cfg;
}

int shelf_power_auto_screen_off_get(void)
{
    return g_power_cfg.auto_screen_off_sec;
}

void shelf_power_auto_screen_off_set(int sec)
{
    int v = sanitize_screen_off_sec(sec);
    if (g_power_cfg.auto_screen_off_sec == v) return;
    g_power_cfg.auto_screen_off_sec = v;
    shelf_power_save_config();
}

int shelf_power_idle_shutdown_get(void)
{
    return g_power_cfg.idle_shutdown_min;
}

void shelf_power_idle_shutdown_set(int min)
{
    int v = sanitize_idle_shutdown_min(min);
    if (g_power_cfg.idle_shutdown_min == v) return;
    g_power_cfg.idle_shutdown_min = v;
    shelf_power_save_config();
}

void shelf_power_note_activity(void)
{
    g_last_activity_ms = now_ms();
}

uint32_t shelf_power_idle_sec(void)
{
    uint64_t now = now_ms();
    if (g_last_activity_ms == 0 || now <= g_last_activity_ms) return 0;
    return (uint32_t) ((now - g_last_activity_ms) / 1000ull);
}

void shelf_power_init(void)
{
    probe_backlight();
    load_brightness_cfg();
    shelf_power_load_config();
    g_screen_on = true;
    g_brightness_dirty = false;
    g_last_activity_ms = now_ms();
    /* Always unblank fb0 before setting backlight brightness so cold boot
     * never illuminates a blanked or mid-reset panel. */
    write_fb_blank(false);
    if (g_have_backlight && g_screen_on)
        write_backlight_raw(percent_to_raw(g_brightness));
}

void shelf_power_poll(void)
{
    if (g_brightness_dirty && now_ms() - g_dirty_since >= 800) {
        save_brightness_cfg();
    }
}

int shelf_power_brightness_get(void)
{
    return g_brightness;
}

void shelf_power_brightness_set(int percent)
{
    if (percent < POWER_MIN_PERCENT) percent = POWER_MIN_PERCENT;
    if (percent > 100) percent = 100;
    g_brightness = percent;
    if (g_screen_on) {
        write_backlight_raw(percent_to_raw(g_brightness));
        if (g_have_backlight) {
            g_brightness_dirty = true;
            g_dirty_since = now_ms();
        }
    }
}

bool shelf_power_screen_is_on(void)
{
    return g_screen_on;
}

void shelf_power_screen_set(bool on)
{
    if (on == g_screen_on) return;
    g_screen_on = on;
    if (on) {
        g_last_activity_ms = now_ms();
        /* Unblank fb0 first while backlight is still 0, repaint both fb0
         * double buffers on the live LCD controller, wait ~1 VSYNC for DMA
         * scanout, then illuminate the backlight cleanly. */
        write_fb_blank(false);
#ifndef HOST_PREVIEW
        usleep(15000);
        wake_flush_fb_buffers();
        usleep(20000);
#endif
        write_backlight_raw(percent_to_raw(g_brightness));
    } else {
        /* Turn backlight completely dark before powering down the LCD
         * controller so the panel never flashes garbage on sleep. */
        write_backlight_raw(0);
#ifndef HOST_PREVIEW
        usleep(10000);
#endif
        write_fb_blank(true);
        if (g_have_backlight) {
            g_brightness_dirty = true;
            g_dirty_since = now_ms();
        }
    }
}

void shelf_power_screen_toggle(void)
{
    shelf_power_screen_set(!g_screen_on);
}

void shelf_power_shutdown(void)
{
    shelf_log("power: shutdown requested");
    if (g_have_backlight) write_backlight_raw(0);
    write_fb_blank(true);
    save_brightness_cfg();
    sync();
#ifndef HOST_PREVIEW
    reboot(RB_POWER_OFF);
#endif
}
