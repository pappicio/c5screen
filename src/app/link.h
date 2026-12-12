/* link.h: Klipper and Moonraker connection flows, state updates and commands for the UI. */
#ifndef LINK_H
#define LINK_H
#include <stdbool.h>
#include <stdint.h>
#include "cjson/cJSON.h"
#include "net/moonraker.h"
#include "state/printer.h"
#include "state/prompt.h"
#include "util/config.h"

typedef struct {
    void (*changed)(unsigned mask);                 /* PR_BIT(...) mask */
    void (*error)(const char *msg);                 /* command errors, "!! " lines */
    void (*prompt)(const prompt_t *p, int event);   /* PROMPT_SHOW / PROMPT_END */
    void (*moonraker)(bool up);
} link_hooks_t;

void  link_init(const config_t *cfg, link_hooks_t hooks);
void  link_poll(int timeout_ms);                    /* poll both sockets, service clients */
const printer_t *link_printer(void);
void  link_gcode(const char *fmt, ...) __attribute__((format(printf, 1, 2)));   /* fire and forget */
void  link_klipper_method(const char *method);      /* "gcode/restart", "gcode/firmware_restart", "emergency_stop" */
int   link_mr_call(const char *method, cJSON *params, mr_reply_cb cb, void *ud); /* -1 if Moonraker down */
bool  link_mr_up(void);
bool  link_readonly(void);                          /* C5SCREEN_READONLY set: nothing is sent */
config_t *link_config(void);
uint32_t link_now_ms(void);

#endif
