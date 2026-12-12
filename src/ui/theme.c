#include "theme.h"
#include <stdio.h>

lv_color_t C_BG(void) { return lv_color_hex(0x14161a); }
lv_color_t C_PANEL(void) { return lv_color_hex(0x22262c); }
lv_color_t C_PANEL2(void) { return lv_color_hex(0x2e333b); }
lv_color_t C_ACCENT(void) { return lv_color_hex(0x2fa38f); }
lv_color_t C_TEXT(void) { return lv_color_hex(0xe9eaec); }
lv_color_t C_MUTED(void) { return lv_color_hex(0x9aa1a9); }
lv_color_t C_WARN(void) { return lv_color_hex(0xe3a33b); }
lv_color_t C_ERR(void) { return lv_color_hex(0xd9534f); }
const lv_font_t *font_s = &lv_font_montserrat_16, *font_m = &lv_font_montserrat_20, *font_l = &lv_font_montserrat_28;

void theme_init(lv_display_t *d) {
    lv_theme_t *t = lv_theme_default_init(d, C_ACCENT(), C_ERR(), true, font_m);
    lv_display_set_theme(d, t);
    lv_obj_set_style_bg_color(lv_screen_active(), C_BG(), 0);
}

lv_obj_t *ui_btn(lv_obj_t *parent, const char *text, lv_event_cb_t cb, void *ud) {
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_style_min_height(b, 60, 0);
    lv_obj_set_style_min_width(b, 90, 0);
    lv_obj_set_style_radius(b, 10, 0);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, ud);
    return b;
}

lv_obj_t *ui_label(lv_obj_t *parent, const char *text, const lv_font_t *f, lv_color_t c) {
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, c, 0);
    return l;
}

lv_obj_t *ui_card(lv_obj_t *parent) {
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_set_style_bg_color(c, C_PANEL(), 0);
    lv_obj_set_style_border_width(c, 0, 0);
    lv_obj_set_style_radius(c, 12, 0);
    lv_obj_set_style_pad_all(c, 12, 0);
    lv_obj_set_style_pad_gap(c, 8, 0);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(c, false);
    return c;
}

lv_obj_t *ui_row(lv_obj_t *parent) {
    lv_obj_t *r = lv_obj_create(parent);
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_gap(r, 8, 0);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return r;
}

lv_obj_t *ui_segmented(lv_obj_t *parent, const char *const *labels, int n, lv_event_cb_t cb) {
    static const char *maps[8][9];             /* up to 8 controls, 8 labels each */
    static int used;
    const char **map = maps[used++ % 8];
    for (int i = 0; i < n && i < 8; i++) map[i] = labels[i];
    map[n < 8 ? n : 8] = "";
    lv_obj_t *m = lv_buttonmatrix_create(parent);
    lv_buttonmatrix_set_map(m, map);
    /* act on release, when the button also gets checked (9.6 fires VALUE_CHANGED on press otherwise) */
    lv_buttonmatrix_set_button_ctrl_all(m, LV_BUTTONMATRIX_CTRL_CHECKABLE | LV_BUTTONMATRIX_CTRL_CLICK_TRIG);
    lv_buttonmatrix_set_one_checked(m, true);
    lv_buttonmatrix_set_button_ctrl(m, 0, LV_BUTTONMATRIX_CTRL_CHECKED);
    lv_obj_set_size(m, LV_PCT(100), 64);
    lv_obj_set_style_pad_all(m, 0, 0);
    lv_obj_set_style_pad_column(m, 8, 0);
    lv_obj_set_style_bg_opa(m, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(m, 0, 0);
    if (cb) lv_obj_add_event_cb(m, cb, LV_EVENT_VALUE_CHANGED, NULL);
    return m;
}

void fmt_duration(char *out, size_t n, double s) {
    if (s < 0) { snprintf(out, n, "--"); return; }
    int m = (int)(s / 60 + 0.5), h = m / 60;
    if (h) snprintf(out, n, "%dh %02dm", h, m % 60);
    else snprintf(out, n, "%dm", m);
}
