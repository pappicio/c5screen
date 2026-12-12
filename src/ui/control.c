#include "app/link.h"
#include "bridge.h"
#include "strings.h"
#include "tabs.h"
#include "theme.h"
#include "widgets.h"
#include <stdio.h>
#include <string.h>

static lv_obj_t *sect[3], *pos_lbl, *heat_lbl[PR_MAX_TOOLS + 2], *fan_slider[PR_MAX_FANS + 1];
static const double STEPS[] = { 0.1, 1, 10, 50 };
static int step_idx = 1;

static void seg_changed(lv_event_t *e) {
    uint32_t i = lv_buttonmatrix_get_selected_button(lv_event_get_target(e));
    if (i == LV_BUTTONMATRIX_BUTTON_NONE) return;
    for (uint32_t k = 0; k < 3; k++) lv_obj_set_hidden(sect[k], k != i);
}
static void step_changed(lv_event_t *e) {
    uint32_t i = lv_buttonmatrix_get_selected_button(lv_event_get_target(e));
    if (i < sizeof STEPS / sizeof STEPS[0]) step_idx = (int)i;   /* also rejects LV_BUTTONMATRIX_BUTTON_NONE */
}

typedef struct { char axis; int dir; } jog_t;
static const jog_t JOGS[] = { { 'X', -1 }, { 'X', 1 }, { 'Y', -1 }, { 'Y', 1 }, { 'Z', -1 }, { 'Z', 1 } };
static void jog(lv_event_t *e) {
    const jog_t *j = lv_event_get_user_data(e);
    const printer_t *p = link_printer();
    char lower = (char)(j->axis - 'A' + 'a');
    if (!strchr(p->homed_axes, lower)) { char m[32]; snprintf(m, sizeof m, STR_HOME_FIRST, j->axis); ui_error(m); return; }
    link_gcode("G91\nG1 %c%.2f F%d\nG90", j->axis, j->dir * STEPS[step_idx], j->axis == 'Z' ? 600 : 6000);
}
static void home_axis(lv_event_t *e) { link_gcode("G28%s", (const char *)lv_event_get_user_data(e)); }
static void motors_off(lv_event_t *e) { (void)e; link_gcode("M84"); }

static void pos_update(lv_observer_t *o, lv_subject_t *s) {
    (void)o; (void)s;
    const printer_t *p = link_printer();
    lv_label_set_text_fmt(pos_lbl, STR_POS, p->pos[0], p->pos[1], p->pos[2]);
}

/* temperatures: same index scheme as Home: 0..3 tools, 4 bed, 5 chamber */
static const char *heater_name(int i) { return i < PR_MAX_TOOLS ? printer_tool_heater(i) : i == PR_MAX_TOOLS ? "heater_bed" : "chamber_heater"; }
static const pr_heater_t *heater(int i) { const printer_t *p = link_printer(); return i < PR_MAX_TOOLS ? &p->tool[i] : i == PR_MAX_TOOLS ? &p->bed : &p->chamber; }
static void set_temp(double v, void *ud) { link_gcode("SET_HEATER_TEMPERATURE HEATER=%s TARGET=%.0f", heater_name((int)(intptr_t)ud), v); }
static void heat_click(lv_event_t *e) {
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    ui_keypad(heater_name(i), heater(i)->target, 0, i < PR_MAX_TOOLS ? 300 : i == PR_MAX_TOOLS ? 120 : 70, 0, set_temp, (void *)(intptr_t)i);
}
typedef struct { const char *name; int tool, bed, chamber; } preset_t;
static const preset_t PRESETS[] = { { STR_PRESET_PLA, 210, 60, 0 }, { STR_PRESET_PETG, 240, 80, 0 }, { STR_PRESET_ABS, 250, 100, 50 }, { STR_OFF, 0, 0, 0 } };
static void preset_click(lv_event_t *e) {
    const preset_t *p = lv_event_get_user_data(e);
    const printer_t *pr = link_printer();
    int t = pr->active_tool >= 0 ? pr->active_tool : 0;
    link_gcode("SET_HEATER_TEMPERATURE HEATER=%s TARGET=%d\nSET_HEATER_TEMPERATURE HEATER=heater_bed TARGET=%d",
               printer_tool_heater(t), p->tool, p->bed);
    if (pr->chamber.present) link_gcode("SET_HEATER_TEMPERATURE HEATER=chamber_heater TARGET=%d", p->chamber);
}
static void temps_update(lv_observer_t *o, lv_subject_t *s) {
    (void)o; (void)s;
    for (int i = 0; i < PR_MAX_TOOLS + 2; i++) {
        const pr_heater_t *h = heater(i);
        lv_obj_set_hidden(lv_obj_get_parent(heat_lbl[i]), !h->present);
        lv_label_set_text_fmt(heat_lbl[i], "%s  %.1f° / %.0f°  (%.0f%%)", heater_name(i), h->temp, h->target, h->power * 100);
    }
}

