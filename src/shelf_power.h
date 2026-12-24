#ifndef SHELF_POWER_H
#define SHELF_POWER_H

#include <stdbool.h>
#include <stdint.h>

/* Persisted power management policy (power.cfg). */
typedef struct {
    int auto_screen_off_sec;  /* 0 = never, 30 / 60 / 120 / 300; default 60 */
    int idle_shutdown_min;    /* 0 = off, 15 / 30 / 60; default 30 */
} shelf_power_config_t;

/* Backlight, screen on/off and shutdown helpers for the R1 hardware
 * (/sys/class/backlight/backlight_pwm0, fb0 blank). Safe no-ops on host. */
void shelf_power_init(void);
void shelf_power_poll(void);
int shelf_power_brightness_get(void);
void shelf_power_brightness_set(int percent);
bool shelf_power_screen_is_on(void);
void shelf_power_screen_set(bool on);
void shelf_power_screen_toggle(void);
void shelf_power_shutdown(void);

/* Power policy config (auto screen-off & idle auto-shutdown). */
void shelf_power_load_config(void);
bool shelf_power_save_config(void);
const shelf_power_config_t * shelf_power_config(void);
int shelf_power_auto_screen_off_get(void);
void shelf_power_auto_screen_off_set(int sec);
int shelf_power_idle_shutdown_get(void);
void shelf_power_idle_shutdown_set(int min);

/* Optional monotonic activity tracker for auto screen-off / idle shutdown. */
void shelf_power_note_activity(void);
uint32_t shelf_power_idle_sec(void);

#endif
