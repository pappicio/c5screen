#include "hal.h"
#include "app/link.h"
#include "lvgl.h"

static lv_obj_t *overlay;

static void wake(lv_event_t *e) {
    (void)e;
    hal_blank(false);
    lv_obj_delete_async(overlay);
    overlay = NULL;
}

void sleep_init(void) {}

void sleep_tick(void) {
    int s = link_config()->sleep_sec;
    if (overlay || s <= 0) return;
    if (lv_display_get_inactive_time(NULL) < (uint32_t)s * 1000u) return;
    overlay = lv_obj_create(lv_layer_sys());
    lv_obj_remove_style_all(overlay);
    lv_obj_set_size(overlay, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(overlay, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_COVER, 0);
    lv_obj_set_clickable(overlay, true);
    lv_obj_add_event_cb(overlay, wake, LV_EVENT_PRESSED, NULL);   /* wake on touch-down */
    hal_blank(true);
}
