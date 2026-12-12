#include "host_debug.h"
#include "lvgl.h"
#include "src/widgets/buttonmatrix/lv_buttonmatrix_private.h"   /* host-only: button areas */
#include "src/core/lv_obj_class_private.h"
#include "state/prompt.h"
#include "ui/shell.h"
#include "ui/widgets.h"
#include <string.h>
#include <stdbool.h>
#include <stdint.h>
#include "util/log.h"
#include <stdio.h>
#include <stdlib.h>

static void demo_done(double v, void *ud) { (void)ud; LOGI("demo value %g", v); }
static void demo_ok(void *ud) { (void)ud; }

/* C5SCREEN_DEMO=keypad|confirm|error|prompt: open a shared widget with sample content */
static void demo(const char *w) {
    if (!strcmp(w, "keypad")) ui_keypad("Set T1 temperature", 215, 0, 300, 0, demo_done, NULL);
    else if (!strcmp(w, "confirm")) ui_confirm("Emergency stop? Heaters and motors turn off immediately.", "Stop", demo_ok, NULL);
    else if (!strcmp(w, "error")) ui_error("Sample error message from Klipper");
    else if (!strcmp(w, "prompt")) {
        static prompt_t p;
        static const char *lines[] = {
            "// action:prompt_begin Filament loaded?",
            "// action:prompt_text Check that the filament comes out of the nozzle cleanly.",
            "// action:prompt_button No, purge again|RESPOND MSG=again|warning",
            "// action:prompt_footer_button Yes|RESPOND MSG=done|primary",
            "// action:prompt_show" };
        int ev = PROMPT_NONE;
        for (unsigned i = 0; i < sizeof lines / sizeof *lines; i++) ev = prompt_feed(&p, lines[i]);
        ui_prompt(&p, ev);
    }
}


/* C5SCREEN_CLICKS="ms:x,y;ms:x,y;...": inject taps at elapsed times (display coordinates). */
#define MAX_CLICKS 32
static struct { uint32_t ms; int x, y; bool done; } clicks[MAX_CLICKS];
static int n_clicks;
static uint32_t click_start;

static void clicks_parse(void) {
    const char *s = getenv("C5SCREEN_CLICKS");
    while (s && *s && n_clicks < MAX_CLICKS) {
        unsigned ms; int x, y, used = 0;
        if (sscanf(s, "%u:%d,%d%n", &ms, &x, &y, &used) < 3) break;
        clicks[n_clicks].ms = ms; clicks[n_clicks].x = x; clicks[n_clicks].y = y; n_clicks++;
        s += used;
        if (*s == ';') s++;
    }
}

static void click_at(int x, int y) {
    lv_point_t pt = { x, y };
    lv_obj_t *o = lv_indev_search_obj(lv_layer_top(), &pt);
    if (!o) { pt.x = x; pt.y = y; o = lv_indev_search_obj(lv_screen_active(), &pt); }
    lv_obj_t *hit = o;
    while (o && !lv_obj_is_clickable(o)) o = lv_obj_get_parent(o);
    if (!o) { LOGI("click %d,%d: nothing clickable (hit %s)", x, y, hit ? lv_obj_get_class(hit)->name : "none"); return; }
    if (lv_obj_check_type(o, &lv_buttonmatrix_class)) {
        lv_buttonmatrix_t *bm = (lv_buttonmatrix_t *)o;
        lv_area_t a;
        lv_obj_get_coords(o, &a);
        for (uint32_t i = 0; i < bm->btn_cnt; i++) {
            const lv_area_t *b = &bm->button_areas[i];
            if (x >= a.x1 + b->x1 && x <= a.x1 + b->x2 && y >= a.y1 + b->y1 && y <= a.y1 + b->y2) {
                lv_buttonmatrix_set_selected_button(o, i);
                break;
            }
        }
    }
    LOGI("click %d,%d -> %s", x, y, lv_obj_get_class(o)->name);
    lv_obj_send_event(o, LV_EVENT_PRESSED, NULL);
    lv_obj_send_event(o, LV_EVENT_RELEASED, NULL);
    lv_obj_send_event(o, LV_EVENT_CLICKED, NULL);
}

static void clicks_tick(void) {
    if (!n_clicks) return;
    if (!click_start) click_start = lv_tick_get();
    uint32_t el = lv_tick_elaps(click_start);
    for (int i = 0; i < n_clicks; i++)
        if (!clicks[i].done && el >= clicks[i].ms) { clicks[i].done = true; click_at(clicks[i].x, clicks[i].y); break; }
}

void host_debug_init(void) {
    clicks_parse();
    const char *t = getenv("C5SCREEN_TAB");
    if (t) shell_select(atoi(t));
    const char *d = getenv("C5SCREEN_DEMO");
    if (d) demo(d);
}

static int write_ppm(const char *path, lv_draw_buf_t *base, lv_draw_buf_t *top) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    int w = (int)base->header.w, h = (int)base->header.h;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int y = 0; y < h; y++) {
        const uint8_t *b = (const uint8_t *)base->data + (size_t)y * base->header.stride;
        const uint8_t *t = top ? (const uint8_t *)top->data + (size_t)y * top->header.stride : NULL;
        for (int x = 0; x < w; x++) {                     /* little-endian ARGB8888: B G R A */
            int r = b[x * 4 + 2], g = b[x * 4 + 1], bl = b[x * 4];
            if (t) {
                int a = t[x * 4 + 3];
                r = (t[x * 4 + 2] * a + r * (255 - a)) / 255;
                g = (t[x * 4 + 1] * a + g * (255 - a)) / 255;
                bl = (t[x * 4] * a + bl * (255 - a)) / 255;
            }
            fputc(r, f); fputc(g, f); fputc(bl, f);
        }
    }
    fclose(f);
    return 0;
}

int host_debug_tick(void) {
    static uint32_t start;
    clicks_tick();
    const char *path = getenv("C5SCREEN_SHOT");
    if (!path) return 0;
    if (!start) start = lv_tick_get();
    const char *ms = getenv("C5SCREEN_SHOT_MS");
    if (lv_tick_elaps(start) < (uint32_t)(ms ? atoi(ms) : 3000)) return 0;
    lv_draw_buf_t *base = lv_snapshot_take(lv_screen_active(), LV_COLOR_FORMAT_ARGB8888);
    lv_draw_buf_t *top = lv_snapshot_take(lv_layer_top(), LV_COLOR_FORMAT_ARGB8888);
    if (!base) { LOGE("snapshot failed"); return 1; }
    if (write_ppm(path, base, top) == 0) LOGI("screenshot written to %s", path);
    else LOGE("cannot write %s", path);
    lv_draw_buf_destroy(base);
    if (top) lv_draw_buf_destroy(top);
    return 1;
}
