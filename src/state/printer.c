#include "printer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const TOOL_NAMES[PR_MAX_TOOLS] = { "extruder", "extruder1", "extruder2", "extruder3" };
#define CHAMBER_HEATER "heater_generic chamber_heater"
#define LIGHT_OBJ "led chamber_led"
#define BAKE_OBJ "gcode_macro C5_BED_DRY"

const char *printer_tool_heater(int i) { return (i >= 0 && i < PR_MAX_TOOLS) ? TOOL_NAMES[i] : "extruder"; }

void printer_init(printer_t *p) {
    memset(p, 0, sizeof *p);
    p->active_tool = -1;
    p->speed_factor = p->extrude_factor = 1;
    p->raw = cJSON_CreateObject();
}

void printer_free(printer_t *p) { cJSON_Delete(p->raw); p->raw = NULL; }

static bool has_prefix(const char *s, const char *pre) { return !strncmp(s, pre, strlen(pre)); }

static bool wanted(const char *n) {
    static const char *const exact[] = { "webhooks", "print_stats", "virtual_sdcard", "toolhead", "gcode_move",
        "extruder", "extruder1", "extruder2", "extruder3", "heater_bed", CHAMBER_HEATER, "fan", LIGHT_OBJ,
        "creator5_toolchanger", "creator5_dryer", "creator5_maintenance", BAKE_OBJ, NULL };
    for (int i = 0; exact[i]; i++) if (!strcmp(n, exact[i])) return true;
    return has_prefix(n, "fan_generic ") || has_prefix(n, "AFC_lane ");
}

cJSON *printer_subscribe(printer_t *p, const cJSON *list) {
    cJSON *params = cJSON_CreateObject(), *objs = cJSON_AddObjectToObject(params, "objects");
    cJSON *tmpl = cJSON_AddObjectToObject(params, "response_template");
    cJSON_AddStringToObject(tmpl, "method", "status");
    p->n_tools = p->n_fans = p->n_lanes = 0;
    for (int i = 0; i < PR_MAX_TOOLS; i++) p->tool[i].present = false;
    p->bed.present = p->chamber.present = p->dryer_present = p->light_present = false;
    p->maint_present = p->bake_present = p->part_fan_present = false;
    const cJSON *o;
    cJSON_ArrayForEach(o, cJSON_GetObjectItemCaseSensitive(list, "objects")) {
        if (!cJSON_IsString(o) || !wanted(o->valuestring)) continue;
        const char *n = o->valuestring;
        cJSON_AddNullToObject(objs, n);
        for (int i = 0; i < PR_MAX_TOOLS; i++)
            if (!strcmp(n, TOOL_NAMES[i])) { p->tool[i].present = true; if (i + 1 > p->n_tools) p->n_tools = i + 1; }
        if (!strcmp(n, "heater_bed")) p->bed.present = true;
        else if (!strcmp(n, CHAMBER_HEATER)) p->chamber.present = true;
        else if (!strcmp(n, "fan")) p->part_fan_present = true;
        else if (!strcmp(n, LIGHT_OBJ)) p->light_present = true;
        else if (!strcmp(n, "creator5_dryer")) p->dryer_present = true;
        else if (!strcmp(n, "creator5_maintenance")) p->maint_present = true;
        else if (!strcmp(n, BAKE_OBJ)) p->bake_present = true;
        else if (has_prefix(n, "fan_generic ") && p->n_fans < PR_MAX_FANS)
            snprintf(p->fans[p->n_fans++].name, sizeof p->fans[0].name, "%s", n + strlen("fan_generic "));
        else if (has_prefix(n, "AFC_lane ") && p->n_lanes < PR_MAX_LANES)
            snprintf(p->lanes[p->n_lanes++].name, sizeof p->lanes[0].name, "%s", n + strlen("AFC_lane "));
    }
    return params;
}

