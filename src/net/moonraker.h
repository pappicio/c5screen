/* moonraker.h: non-blocking Moonraker JSON-RPC over websocket client. */
#ifndef MOONRAKER_H
#define MOONRAKER_H
#include <stdbool.h>
#include <stdint.h>
#include "cjson/cJSON.h"
typedef void (*mr_reply_cb)(void *ud, bool ok, const cJSON *body);
typedef struct {
    void (*on_connect)(void *ud);
    void (*on_disconnect)(void *ud);
    void (*on_notify)(void *ud, const cJSON *msg);
    void *ud;
} mr_handlers_t;
typedef struct moonraker moonraker_t;
moonraker_t *mr_create(const char *host, int port, mr_handlers_t h);
void  mr_destroy(moonraker_t *m);
int   mr_fd(const moonraker_t *m);
short mr_events(const moonraker_t *m);
bool  mr_connected(const moonraker_t *m);   /* websocket open */
void  mr_service(moonraker_t *m, short revents, uint32_t now_ms);
/* consumes params; -1 when not open */
int   mr_call(moonraker_t *m, const char *method, cJSON *params, mr_reply_cb cb, void *ud,
              uint32_t timeout_ms, uint32_t now_ms);
#endif
