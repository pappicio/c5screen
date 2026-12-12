#ifndef WIDGETS_H
#define WIDGETS_H
#include "lvgl.h"
#include "state/prompt.h"
typedef void (*ui_value_cb)(double v, void *ud);
typedef void (*ui_void_cb)(void *ud);
void ui_keypad(const char *title, double initial, double min, double max, int decimals, ui_value_cb done, void *ud);
void ui_confirm(const char *text, const char *ok_label, ui_void_cb ok, void *ud);
void ui_error(const char *msg);
void ui_prompt(const prompt_t *p, int event);
lv_obj_t *ui_modal_backdrop(void);   /* dimmed, touch-blocking layer below the top bar */
#endif
