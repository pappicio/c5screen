#include "check.h"
#include "../src/state/printer.h"
#include <math.h>

static cJSON *J(const char *s) { cJSON *j = cJSON_Parse(s); if (!j) fprintf(stderr, "bad json: %s\n", s); return j; }

int main(void) {
    printer_t p;
    printer_init(&p);
    CHECK(p.active_tool == -1);

    cJSON *list = J("{\"objects\":[\"webhooks\",\"print_stats\",\"virtual_sdcard\",\"toolhead\","
                    "\"gcode_move\",\"extruder\",\"extruder1\",\"heater_bed\","
                    "\"heater_generic chamber_heater\",\"fan_generic chamber_fan\",\"led chamber_led\","
                    "\"creator5_toolchanger\",\"AFC_lane lane1\",\"creator5_dryer\",\"gcode_macro FOO\","
                    "\"configfile\"]}");
    cJSON *sub = printer_subscribe(&p, list);
    cJSON *objs = cJSON_GetObjectItem(sub, "objects");
    CHECK(cJSON_HasObjectItem(objs, "extruder1"));
    CHECK(cJSON_HasObjectItem(objs, "AFC_lane lane1"));
    CHECK(!cJSON_HasObjectItem(objs, "gcode_macro FOO"));
    CHECK(!cJSON_HasObjectItem(objs, "configfile"));
    CHECK_STR(cJSON_GetObjectItem(cJSON_GetObjectItem(sub, "response_template"), "method")->valuestring, "status");
    CHECK(p.n_tools == 2 && p.tool[0].present && p.tool[1].present && !p.tool[2].present);
    CHECK(p.bed.present && p.chamber.present && p.dryer_present && p.light_present);
    CHECK(!p.maint_present && !p.bake_present && !p.part_fan_present);
    CHECK(p.n_fans == 1);
    CHECK_STR(p.fans[0].name, "chamber_fan");
    cJSON_Delete(sub);
    cJSON_Delete(list);

    cJSON *st = J("{\"webhooks\":{\"state\":\"ready\",\"state_message\":\"Printer is ready\"},"
                  "\"extruder\":{\"temperature\":210.5,\"target\":215,\"power\":0.4},"
                  "\"heater_bed\":{\"temperature\":60,\"target\":60},"
                  "\"print_stats\":{\"state\":\"printing\",\"filename\":\"a/b.gcode\",\"print_duration\":600},"
                  "\"virtual_sdcard\":{\"progress\":0.25},"
                  "\"toolhead\":{\"homed_axes\":\"xyz\",\"position\":[1,2,3,4],\"extruder\":\"extruder1\"},"
                  "\"gcode_move\":{\"speed_factor\":1.5,\"extrude_factor\":1,\"homing_origin\":[0,0,-0.05,0]},"
                  "\"led chamber_led\":{\"color_data\":[[0,0,0,0.8]]},"
                  "\"creator5_toolchanger\":{\"active_tool\":1},"
                  "\"AFC_lane lane1\":{\"map\":\"T0\",\"extruder\":\"extruder\",\"load\":true,\"material\":\"PLA\",\"color\":\"#FF8000\"},"
                  "\"creator5_dryer\":{\"connected\":true,\"chambers\":{\"A\":{\"mode\":0,\"state\":2,\"drying\":true,"
                  "\"humidity\":31,\"temperature\":55,\"remaining_minutes\":90,\"auto_start\":40,\"auto_stop\":20,\"fan\":true},"
                  "\"B\":{\"mode\":0,\"state\":0,\"drying\":false,\"humidity\":45,\"temperature\":24,\"remaining_minutes\":0}}}}");
    unsigned d = printer_apply(&p, st);
    cJSON_Delete(st);
    CHECK(d & PR_BIT(PRB_KLIPPY));
    CHECK(d & PR_BIT(PRB_TEMPS) && d & PR_BIT(PRB_PRINT) && d & PR_BIT(PRB_MOTION));
    CHECK(d & PR_BIT(PRB_TOOLS) && d & PR_BIT(PRB_DRYER) && d & PR_BIT(PRB_LIGHT));
    CHECK_STR(p.klippy_state, "ready");
    CHECK(fabs(p.tool[0].temp - 210.5) < 1e-9 && p.tool[0].target == 215);
    CHECK(printer_is_printing(&p));
    CHECK(fabs(printer_remaining_s(&p) - 1800) < 1e-6);      /* 600 s for 25% */
    CHECK_STR(p.homed_axes, "xyz");
    CHECK(p.pos[2] == 3 && p.speed_factor == 1.5 && fabs(p.z_offset + 0.05) < 1e-9);
    CHECK(fabs(p.light - 0.8) < 1e-9);
    CHECK(p.active_tool == 1);
    CHECK_STR(p.active_extruder, "extruder1");
    CHECK(p.n_lanes == 1 && p.lanes[0].loaded && p.lanes[0].has_color && p.lanes[0].color == 0xFF8000);
    CHECK_STR(p.lanes[0].map, "T0");
    CHECK(p.dryer_connected && p.n_chambers == 2);
    CHECK_STR(p.chambers[0].name, "A");
    CHECK(p.chambers[0].drying && p.chambers[0].remaining_min == 90);
    CHECK(p.chambers[0].has_auto && p.chambers[0].auto_start == 40 && p.chambers[0].has_fan && p.chambers[0].fan);
    CHECK(!p.chambers[1].has_auto && !p.chambers[1].has_fan);

    /* partial update merges: only temperature changes, target stays */
    st = J("{\"extruder\":{\"temperature\":214}}");
    d = printer_apply(&p, st);
    cJSON_Delete(st);
    CHECK(d == PR_BIT(PRB_TEMPS));
    CHECK(p.tool[0].temp == 214 && p.tool[0].target == 215);

    st = J("{\"print_stats\":{\"state\":\"standby\"},\"creator5_toolchanger\":{\"active_tool\":null}}");
    printer_apply(&p, st);
    cJSON_Delete(st);
    CHECK(!printer_is_printing(&p) && p.active_tool == -1);
    CHECK_STR(printer_tool_heater(0), "extruder");
    CHECK_STR(printer_tool_heater(3), "extruder3");
    printer_free(&p);
    CHECK_DONE();
}