static void merge(cJSON *dst, const cJSON *src) {
    const cJSON *c;
    cJSON_ArrayForEach(c, src) {
        cJSON *d = cJSON_GetObjectItemCaseSensitive(dst, c->string);
        if (cJSON_IsObject(c) && cJSON_IsObject(d)) { merge(d, c); continue; }
        cJSON *dup = cJSON_Duplicate(c, 1);
        if (d) cJSON_ReplaceItemInObjectCaseSensitive(dst, c->string, dup);
        else cJSON_AddItemToObject(dst, c->string, dup);
    }
}

static const cJSON *obj(const printer_t *p, const char *name) { return cJSON_GetObjectItemCaseSensitive(p->raw, name); }
static double num(const cJSON *o, const char *k, double def) {
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
    return cJSON_IsNumber(v) ? v->valuedouble : def;
}
static bool flag(const cJSON *o, const char *k) { return cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(o, k)); }
static void str(char *dst, size_t n, const cJSON *o, const char *k) {
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
    snprintf(dst, n, "%s", cJSON_IsString(v) ? v->valuestring : "");
}
static double arr(const cJSON *o, const char *k, int i) {
    const cJSON *v = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(o, k), i);
    return cJSON_IsNumber(v) ? v->valuedouble : 0;
}
static void heater(pr_heater_t *h, const cJSON *o) {
    h->temp = num(o, "temperature", 0); h->target = num(o, "target", 0); h->power = num(o, "power", 0);
}

