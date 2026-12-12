/* klipper.h: non-blocking client for Klipper's API unix socket. */
#ifndef KLIPPER_H
#define KLIPPER_H
#include <stdbool.h>
#include <stdint.h>
#include "cjson/cJSON.h"
typedef void (*kl_reply_cb)(void *ud, bool ok, const cJSON *body);
typedef struct {
    void (*on_connect)(void *ud);
    void (*on_disconnect)(void *ud);
    void (*on_notify)(void *ud, const cJSON *msg);
    void *ud;
} kl_handlers_t;
typedef struct klipper klipper_t;
klipper_t *kl_create(const char *path, kl_handlers_t h);
void  kl_destroy(klipper_t *k);
int   kl_fd(const klipper_t *k);
short kl_events(const klipper_t *k);
void  kl_service(klipper_t *k, short revents, uint32_t now_ms);
int   kl_call(klipper_t *k, const char *method, cJSON *params, kl_reply_cb cb, void *ud,
              uint32_t timeout_ms, uint32_t now_ms);
bool  kl_connected(const klipper_t *k);
#endif