/* fans: slot 0 = part fan (M106), 1.. = fan_generic */
static void fan_release(lv_event_t *e) {
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    int v = lv_slider_get_value(lv_event_get_target(e));
    if (i == 0) link_gcode("M106 S%d", v * 255 / 100);
    else link_gcode("SET_FAN_SPEED FAN=%s SPEED=%.2f", link_printer()->fans[i - 1].name, v / 100.0);
}
static void fans_update(lv_observer_t *o, lv_subject_t *s) {
    (void)o; (void)s;
    const printer_t *p = link_printer();
    for (int i = 0; i <= PR_MAX_FANS; i++) {
        lv_obj_t *row = lv_obj_get_parent(fan_slider[i]);
        bool present = i == 0 ? p->part_fan_present : i - 1 < p->n_fans;
        lv_obj_set_hidden(row, !present);
        if (!present) continue;
        lv_label_set_text(lv_obj_get_child(row, 0), i == 0 ? STR_PART_FAN_NAME : p->fans[i - 1].name);
        if (!lv_obj_has_state(fan_slider[i], LV_STATE_PRESSED))
            lv_slider_set_value(fan_slider[i], (int)((i == 0 ? p->part_fan : p->fans[i - 1].speed) * 100 + 0.5), LV_ANIM_OFF);
    }
}

static lv_obj_t *section(lv_obj_t *parent) {
    lv_obj_t *s = lv_obj_create(parent);
    lv_obj_remove_style_all(s);
    lv_obj_set_width(s, LV_PCT(100));
    lv_obj_set_flex_grow(s, 1);
    lv_obj_set_flex_flow(s, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_gap(s, 8, 0);
    return s;
}

void control_create(lv_obj_t *parent) {
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    static const char *const segs[] = { STR_MOVE, STR_TEMPS, STR_FANS };
    ui_segmented(parent, segs, 3, seg_changed);

    sect[0] = section(parent);
    static const char *const steps[] = { STR_STEP_01, STR_STEP_1, STR_STEP_10, STR_STEP_50 };
    lv_obj_t *sm = ui_segmented(sect[0], steps, 4, step_changed);
    lv_buttonmatrix_clear_button_ctrl(sm, 0, LV_BUTTONMATRIX_CTRL_CHECKED);
    lv_buttonmatrix_set_button_ctrl(sm, 1, LV_BUTTONMATRIX_CTRL_CHECKED);
    static const char *const jl[] = { STR_JOG_XM, STR_JOG_XP, STR_JOG_YM, STR_JOG_YP, STR_JOG_ZM, STR_JOG_ZP };
    lv_obj_t *r = ui_row(sect[0]);
    for (int i = 0; i < 6; i++) ui_btn(r, jl[i], jog, (void *)&JOGS[i]);
    r = ui_row(sect[0]);
    ui_btn(r, LV_SYMBOL_HOME " " STR_HOME_ALL, home_axis, "");
    ui_btn(r, LV_SYMBOL_HOME " " STR_AXIS_X, home_axis, " X");
    ui_btn(r, LV_SYMBOL_HOME " " STR_AXIS_Y, home_axis, " Y");
    ui_btn(r, LV_SYMBOL_HOME " " STR_AXIS_Z, home_axis, " Z");
    ui_btn(r, STR_MOTORS_OFF, motors_off, NULL);
    pos_lbl = ui_label(sect[0], "", font_m, C_MUTED());

    sect[1] = section(parent);
    lv_obj_set_scrollable(sect[1], true);
    r = ui_row(sect[1]);
    for (size_t i = 0; i < sizeof PRESETS / sizeof PRESETS[0]; i++) ui_btn(r, PRESETS[i].name, preset_click, (void *)&PRESETS[i]);
    ui_label(sect[1], STR_PRESET_NOTE, font_s, C_MUTED());
    for (int i = 0; i < PR_MAX_TOOLS + 2; i++) {
        lv_obj_t *b = lv_button_create(sect[1]);
        lv_obj_set_size(b, LV_PCT(100), 60);
        lv_obj_set_style_bg_color(b, C_PANEL(), 0);
        heat_lbl[i] = ui_label(b, "", font_m, C_TEXT());
        lv_obj_align(heat_lbl[i], LV_ALIGN_LEFT_MID, 0, 0);
        lv_obj_add_event_cb(b, heat_click, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }

    sect[2] = section(parent);
    lv_obj_set_scrollable(sect[2], true);
    for (int i = 0; i <= PR_MAX_FANS; i++) {
        lv_obj_t *row = ui_row(sect[2]);
        lv_obj_set_height(row, 60);
        lv_obj_t *l = ui_label(row, "", font_m, C_TEXT());
        lv_obj_set_width(l, 220);
        fan_slider[i] = lv_slider_create(row);
        lv_obj_set_flex_grow(fan_slider[i], 1);
        lv_obj_set_height(fan_slider[i], 20);
        lv_obj_set_ext_click_area(fan_slider[i], 20);
        lv_obj_add_event_cb(fan_slider[i], fan_release, LV_EVENT_RELEASED, (void *)(intptr_t)i);
    }
    lv_obj_set_hidden(sect[1], true);
    lv_obj_set_hidden(sect[2], true);
    lv_subject_add_observer_obj(&pr_subj[PRB_MOTION], pos_update, pos_lbl, NULL);
    lv_subject_add_observer_obj(&pr_subj[PRB_TEMPS], temps_update, sect[1], NULL);
    lv_subject_add_observer_obj(&pr_subj[PRB_KLIPPY], temps_update, sect[1], NULL);
    lv_subject_add_observer_obj(&pr_subj[PRB_FANS], fans_update, sect[2], NULL);
    lv_subject_add_observer_obj(&pr_subj[PRB_KLIPPY], fans_update, sect[2], NULL);
}
