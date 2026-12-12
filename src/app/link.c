#include "link.h"
#include "net/klipper.h"
#include "util/log.h"
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static config_t cfg;
static bool readonly;   /* C5SCREEN_READONLY=1: log commands instead of sending them */
static link_hooks_t hooks;
static klipper_t *kl;
static moonraker_t *mr;
static printer_t pr;
static prompt_t prompt;

uint32_t link_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000u);
}

static void changed(unsigned m) { if (m && hooks.changed) hooks.changed(m); }
static void error(const char *msg) { LOGW("error: %s", msg); if (hooks.error) hooks.error(msg); }

/* Retry objects/list from link_poll when a subscribe flow fails (0 = no retry pending). */
static uint32_t resubscribe_at;

static void schedule_resubscribe(void) {
    uint32_t at = link_now_ms() + 2000;
    resubscribe_at = at ? at : 1;
}

/* kl_call returns -1 when the request couldn't be queued: retry the flow later */
static void call_or_retry(const char *method, cJSON *params, kl_reply_cb cb, uint32_t timeout_ms) {
    if (kl_call(kl, method, params, cb, NULL, timeout_ms, link_now_ms()) < 0) {
        LOGW("klipper: %s not sent, retrying", method);
        schedule_resubscribe();
    }
}

/* A prompt can't outlive Klipper: close it on disconnect and when Klippy leaves ready. */
static void close_prompt(void) {
    if (!prompt.active) return;
    prompt.active = false;
    if (hooks.prompt) hooks.prompt(&prompt, PROMPT_END);
}

static void on_subscribed(void *ud, bool ok, const cJSON *body) {
    (void)ud;
    if (!ok) { LOGW("klipper: subscribe failed, retrying"); schedule_resubscribe(); return; }
    /* The R5 reset cleared pr, so notify every state bit, not just the ones this status touched. */
    changed(printer_apply(&pr, cJSON_GetObjectItemCaseSensitive(body, "status")) | ((1u << PRB_COUNT) - 1));
}

static void on_list(void *ud, bool ok, const cJSON *body) {
    (void)ud;
    if (!ok) { LOGW("klipper: objects/list failed, retrying"); schedule_resubscribe(); return; }
    /* Ruling R5: a Klipper restart must not leave pre-restart values behind.
     * Keep the connection and Klippy state fields, reset everything else. */
    bool conn = pr.kl_connected;
    char state[sizeof pr.klippy_state], msg[sizeof pr.klippy_message], ver[sizeof pr.klipper_version];
    snprintf(state, sizeof state, "%s", pr.klippy_state);
    snprintf(msg, sizeof msg, "%s", pr.klippy_message);
    snprintf(ver, sizeof ver, "%s", pr.klipper_version);
    printer_free(&pr);
    printer_init(&pr);
    pr.kl_connected = conn;
    snprintf(pr.klippy_state, sizeof pr.klippy_state, "%s", state);
    snprintf(pr.klippy_message, sizeof pr.klippy_message, "%s", msg);
    snprintf(pr.klipper_version, sizeof pr.klipper_version, "%s", ver);

    cJSON *params = printer_subscribe(&pr, body);
    call_or_retry("objects/subscribe", params, on_subscribed, 10000);
}

static void on_info(void *ud, bool ok, const cJSON *body) {
    (void)ud;
    if (!ok) { LOGW("klipper: info failed, retrying"); schedule_resubscribe(); return; }
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(body, "software_version");
    snprintf(pr.klipper_version, sizeof pr.klipper_version, "%s", cJSON_IsString(v) ? v->valuestring : "");
    call_or_retry("objects/list", NULL, on_list, 5000);
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(cJSON_AddObjectToObject(p, "response_template"), "method", "gcode");
    kl_call(kl, "gcode/subscribe_output", p, NULL, NULL, 5000, link_now_ms());
}

static void kl_connect(void *ud) {
    (void)ud;
    pr.kl_connected = true;
    changed(PR_BIT(PRB_KLIPPY));
    call_or_retry("info", NULL, on_info, 5000);
}

static void kl_disconnect(void *ud) {
    (void)ud;
    pr.kl_connected = false;
    resubscribe_at = 0;   /* the next connect starts the flow over */
    close_prompt();
    snprintf(pr.klippy_state, sizeof pr.klippy_state, "%s", "disconnected");
    changed(PR_BIT(PRB_KLIPPY));
}

