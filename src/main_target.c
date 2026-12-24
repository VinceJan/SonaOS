/* Shelf on the R1: the device entry point.
 *
 * The TF-card boot hook (S20switch) mounts this system's squashfs root and
 * binds the app directory over /opt/shelf, then the small /linuxrc stub copies
 * this binary into RAM and starts it. Everything below the UI is the stock
 * 4.4.94 kernel and its drivers.
 */
#include "shelf.h"
#include "shelf_power.h"

#include "src/drivers/display/fb/lv_linux_fbdev.h"
#include "src/drivers/evdev/lv_evdev.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#define TOUCH_POLL_ACTIVE_MS    8u
#define TOUCH_POLL_IDLE_MS      16u
#define TOUCH_POLL_SLEEP_MS     30u
#define WAKE_BOOST_MS           1500u

static uint32_t tick_get_cb(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t) ((uint64_t) ts.tv_sec * 1000ull + (uint64_t) ts.tv_nsec / 1000000ull);
}

static void fb_prepare_cold_boot(const char * fb_path)
{
    int fd = open(fb_path, O_RDWR);
    if (fd < 0) return;

    struct fb_fix_screeninfo finfo;
    struct fb_var_screeninfo vinfo;
    memset(&finfo, 0, sizeof(finfo));
    memset(&vinfo, 0, sizeof(vinfo));

    if (ioctl(fd, FBIOGET_FSCREENINFO, &finfo) == 0 &&
        ioctl(fd, FBIOGET_VSCREENINFO, &vinfo) == 0) {
        shelf_log("display: fb0 %ux%u (virt %ux%u) %ubpp offset=%u,%u line=%u smem=%u",
                  vinfo.xres, vinfo.yres, vinfo.xres_virtual, vinfo.yres_virtual,
                  vinfo.bits_per_pixel, vinfo.xoffset, vinfo.yoffset,
                  finfo.line_length, finfo.smem_len);
        /* Reset any non-zero pan offset left by bootloader/splash before LVGL
         * queries VSCREENINFO and maps double-buffer pages. */
        if (vinfo.xoffset != 0 || vinfo.yoffset != 0) {
            vinfo.xoffset = 0;
            vinfo.yoffset = 0;
            if (ioctl(fd, FBIOPAN_DISPLAY, &vinfo) != 0) {
                shelf_log("display: cold-boot pan reset failed: %s", strerror(errno));
            }
        }
    }
    close(fd);
}

static void fb_flush_both_buffers(lv_display_t * disp)
{
    if (!disp) return;
    lv_obj_t * scr = lv_screen_active();
    lv_obj_t * top = lv_layer_top();
    /* Paint both front and back /dev/fb0 pages synchronously so no residual
     * kernel/bootlogo or uninitialized black buffer half ever surfaces. */
    for (int pass = 0; pass < 2; pass++) {
        if (scr) lv_obj_invalidate(scr);
        if (top) lv_obj_invalidate(top);
        lv_refr_now(disp);
    }
}

static void drain_evdev_fd(int fd)
{
    if (fd < 0) return;
    struct input_event ev;
    int guard = 0;
    while (guard++ < 256 && read(fd, &ev, sizeof(ev)) == (ssize_t) sizeof(ev)) {
        /* Discard stale queued input events. */
    }
}

static void find_touch(char * out, size_t size)
{
    out[0] = '\0';
    for (int i = 0; i < 8; i++) {
        char name_path[96];
        snprintf(name_path, sizeof(name_path), "/sys/class/input/event%d/device/name", i);
        FILE * f = fopen(name_path, "r");
        if (!f) continue;
        char name[64] = "";
        if (fgets(name, sizeof(name), f)) {
            if (strstr(name, "hyn") || strstr(name, "goodix")) {
                snprintf(out, size, "/dev/input/event%d", i);
                fclose(f);
                return;
            }
        }
        fclose(f);
    }
    /* Same fallback the Compas player uses. */
    for (int i = 0; i < 2; i++) {
        char path[32];
        snprintf(path, sizeof(path), "/dev/input/event%d", i);
        if (access(path, R_OK) == 0) {
            snprintf(out, size, "%s", path);
            return;
        }
    }
}

