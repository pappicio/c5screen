/* printer.h: merged Klipper/Moonraker printer state and the fields the UI reads. */
#ifndef PRINTER_H
#define PRINTER_H
#include <stdbool.h>
#include <stdint.h>
#include "cjson/cJSON.h"

#define PR_MAX_TOOLS 4
#define PR_MAX_LANES 8
#define PR_MAX_CHAMBERS 2
#define PR_MAX_MAINT 8
#define PR_MAX_FANS 8
enum { PRB_KLIPPY, PRB_PRINT, PRB_TEMPS, PRB_MOTION, PRB_FANS, PRB_TOOLS,
       PRB_DRYER, PRB_MAINT, PRB_BAKE, PRB_LIGHT, PRB_COUNT };
#define PR_BIT(b) (1u << (b))
typedef struct { bool present; double temp, target, power; } pr_heater_t;
typedef struct { char name[32]; double speed; } pr_fan_t;
typedef struct { char name[24]; char map[8]; char extruder[16]; bool loaded;
                 char material[24]; bool has_color; uint32_t color; } pr_lane_t;
typedef struct { char name[4]; int mode, state; bool drying; double temp, humidity;
                 int remaining_min; bool has_auto; int auto_start, auto_stop;
                 bool has_fan, fan; } pr_chamber_t;
typedef struct { char name[24]; double hours, interval; bool due; } pr_maint_t;
typedef struct {
    bool kl_connected;
    char klippy_state[16], klippy_message[256], klipper_version[64];
    char print_state[16], filename[256], print_message[128];
    double print_duration, progress;
    int n_tools; pr_heater_t tool[PR_MAX_TOOLS];
    pr_heater_t bed, chamber;
    char active_extruder[16]; int active_tool;            /* -1 unknown */
    char homed_axes[8]; double pos[4];
    double speed_factor, extrude_factor, z_offset;
    bool part_fan_present; double part_fan;
    int n_fans; pr_fan_t fans[PR_MAX_FANS];
    bool light_present; double light;                     /* 0..1 */
    int n_lanes; pr_lane_t lanes[PR_MAX_LANES];
    bool dryer_present, dryer_connected;
    int n_chambers; pr_chamber_t chambers[PR_MAX_CHAMBERS];
    bool maint_present; int n_maint; pr_maint_t maint[PR_MAX_MAINT];
    bool bake_present; double bake_remaining;             /* seconds */
    cJSON *raw;                                           /* merged status tree */
} printer_t;
void     printer_init(printer_t *p);
void     printer_free(printer_t *p);
cJSON   *printer_subscribe(printer_t *p, const cJSON *objects_list_result); /* sets *_present, returns subscribe params */
unsigned printer_apply(printer_t *p, const cJSON *status);                  /* merge + extract, returns dirty mask */
double   printer_remaining_s(const printer_t *p);                           /* -1 unknown */
bool     printer_is_printing(const printer_t *p);                           /* printing or paused */
const char *printer_tool_heater(int i);                                     /* "extruder", "extruder1", ... */
#endif
