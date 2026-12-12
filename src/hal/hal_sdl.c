/* hal_sdl.c: Mac window at 800x480 with mouse as touch. */
#include "hal.h"
#include "lvgl.h"
#include <SDL.h>

static uint32_t tick(void) { return SDL_GetTicks(); }

int hal_init(const config_t *cfg) {
    (void)cfg;
    lv_tick_set_cb(tick);
    lv_display_t *d = lv_sdl_window_create(800, 480);
    if (!d) return -1;
    lv_display_set_color_format(d, LV_COLOR_FORMAT_XRGB8888);   /* 9.6: depth is per display */
    lv_sdl_mouse_create();
    return 0;
}

void hal_blank(bool off) { (void)off; /* sleep.c draws a black overlay; nothing else on the Mac */ }
