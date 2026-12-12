/* hal_linux.c: /dev/fb0 (480x800 portrait, rotated to 800x480) + Goodix touch via evdev. */
#include "hal.h"
#include "lvgl.h"
#include "util/log.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* Backlight sysfs dir (e.g. /sys/class/backlight/backlight_gpio0) and its max_brightness.
 * Sleep only switches the backlight: FBIOBLANK powerdown on the Creator 5 panel turned
 * the LCD off until a reboot (touch kept working, nothing could bring the image back). */
static char bl_dir[300];
static int bl_max = -1;

static void find_backlight(void) {
    DIR *d = opendir("/sys/class/backlight");
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char p[300];
        snprintf(p, sizeof p, "/sys/class/backlight/%s/max_brightness", e->d_name);
        FILE *f = fopen(p, "r");
        if (!f) continue;
        int m = -1;
        if (fscanf(f, "%d", &m) == 1 && m > 0) {
            snprintf(bl_dir, sizeof bl_dir, "/sys/class/backlight/%s", e->d_name);
            bl_max = m;
        }
        fclose(f);
        if (bl_max > 0) break;
    }
    closedir(d);
}

static uint32_t tick(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000u);
}

static const char *find_touch(char *out, size_t n) {
    const char *env = getenv("LVGL_EVDEV_DEV");
    if (env && *env) return env;
    DIR *d = opendir("/sys/class/input");
    if (!d) return NULL;
    struct dirent *e;
    const char *found = NULL;
    while (!found && (e = readdir(d))) {
        if (strncmp(e->d_name, "event", 5)) continue;
        char p[300], name[128] = "";
        snprintf(p, sizeof p, "/sys/class/input/%s/device/name", e->d_name);
        FILE *f = fopen(p, "r");
        if (!f) continue;
        if (fgets(name, sizeof name, f) && strcasestr(name, "goodix-ts")) {
            if (snprintf(out, n, "/dev/input/%s", e->d_name) > 0) found = out;
        }
        fclose(f);
    }
    closedir(d);
    return found;
}

int hal_init(const config_t *cfg) {
    (void)cfg;
    lv_tick_set_cb(tick);
    if (access("/dev/fb0", R_OK | W_OK) != 0) { LOGE("cannot open /dev/fb0"); return -1; }
    lv_display_t *d = lv_linux_fbdev_create();
    if (!d || lv_linux_fbdev_set_file(d, "/dev/fb0") != LV_RESULT_OK) { LOGE("framebuffer not usable"); return -1; }
    if (lv_display_get_horizontal_resolution(d) <= 0) { LOGE("framebuffer not usable"); return -1; }
    lv_display_set_rotation(d, LV_DISPLAY_ROTATION_90);
    char buf[64];
    const char *touch = find_touch(buf, sizeof buf);
    if (!touch) { LOGE("no goodix-ts touch device"); return -1; }
    if (!lv_evdev_create(LV_INDEV_TYPE_POINTER, touch)) { LOGE("cannot open %s", touch); return -1; }
    LOGI("display %dx%d (rotated), touch %s", (int)lv_display_get_horizontal_resolution(d),
         (int)lv_display_get_vertical_resolution(d), touch);
    find_backlight();
    if (bl_max > 0) LOGI("backlight %s (max %d)", bl_dir, bl_max);
    else LOGW("no backlight in /sys/class/backlight: screen sleep only draws black");
    hal_blank(false);   /* a crash or restart while asleep leaves the backlight off */
    return 0;
}

void hal_blank(bool off) {
    if (bl_max <= 0) return;
    char p[320];
    snprintf(p, sizeof p, "%s/brightness", bl_dir);
    FILE *f = fopen(p, "w");
    if (!f || fprintf(f, "%d\n", off ? 0 : bl_max) < 0) LOGW("cannot write %s", p);
    if (f) fclose(f);
}
