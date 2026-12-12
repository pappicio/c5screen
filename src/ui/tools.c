#include "app/link.h"
#include "bridge.h"
#include "strings.h"
#include "tabs.h"
#include "theme.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ROWS (PR_MAX_LANES > PR_MAX_TOOLS ? PR_MAX_LANES : PR_MAX_TOOLS)
static lv_obj_t *row[ROWS], *swatch[ROWS], *title[ROWS], *info[ROWS], *sel_btn[ROWS], *load_btn[ROWS];
static const double AMOUNTS[] = { 5, 10, 50 };
static int amount_idx = 1;

/* row i: AFC lane i when lanes exist, else tool i; -1 when the lane maps to no known tool */
static int row_tool(const printer_t *p, int i) {
    int t = i;
    if (p->n_lanes) {
        const pr_lane_t *l = &p->lanes[i];
        if (l->map[0] == 'T') t = atoi(l->map + 1);                                   /* "T" alone -> 0 */
        else if (!strncmp(l->extruder, "extruder", 8)) t = atoi(l->extruder + 8);    /* "extruder" -> 0 */
        else return -1;
    }
    return t >= 0 && t < PR_MAX_TOOLS ? t : -1;
}

static void select_click(lv_event_t *e) {
    int t = row_tool(link_printer(), (int)(intptr_t)lv_event_get_user_data(e));
    if (t >= 0) link_gcode("T%d", t);
}
static void load_click(lv_event_t *e) {
    int t = row_tool(link_printer(), (int)(intptr_t)lv_event_get_user_data(e));
    if (t >= 0) link_gcode("C5_LOAD_FILAMENT TOOL=%d", t);
}
static void unload_click(lv_event_t *e) {
    const printer_t *p = link_printer();
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (p->n_lanes) link_gcode("TOOL_UNLOAD LANE=%s", p->lanes[i].name);
}
static void amount_changed(lv_event_t *e) {
    uint32_t i = lv_buttonmatrix_get_selected_button(lv_event_get_target(e));
    if (i < sizeof AMOUNTS / sizeof AMOUNTS[0]) amount_idx = (int)i;   /* also rejects LV_BUTTONMATRIX_BUTTON_NONE */
}
static void extrude(lv_event_t *e) { int d = (int)(intptr_t)lv_event_get_user_data(e); link_gcode("M83\nG1 E%.1f F300", d * AMOUNTS[amount_idx]); }

static void update(lv_observer_t *o, lv_subject_t *s) {
    (void)o; (void)s;
    const printer_t *p = link_printer();
    int n = p->n_lanes ? p->n_lanes : p->n_tools;
    for (int i = 0; i < ROWS; i++) {
        lv_obj_set_hidden(row[i], i >= n);
        if (i >= n) continue;
        int t = row_tool(p, i);
        bool active = t >= 0 && t == p->active_tool;
        lv_obj_set_hidden(sel_btn[i], t < 0);
        lv_obj_set_hidden(load_btn[i], t < 0);
        if (t < 0) lv_label_set_text(title[i], p->lanes[i].name);                    /* unmapped lane */
        else lv_label_set_text_fmt(title[i], "T%d%s%s", t, p->n_lanes ? "  " : "", p->n_lanes ? p->lanes[i].name : "");
        if (p->n_lanes) {
            const pr_lane_t *l = &p->lanes[i];
            lv_label_set_text_fmt(info[i], "%s%s%s", l->loaded ? (l->material[0] ? l->material : STR_UNKNOWN_MAT) : STR_EMPTY,
                                  active ? ", " : "", active ? STR_ACTIVE : "");
            lv_obj_set_style_bg_color(swatch[i], l->has_color ? lv_color_hex(l->color) : C_PANEL2(), 0);
        } else {
            lv_label_set_text(info[i], active ? STR_ACTIVE : "");
            lv_obj_set_style_bg_color(swatch[i], C_PANEL2(), 0);
        }
        lv_obj_set_style_border_width(row[i], active ? 2 : 0, 0);
    }
}

void tools_create(lv_obj_t *parent) {
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_gap(parent, 8, 0);
    lv_obj_set_scrollable(parent, true);
    for (int i = 0; i < ROWS; i++) {
        row[i] = ui_card(parent);
        lv_obj_set_size(row[i], LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(row[i], LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row[i], LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_border_color(row[i], C_ACCENT(), 0);
        swatch[i] = lv_obj_create(row[i]);
        lv_obj_set_size(swatch[i], 40, 40);
        lv_obj_set_style_radius(swatch[i], 20, 0);
        lv_obj_set_style_border_width(swatch[i], 0, 0);
        lv_obj_set_scrollable(swatch[i], false);
        lv_obj_t *col = lv_obj_create(row[i]);
        lv_obj_remove_style_all(col);
        lv_obj_set_flex_grow(col, 1);
        lv_obj_set_height(col, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
        title[i] = ui_label(col, "", font_m, C_TEXT());
        info[i] = ui_label(col, "", font_s, C_MUTED());
        sel_btn[i] = ui_btn(row[i], STR_SELECT, select_click, (void *)(intptr_t)i);
        load_btn[i] = ui_btn(row[i], STR_LOAD, load_click, (void *)(intptr_t)i);
        ui_btn(row[i], STR_UNLOAD, unload_click, (void *)(intptr_t)i);
    }
    lv_obj_t *r = ui_row(parent);
    static const char *const am[] = { STR_MM_5, STR_MM_10, STR_MM_50 };
    lv_obj_t *m = ui_segmented(r, am, 3, amount_changed);
    lv_obj_set_width(m, 330);
    lv_buttonmatrix_clear_button_ctrl(m, 0, LV_BUTTONMATRIX_CTRL_CHECKED);
    lv_buttonmatrix_set_button_ctrl(m, 1, LV_BUTTONMATRIX_CTRL_CHECKED);
    ui_btn(r, STR_EXTRUDE, extrude, (void *)(intptr_t)1);
    ui_btn(r, STR_RETRACT, extrude, (void *)(intptr_t)-1);
    lv_subject_add_observer_obj(&pr_subj[PRB_TOOLS], update, parent, NULL);
    lv_subject_add_observer_obj(&pr_subj[PRB_KLIPPY], update, parent, NULL);
}
