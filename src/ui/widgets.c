#include "widgets.h"
#include "app/link.h"
#include "strings.h"
#include "theme.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- modal base ---- */
/* The backdrop starts below the 40 px top bar so the Stop button stays reachable. */
lv_obj_t *ui_modal_backdrop(void) {
    lv_obj_t *bg = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(bg);
    lv_obj_set_pos(bg, 0, 40);
    lv_obj_set_size(bg, 800, 440);
    lv_obj_set_style_bg_color(bg, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(bg, LV_OPA_60, 0);
    lv_obj_set_clickable(bg, true);            /* block touches behind */
    return bg;
}
static lv_obj_t *modal_create(int w, int h) {
    lv_obj_t *box = ui_card(ui_modal_backdrop());
    lv_obj_set_size(box, w, h);
    lv_obj_center(box);
    return box;
}
static void modal_close(lv_obj_t *inside) { lv_obj_delete_async(lv_obj_get_parent(inside)); }
/* free the modal's state when its backdrop is deleted, not in a click handler */
static void free_on_delete(lv_event_t *e) { free(lv_event_get_user_data(e)); }
static void modal_own(lv_obj_t *box, void *state) {
    lv_obj_add_event_cb(lv_obj_get_parent(box), free_on_delete, LV_EVENT_DELETE, state);
}

/* ---- keypad ---- */
typedef struct { double min, max; int decimals; ui_value_cb done; void *ud; lv_obj_t *value, *err, *box; bool closing, edited; char text[16]; } keypad_t;
static const char *kp_map[] = { "1", "2", "3", "\n", "4", "5", "6", "\n", "7", "8", "9", "\n",
                                ".", "0", LV_SYMBOL_BACKSPACE, "\n", STR_CANCEL, STR_OK, "" };

static void kp_event(lv_event_t *e) {
    lv_obj_t *m = lv_event_get_target(e);
    keypad_t *k = lv_event_get_user_data(e);
    const char *t = lv_buttonmatrix_get_button_text(m, lv_buttonmatrix_get_selected_button(m));
    if (!t || k->closing) return;
    size_t n = strlen(k->text);
    if (!strcmp(t, STR_CANCEL)) { k->closing = true; modal_close(k->box); return; }
    if (!strcmp(t, STR_OK)) {
        double v = atof(k->text);
        if (!n || v < k->min || v > k->max) {
            lv_label_set_text_fmt(k->err, STR_OUT_OF_RANGE, k->min, k->max);
            return;
        }
        ui_value_cb done = k->done; void *ud = k->ud;
        k->closing = true;
        modal_close(k->box);
        done(v, ud);
        return;
    }
    if (!k->edited) { k->edited = true; k->text[0] = 0; n = 0; }   /* the first key replaces the prefill */
    if (!strcmp(t, LV_SYMBOL_BACKSPACE)) { if (n) k->text[n - 1] = 0; }
    else if (n + 1 < sizeof k->text && !(t[0] == '.' && (k->decimals == 0 || strchr(k->text, '.')))) strcat(k->text, t);
    lv_label_set_text(k->value, k->text);
    lv_label_set_text(k->err, "");
}

void ui_keypad(const char *title, double initial, double min, double max, int decimals, ui_value_cb done, void *ud) {
    keypad_t *k = calloc(1, sizeof *k);
    k->min = min; k->max = max; k->decimals = decimals; k->done = done; k->ud = ud;
    snprintf(k->text, sizeof k->text, "%.*f", decimals, initial);
    k->box = modal_create(420, 430);
    modal_own(k->box, k);
    /* title and value share a row so the 5 key rows stay >= 60 px in a box below the top bar */
    lv_obj_t *head = ui_row(k->box);
    lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
    lv_obj_t *tl = ui_label(head, title, font_m, C_MUTED());
    lv_label_set_long_mode(tl, LV_LABEL_LONG_DOT);
    lv_obj_set_flex_grow(tl, 1);
    k->value = ui_label(head, k->text, font_l, C_TEXT());
    k->err = ui_label(k->box, "", font_s, C_ERR());
    lv_obj_t *m = lv_buttonmatrix_create(k->box);
    lv_buttonmatrix_set_map(m, kp_map);
    lv_obj_set_size(m, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_grow(m, 1);
    lv_obj_set_style_pad_all(m, 0, 0);
    lv_obj_set_style_pad_gap(m, 8, 0);
    lv_obj_set_style_border_width(m, 0, 0);
    lv_obj_set_style_bg_opa(m, LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(m, kp_event, LV_EVENT_VALUE_CHANGED, k);
}

/* ---- confirm ---- */
typedef struct { ui_void_cb ok; void *ud; lv_obj_t *box; bool closing; } confirm_t;
static void confirm_ok(lv_event_t *e) {
    confirm_t *c = lv_event_get_user_data(e);
    if (c->closing) return;
    ui_void_cb ok = c->ok; void *ud = c->ud;
    c->closing = true;
    modal_close(c->box);
    ok(ud);
}
static void confirm_cancel(lv_event_t *e) { confirm_t *c = lv_event_get_user_data(e); if (c->closing) return; c->closing = true; modal_close(c->box); }

void ui_confirm(const char *text, const char *ok_label, ui_void_cb ok, void *ud) {
    confirm_t *c = calloc(1, sizeof *c);
    c->ok = ok; c->ud = ud;
    c->box = modal_create(520, 240);
    modal_own(c->box, c);
    lv_obj_t *l = ui_label(c->box, text, font_m, C_TEXT());
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(l, LV_PCT(100));
    lv_obj_set_flex_grow(l, 1);
    lv_obj_t *r = ui_row(c->box);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ui_btn(r, STR_CANCEL, confirm_cancel, c);
    lv_obj_t *b = ui_btn(r, ok_label, confirm_ok, c);
    lv_obj_set_style_bg_color(b, C_ERR(), 0);
}

/* ---- error banner ---- */
static lv_obj_t *banner;
static lv_timer_t *banner_timer;
static void banner_hide(lv_timer_t *t) { (void)t; if (banner) lv_obj_set_hidden(banner, true); }
static void banner_click(lv_event_t *e) { (void)e; banner_hide(NULL); }

void ui_error(const char *msg) {
    if (!banner) {
        banner = lv_label_create(lv_layer_top());
        lv_obj_set_width(banner, 700);
        lv_obj_align(banner, LV_ALIGN_TOP_MID, 45, 44);
        lv_obj_set_style_bg_color(banner, C_ERR(), 0);
        lv_obj_set_style_bg_opa(banner, LV_OPA_COVER, 0);
        lv_obj_set_style_text_color(banner, lv_color_white(), 0);
        lv_obj_set_style_pad_all(banner, 12, 0);
        lv_obj_set_style_radius(banner, 8, 0);
        lv_label_set_long_mode(banner, LV_LABEL_LONG_WRAP);
        lv_obj_set_clickable(banner, true);
        lv_obj_add_event_cb(banner, banner_click, LV_EVENT_CLICKED, NULL);
        banner_timer = lv_timer_create(banner_hide, 8000, NULL);
    }
    lv_label_set_text(banner, msg);
    lv_obj_set_hidden(banner, false);
    lv_obj_move_foreground(banner);
    lv_timer_reset(banner_timer);
}

/* ---- Klipper action:prompt dialog ---- */
static lv_obj_t *prompt_box;
static void free_user_data(lv_event_t *e) { lv_free(lv_event_get_user_data(e)); }
static void prompt_btn(lv_event_t *e) {
    const char *g = lv_event_get_user_data(e);
    link_gcode("%s", g);
}
/* Close locally and tell Klipper, like Mainsail does; never leaves the screen locked. */
static void prompt_close(lv_event_t *e) {
    (void)e;
    if (!prompt_box) return;
    modal_close(prompt_box);
    prompt_box = NULL;
    if (link_printer()->kl_connected) link_gcode("RESPOND TYPE=command MSG=action:prompt_end");
}

void ui_prompt(const prompt_t *p, int event) {
    if (prompt_box) { modal_close(prompt_box); prompt_box = NULL; }
    if (event != PROMPT_SHOW) return;
    prompt_box = modal_create(600, 400);
    lv_obj_t *head = ui_row(prompt_box);
    lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
    lv_obj_t *title = ui_label(head, p->title, font_l, C_TEXT());
    lv_label_set_long_mode(title, LV_LABEL_LONG_WRAP);
    lv_obj_set_flex_grow(title, 1);
    lv_obj_set_style_bg_color(ui_btn(head, LV_SYMBOL_CLOSE, prompt_close, NULL), C_PANEL2(), 0);
    for (int i = 0; i < p->n_text; i++) {
        lv_obj_t *l = ui_label(prompt_box, p->text[i], font_m, C_MUTED());
        lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(l, LV_PCT(100));
    }
    lv_obj_t *spacer = lv_obj_create(prompt_box);
    lv_obj_remove_style_all(spacer);
    lv_obj_set_flex_grow(spacer, 1);
    lv_obj_t *body = ui_row(prompt_box), *foot = ui_row(prompt_box);
    lv_obj_set_flex_align(foot, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    for (int i = 0; i < p->n_btn; i++) {
        /* the prompt struct lives in link.c and changes on the next prompt, so copy the gcode */
        lv_obj_t *b = ui_btn(p->btn[i].footer ? foot : body, p->btn[i].label, NULL, NULL);
        char *g = lv_strdup(p->btn[i].gcode);
        lv_obj_add_event_cb(b, prompt_btn, LV_EVENT_CLICKED, g);
        lv_obj_add_event_cb(b, free_user_data, LV_EVENT_DELETE, g);
        if (!strcmp(p->btn[i].style, "warning")) lv_obj_set_style_bg_color(b, C_WARN(), 0);
        else if (!strcmp(p->btn[i].style, "error")) lv_obj_set_style_bg_color(b, C_ERR(), 0);
    }
}