unsigned printer_apply(printer_t *p, const cJSON *status) {
    unsigned d = 0;
    if (!cJSON_IsObject(status)) return 0;
    merge(p->raw, status);
    const cJSON *c;
    cJSON_ArrayForEach(c, status) {
        const char *n = c->string;
        const cJSON *o = obj(p, n);
        if (!strcmp(n, "webhooks")) {
            str(p->klippy_state, sizeof p->klippy_state, o, "state");
            str(p->klippy_message, sizeof p->klippy_message, o, "state_message");
            d |= PR_BIT(PRB_KLIPPY);
        } else if (!strcmp(n, "print_stats")) {
            str(p->print_state, sizeof p->print_state, o, "state");
            str(p->filename, sizeof p->filename, o, "filename");
            str(p->print_message, sizeof p->print_message, o, "message");
            p->print_duration = num(o, "print_duration", 0);
            d |= PR_BIT(PRB_PRINT);
        } else if (!strcmp(n, "virtual_sdcard")) {
            p->progress = num(o, "progress", 0);
            d |= PR_BIT(PRB_PRINT);
        } else if (!strcmp(n, "heater_bed")) { heater(&p->bed, o); d |= PR_BIT(PRB_TEMPS); }
        else if (!strcmp(n, CHAMBER_HEATER)) { heater(&p->chamber, o); d |= PR_BIT(PRB_TEMPS); }
        else if (!strcmp(n, "toolhead")) {
            str(p->homed_axes, sizeof p->homed_axes, o, "homed_axes");
            for (int i = 0; i < 4; i++) p->pos[i] = arr(o, "position", i);
            str(p->active_extruder, sizeof p->active_extruder, o, "extruder");
            d |= PR_BIT(PRB_MOTION) | PR_BIT(PRB_TOOLS);
        } else if (!strcmp(n, "gcode_move")) {
            p->speed_factor = num(o, "speed_factor", 1);
            p->extrude_factor = num(o, "extrude_factor", 1);
            p->z_offset = arr(o, "homing_origin", 2);
            d |= PR_BIT(PRB_MOTION);
        } else if (!strcmp(n, "fan")) { p->part_fan = num(o, "speed", 0); d |= PR_BIT(PRB_FANS); }
        else if (has_prefix(n, "fan_generic ")) {
            for (int i = 0; i < p->n_fans; i++)
                if (!strcmp(p->fans[i].name, n + strlen("fan_generic "))) p->fans[i].speed = num(o, "speed", 0);
            d |= PR_BIT(PRB_FANS);
        } else if (!strcmp(n, LIGHT_OBJ)) {
            const cJSON *px = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(o, "color_data"), 0), *ch;
            double mx = 0;
            cJSON_ArrayForEach(ch, px) if (cJSON_IsNumber(ch) && ch->valuedouble > mx) mx = ch->valuedouble;
            p->light = mx;
            d |= PR_BIT(PRB_LIGHT);
        } else if (!strcmp(n, "creator5_toolchanger")) {
            const cJSON *t = cJSON_GetObjectItemCaseSensitive(o, "active_tool");
            p->active_tool = cJSON_IsNumber(t) ? t->valueint : -1;
            d |= PR_BIT(PRB_TOOLS);
        } else if (has_prefix(n, "AFC_lane ")) {
            for (int i = 0; i < p->n_lanes; i++) {
                pr_lane_t *l = &p->lanes[i];
                if (strcmp(l->name, n + strlen("AFC_lane "))) continue;
                str(l->map, sizeof l->map, o, "map");
                str(l->extruder, sizeof l->extruder, o, "extruder");
                str(l->material, sizeof l->material, o, "material");
                l->loaded = flag(o, "load");
                char col[16];
                str(col, sizeof col, o, "color");
                l->has_color = col[0] == '#' && strlen(col) == 7;
                l->color = l->has_color ? (uint32_t)strtoul(col + 1, NULL, 16) : 0;
            }
            d |= PR_BIT(PRB_TOOLS);
        } else if (!strcmp(n, "creator5_dryer")) {
            p->dryer_connected = flag(o, "connected");
            p->n_chambers = 0;
            const cJSON *ch;
            cJSON_ArrayForEach(ch, cJSON_GetObjectItemCaseSensitive(o, "chambers")) {
                if (p->n_chambers >= PR_MAX_CHAMBERS) break;
                pr_chamber_t *k = &p->chambers[p->n_chambers++];
                snprintf(k->name, sizeof k->name, "%s", ch->string);
                k->mode = (int)num(ch, "mode", 0); k->state = (int)num(ch, "state", 0);
                k->drying = flag(ch, "drying");
                k->temp = num(ch, "temperature", 0); k->humidity = num(ch, "humidity", 0);
                k->remaining_min = (int)num(ch, "remaining_minutes", 0);
                k->has_auto = cJSON_HasObjectItem(ch, "auto_start");
                k->auto_start = (int)num(ch, "auto_start", 0); k->auto_stop = (int)num(ch, "auto_stop", 0);
                k->has_fan = cJSON_HasObjectItem(ch, "fan");
                k->fan = flag(ch, "fan");
            }
            d |= PR_BIT(PRB_DRYER);
        } else if (!strcmp(n, "creator5_maintenance")) {
            p->n_maint = 0;
            const cJSON *it;
            cJSON_ArrayForEach(it, cJSON_GetObjectItemCaseSensitive(o, "items")) {
                if (p->n_maint >= PR_MAX_MAINT) break;
                pr_maint_t *m = &p->maint[p->n_maint++];
                snprintf(m->name, sizeof m->name, "%s", it->string);
                m->hours = num(it, "hours", 0); m->interval = num(it, "interval", 0); m->due = flag(it, "due");
            }
            d |= PR_BIT(PRB_MAINT);
        } else if (!strcmp(n, BAKE_OBJ)) {
            p->bake_remaining = num(o, "remaining", 0);
            d |= PR_BIT(PRB_BAKE);
        } else {
            for (int i = 0; i < PR_MAX_TOOLS; i++)
                if (!strcmp(n, TOOL_NAMES[i])) { heater(&p->tool[i], o); d |= PR_BIT(PRB_TEMPS); }
        }
    }
    return d;
}

double printer_remaining_s(const printer_t *p) {
    if (p->progress < 0.01 || p->print_duration <= 0) return -1;
    return p->print_duration * (1 - p->progress) / p->progress;
}

bool printer_is_printing(const printer_t *p) {
    return !strcmp(p->print_state, "printing") || !strcmp(p->print_state, "paused");
}
