#include "app/link.h"
#include "bridge.h"
#include "strings.h"
#include "tabs.h"
#include "theme.h"
#include "widgets.h"
#include <stdio.h>
#include <string.h>

static lv_obj_t *card[PR_MAX_CHAMBERS], *head[PR_MAX_CHAMBERS], *body[PR_MAX_CHAMBERS];
static lv_obj_t *auto_btn[PR_MAX_CHAMBERS], *fan_sw[PR_MAX_CHAMBERS], *keep_sw[PR_MAX_CHAMBERS], *none_lbl;
static int pending_ch;
static double pending_temp, pending_auto_start;

static const char *ch_name(int i) { return link_printer()->chambers[i].name; }

static void got_hours(double h, void *ud) { (void)ud; link_gcode("C5_DRYER_START CHAMBER=%s TEMP=%.0f HOURS=%.0f", ch_name(pending_ch), pending_temp, h); }
static void got_temp(double t, void *ud) { (void)ud; pending_temp = t; ui_keypad(STR_DRY_HOURS, 8, 1, 48, 0, got_hours, NULL); }
static void start_click(lv_event_t *e) { pending_ch = (int)(intptr_t)lv_event_get_user_data(e); ui_keypad(STR_DRY_TEMP, 50, 45, 85, 0, got_temp, NULL); }
static void stop_click(lv_event_t *e) { link_gcode("C5_DRYER_STOP CHAMBER=%s", ch_name((int)(intptr_t)lv_event_get_user_data(e))); }
static void keep_changed(lv_event_t *e) {
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    link_gcode("C5_DRYER_DEHUMIDIFY CHAMBER=%s ENABLE=%d", ch_name(i), lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
}
static void fan_changed(lv_event_t *e) {
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    link_gcode("C5_DRYER_FAN CHAMBER=%s ENABLE=%d", ch_name(i), lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED));
}
static void got_auto_stop(double v, void *ud) { (void)ud; link_gcode("C5_DRYER_AUTO CHAMBER=%s START=%.0f STOP=%.0f", ch_name(pending_ch), pending_auto_start, v); }
static void got_auto_start(double v, void *ud) {
    (void)ud;
    pending_auto_start = v;
    if (v == 0) { link_gcode("C5_DRYER_AUTO CHAMBER=%s START=0 STOP=0", ch_name(pending_ch)); return; }
    ui_keypad(STR_AUTO_STOP, v > 10 ? v - 10 : 1, 1, v - 1, 0, got_auto_stop, NULL);
}
static void auto_click(lv_event_t *e) {
    pending_ch = (int)(intptr_t)lv_event_get_user_data(e);
    ui_keypad(STR_AUTO_START, link_printer()->chambers[pending_ch].auto_start, 0, 90, 0, got_auto_start, NULL);
}

static void update(lv_observer_t *o, lv_subject_t *s) {
    (void)o; (void)s;
    const printer_t *p = link_printer();
    bool show = p->dryer_present && p->dryer_connected;
    lv_obj_set_hidden(none_lbl, show);
    for (int i = 0; i < PR_MAX_CHAMBERS; i++) {
        bool on = show && i < p->n_chambers;
        lv_obj_set_hidden(card[i], !on);
        if (!on) continue;
        const pr_chamber_t *c = &p->chambers[i];
        lv_label_set_text_fmt(head[i], STR_CHAMBER_N, c->name);
        char st[48];
        if (c->drying) snprintf(st, sizeof st, STR_DRY_ON, c->remaining_min);
        else if (c->state == 0) snprintf(st, sizeof st, "%s", STR_DRY_IDLE);
        else snprintf(st, sizeof st, STR_DRY_STATE, c->state);
        lv_label_set_text_fmt(body[i], STR_DRY_READING, c->temp, c->humidity, st);
        lv_obj_set_hidden(auto_btn[i], !c->has_auto);
        if (c->has_auto) {
            if (c->auto_start) lv_label_set_text_fmt(lv_obj_get_child(auto_btn[i], 0), STR_AUTO, c->auto_start, c->auto_stop);
            else lv_label_set_text(lv_obj_get_child(auto_btn[i], 0), STR_AUTO_OFF);
        }
        lv_obj_set_hidden(lv_obj_get_parent(fan_sw[i]), !c->has_fan);
        lv_obj_set_checked(fan_sw[i], c->fan);
        lv_obj_set_checked(keep_sw[i], c->mode != 0);
    }
}

static lv_obj_t *labeled_switch(lv_obj_t *parent, const char *text, lv_event_cb_t cb, int i) {
    lv_obj_t *r = ui_row(parent);
    ui_label(r, text, font_m, C_TEXT());
    lv_obj_t *sw = lv_switch_create(r);
    lv_obj_set_size(sw, 80, 40);
    lv_obj_set_ext_click_area(sw, 10);                  /* 60 px touch target */
    lv_obj_add_event_cb(sw, cb, LV_EVENT_VALUE_CHANGED, (void *)(intptr_t)i);
    return sw;
}

void dryer_create(lv_obj_t *parent) {
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_gap(parent, 10, 0);
    none_lbl = ui_label(parent, STR_NO_DRYER, font_m, C_MUTED());
    for (int i = 0; i < PR_MAX_CHAMBERS; i++) {
        card[i] = ui_card(parent);
        lv_obj_set_size(card[i], 340, LV_PCT(100));
        head[i] = ui_label(card[i], "", font_l, C_TEXT());
        body[i] = ui_label(card[i], "", font_m, C_MUTED());
        lv_obj_t *r = ui_row(card[i]);
        ui_btn(r, LV_SYMBOL_PLAY " " STR_DRY_START, start_click, (void *)(intptr_t)i);
        ui_btn(r, LV_SYMBOL_STOP " " STR_DRY_STOP, stop_click, (void *)(intptr_t)i);
        keep_sw[i] = labeled_switch(card[i], STR_KEEP_DRY, keep_changed, i);
        auto_btn[i] = ui_btn(card[i], "", auto_click, (void *)(intptr_t)i);
        fan_sw[i] = labeled_switch(card[i], STR_DRY_FAN, fan_changed, i);
    }
    lv_subject_add_observer_obj(&pr_subj[PRB_DRYER], update, parent, NULL);
    lv_subject_add_observer_obj(&pr_subj[PRB_KLIPPY], update, parent, NULL);
}