static void kl_notify(void *ud, const cJSON *m) {
    (void)ud;
    const cJSON *method = cJSON_GetObjectItemCaseSensitive(m, "method");
    const cJSON *params = cJSON_GetObjectItemCaseSensitive(m, "params");
    if (!cJSON_IsString(method)) return;
    if (!strcmp(method->valuestring, "status")) {
        char before[sizeof pr.klippy_state];
        snprintf(before, sizeof before, "%s", pr.klippy_state);
        changed(printer_apply(&pr, cJSON_GetObjectItemCaseSensitive(params, "status")));
        if (strcmp(before, "ready") && !strcmp(pr.klippy_state, "ready"))
            call_or_retry("objects/list", NULL, on_list, 5000);
        else if (!strcmp(before, "ready") && strcmp(pr.klippy_state, "ready"))
            close_prompt();
    } else if (!strcmp(method->valuestring, "gcode")) {
        const cJSON *r = cJSON_GetObjectItemCaseSensitive(params, "response");
        if (!cJSON_IsString(r)) return;
        if (!strncmp(r->valuestring, "!! ", 3)) { error(r->valuestring + 3); return; }
        int ev = prompt_feed(&prompt, r->valuestring);
        if (ev != PROMPT_NONE && hooks.prompt) hooks.prompt(&prompt, ev);
    }
}

static void mr_up(void *ud) { (void)ud; if (hooks.moonraker) hooks.moonraker(true); }
static void mr_down(void *ud) { (void)ud; if (hooks.moonraker) hooks.moonraker(false); }
static void mr_notify(void *ud, const cJSON *m) { (void)ud; (void)m; }

void link_init(const config_t *c, link_hooks_t h) {
    const char *ro = getenv("C5SCREEN_READONLY");
    readonly = ro && *ro && strcmp(ro, "0");
    if (readonly) LOGW("read-only mode: commands are logged, not sent");
    cfg = *c;
    hooks = h;
    printer_init(&pr);
    snprintf(pr.klippy_state, sizeof pr.klippy_state, "%s", "disconnected");
    kl = kl_create(cfg.klipper_socket, (kl_handlers_t){ kl_connect, kl_disconnect, kl_notify, NULL });
    mr = mr_create(cfg.moonraker_host, cfg.moonraker_port, (mr_handlers_t){ mr_up, mr_down, mr_notify, NULL });
}

void link_poll(int timeout_ms) {
    struct pollfd p[2];
    p[0] = (struct pollfd){ kl_fd(kl), kl_events(kl), 0 };
    p[1] = (struct pollfd){ mr_fd(mr), mr_events(mr), 0 };
    poll(p, 2, timeout_ms);                       /* fd -1 entries are ignored by poll */
    uint32_t now = link_now_ms();
    kl_service(kl, p[0].fd >= 0 ? p[0].revents : 0, now);
    mr_service(mr, p[1].fd >= 0 ? p[1].revents : 0, now);
    if (resubscribe_at && kl_connected(kl) && (int32_t)(now - resubscribe_at) >= 0) {
        resubscribe_at = 0;
        call_or_retry("objects/list", NULL, on_list, 5000);
    }
}

const printer_t *link_printer(void) { return &pr; }
config_t *link_config(void) { return &cfg; }
bool link_mr_up(void) { return mr_connected(mr); }

static void on_gcode_reply(void *ud, bool ok, const cJSON *body) {
    (void)ud;
    if (ok) return;
    const cJSON *msg = cJSON_GetObjectItemCaseSensitive(body, "message");
    error(cJSON_IsString(msg) ? msg->valuestring : "Command failed");
}

void link_gcode(const char *fmt, ...) {
    char script[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(script, sizeof script, fmt, ap);
    va_end(ap);
    if (readonly) { LOGI("READONLY gcode not sent: %s", script); return; }
    LOGI("gcode: %s", script);
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "script", script);
    if (kl_call(kl, "gcode/script", p, on_gcode_reply, NULL, 0, link_now_ms()) < 0)
        error("Klipper is not connected");
}

void link_klipper_method(const char *method) {
    if (readonly) { LOGI("READONLY klipper method not sent: %s", method); return; }
    if (kl_call(kl, method, NULL, on_gcode_reply, NULL, 5000, link_now_ms()) < 0)
        error("Klipper is not connected");
}

bool link_readonly(void) { return readonly; }

int link_mr_call(const char *method, cJSON *params, mr_reply_cb cb, void *ud) {
    if (readonly && !strncmp(method, "printer.", 8)) {     /* reads (server.files.*) still go through */
        char *ps = params ? cJSON_PrintUnformatted(params) : NULL;
        LOGI("READONLY moonraker call not sent: %s %s", method, ps ? ps : "");
        free(ps);
        cJSON_Delete(params);
        cJSON *err = cJSON_CreateObject();
        cJSON_AddStringToObject(err, "message", "Read-only mode: not sent");
        if (cb) cb(ud, false, err);
        cJSON_Delete(err);
        return 0;
    }
    return mr_call(mr, method, params, cb, ud, 10000, link_now_ms());
}