int main(void)
{
    signal(SIGPIPE, SIG_IGN);
    lv_init();
    lv_tick_set_cb(tick_get_cb);

    fprintf(stderr, "\n=== Shelf starting ===\n");
    shelf_log("display: opening /dev/fb0");
    fb_prepare_cold_boot("/dev/fb0");

    lv_display_t * disp = lv_linux_fbdev_create();
    if (!disp) {
        fprintf(stderr, "shelf: no display\n");
        return 1;
    }
    lv_tick_set_cb(tick_get_cb);
    if (lv_linux_fbdev_set_file(disp, "/dev/fb0") != LV_RESULT_OK) {
        fprintf(stderr, "shelf: cannot open /dev/fb0\n");
        return 1;
    }

    char rot[512];
    shelf_path(rot, sizeof(rot), "/rotate180");
    if (access(rot, F_OK) == 0) {
        shelf_log("display: rotated 180");
        lv_display_set_rotation(disp, LV_DISPLAY_ROTATION_180);
    }

    int touch_fd = -1;
    lv_indev_t * touch_indev = NULL;
    char touch[64];
    find_touch(touch, sizeof(touch));
    if (touch[0]) {
        shelf_log("touch: %s", touch);
        touch_fd = open(touch, O_RDONLY | O_NOCTTY | O_CLOEXEC | O_NONBLOCK);
        if (touch_fd >= 0) {
            drain_evdev_fd(touch_fd);
            touch_indev = lv_evdev_create_fd(LV_INDEV_TYPE_POINTER, touch_fd);
            if (touch_indev) {
                lv_indev_set_display(touch_indev, disp);
            } else {
                /* lv_evdev_create_fd closes touch_fd on error. */
                touch_fd = -1;
                shelf_log("touch: evdev create failed");
            }
        } else {
            shelf_log("touch: open %s failed: %s", touch, strerror(errno));
        }
    } else {
        shelf_log("touch: no input device found");
    }

    shelf_ui_init(disp);

    /* Synchronously paint both /dev/fb0 pages before entering the event loop
     * so cold boot never presents a half-black or partial kernel splash. */
    fb_flush_both_buffers(disp);
    if (touch_indev) {
        lv_indev_reset(touch_indev, NULL);
        if (lv_indev_get_state(touch_indev) == LV_INDEV_STATE_RELEASED) {
            drain_evdev_fd(touch_fd);
        }
    }

    lv_timer_t * touch_timer = touch_indev ? lv_indev_get_read_timer(touch_indev) : NULL;
    uint32_t cur_touch_period = TOUCH_POLL_IDLE_MS;
    bool prev_screen_on = shelf_power_screen_is_on();
    bool wake_boost_active = true;
    uint32_t wake_boost_until = tick_get_cb() + WAKE_BOOST_MS;

    for (;;) {
        uint32_t wait_ms = lv_timer_handler();
        uint32_t now = tick_get_cb();
        bool screen_on = shelf_power_screen_is_on();

        if (screen_on != prev_screen_on) {
            prev_screen_on = screen_on;
            if (screen_on) {
                /* Screen just woke: discard any wake-tap press carryover or
                 * touch-IC resume noise without losing a pending release. */
                if (touch_indev) {
                    bool still_down = (lv_indev_get_state(touch_indev) == LV_INDEV_STATE_PRESSED);
                    lv_indev_reset(touch_indev, NULL);
                    if (still_down) {
                        lv_indev_wait_release(touch_indev);
                    } else {
                        drain_evdev_fd(touch_fd);
                    }
                }
                wake_boost_active = true;
                wake_boost_until = now + WAKE_BOOST_MS;
            } else {
                if (touch_indev) {
                    lv_indev_reset(touch_indev, NULL);
                }
                wake_boost_active = false;
            }
        }

        if (wake_boost_active && (int32_t) (now - wake_boost_until) >= 0) {
            wake_boost_active = false;
        }

        if (!screen_on) {
            if (touch_timer && cur_touch_period != TOUCH_POLL_SLEEP_MS) {
                cur_touch_period = TOUCH_POLL_SLEEP_MS;
                lv_timer_set_period(touch_timer, cur_touch_period);
            }
            /* Save battery while screen is off; keys_timer_cb (20ms) still
             * wakes the loop promptly for Power/Volume/Play physical keys. */
            if (wait_ms < 5) wait_ms = 5;
            else if (wait_ms > 25) wait_ms = 25;
        } else {
            bool pointer_down = touch_indev &&
                (lv_indev_get_state(touch_indev) == LV_INDEV_STATE_PRESSED);
            bool active = pointer_down ||
                (lv_anim_count_running() > 0) ||
                wake_boost_active;
            uint32_t want_period = active ? TOUCH_POLL_ACTIVE_MS : TOUCH_POLL_IDLE_MS;
            if (touch_timer && cur_touch_period != want_period) {
                cur_touch_period = want_period;
                lv_timer_set_period(touch_timer, cur_touch_period);
            }
            if (active) {
                /* Responsive 4-6ms loop ceiling during drags, animations, and
                 * post-wake unlock so touch never stalls behind a 16ms sleep. */
                if (wait_ms < 2) wait_ms = 2;
                else if (wait_ms > 6) wait_ms = 6;
            } else {
                if (wait_ms < 4) wait_ms = 4;
                else if (wait_ms > 16) wait_ms = 16;
            }
        }

        usleep(wait_ms * 1000u);
    }
    return 0;
}
