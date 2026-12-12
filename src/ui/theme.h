#ifndef THEME_H
#define THEME_H
#include "lvgl.h"
#include <stddef.h>
lv_color_t C_BG(void); lv_color_t C_PANEL(void); lv_color_t C_PANEL2(void); lv_color_t C_ACCENT(void);
lv_color_t C_TEXT(void); lv_color_t C_MUTED(void); lv_color_t C_WARN(void); lv_color_t C_ERR(void);
extern const lv_font_t *font_s, *font_m, *font_l;
void theme_init(lv_display_t *d);
lv_obj_t *ui_btn(lv_obj_t *parent, const char *text, lv_event_cb_t cb, void *ud);
lv_obj_t *ui_label(lv_obj_t *parent, const char *text, const lv_font_t *f, lv_color_t c);
lv_obj_t *ui_card(lv_obj_t *parent);
lv_obj_t *ui_row(lv_obj_t *parent);
lv_obj_t *ui_segmented(lv_obj_t *parent, const char *const *labels, int n, lv_event_cb_t cb);
void fmt_duration(char *out, size_t n, double seconds);
#endif
