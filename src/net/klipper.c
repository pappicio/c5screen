#include "klipper.h"
#include "klipper_proto.h"
#include "util/log.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#define KL_MAX_PENDING 32
#define KL_RETRY_MS 2000

struct pending { bool used; int id; kl_reply_cb cb; void *ud; uint32_t deadline; bool has_deadline; };
struct klipper {
    char path[108];
    kl_handlers_t h;
    int fd;
    bool started;
    uint32_t next_try;
    buf_t in, out;
    int next_id;
    struct pending pend[KL_MAX_PENDING];
};

static bool due(uint32_t now, uint32_t t) { return (int32_t)(now - t) >= 0; }

klipper_t *kl_create(const char *path, kl_handlers_t h) {
    klipper_t *k = calloc(1, sizeof *k);
    if (!k) return NULL;
    snprintf(k->path, sizeof k->path, "%s", path);
    k->h = h;
    k->fd = -1;
    return k;
}

static void fail_all(klipper_t *k) {
    for (int i = 0; i < KL_MAX_PENDING; i++) {
        if (!k->pend[i].used) continue;
        struct pending p = k->pend[i];
        k->pend[i].used = false;
        if (p.cb) p.cb(p.ud, false, NULL);
    }
}

static void drop(klipper_t *k, uint32_t now) {
    if (k->fd < 0) return;
    close(k->fd);
    k->fd = -1;
    buf_consume(&k->in, k->in.len);
    buf_consume(&k->out, k->out.len);
    k->next_try = now + KL_RETRY_MS;
    LOGW("klipper: disconnected");
    fail_all(k);
    if (k->h.on_disconnect) k->h.on_disconnect(k->h.ud);
}

void kl_destroy(klipper_t *k) {
    if (!k) return;
    if (k->fd >= 0) close(k->fd);
    k->fd = -1;
    fail_all(k);
    buf_free(&k->in);
    buf_free(&k->out);
    free(k);
}

int kl_fd(const klipper_t *k) { return k->fd; }
bool kl_connected(const klipper_t *k) { return k->fd >= 0; }
short kl_events(const klipper_t *k) { return k->fd < 0 ? 0 : (short)(POLLIN | (k->out.len ? POLLOUT : 0)); }

static void try_connect(klipper_t *k, uint32_t now) {
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) { k->next_try = now + KL_RETRY_MS; return; }
    /* F_SETFL, not SOCK_NONBLOCK: macOS has no SOCK_NONBLOCK. */
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    snprintf(a.sun_path, sizeof a.sun_path, "%s", k->path);
    if (connect(fd, (struct sockaddr *)&a, sizeof a) != 0) {
        close(fd);
        k->next_try = now + KL_RETRY_MS;
        return;
    }
    k->fd = fd;
    LOGI("klipper: connected to %s", k->path);
    if (k->h.on_connect) k->h.on_connect(k->h.ud);
}

static void flush_out(klipper_t *k, uint32_t now) {
    while (k->fd >= 0 && k->out.len) {
        ssize_t n = write(k->fd, k->out.data, k->out.len);
        if (n > 0) { buf_consume(&k->out, (size_t)n); continue; }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return;
        if (n < 0 && errno == EINTR) continue;
        drop(k, now);
        return;
    }
}

static void dispatch(klipper_t *k, const char *text) {
    cJSON *m = cJSON_Parse(text);
    if (!m) { LOGW("klipper: bad JSON"); return; }
    cJSON *id = cJSON_GetObjectItemCaseSensitive(m, "id");
    if (cJSON_IsNumber(id)) {
        for (int i = 0; i < KL_MAX_PENDING; i++) {
            if (!k->pend[i].used || k->pend[i].id != id->valueint) continue;
            struct pending p = k->pend[i];
            k->pend[i].used = false;
            cJSON *err = cJSON_GetObjectItemCaseSensitive(m, "error");
            if (p.cb) p.cb(p.ud, err == NULL, err ? err : cJSON_GetObjectItemCaseSensitive(m, "result"));
            break;
        }
    } else if (k->h.on_notify) {
        k->h.on_notify(k->h.ud, m);
    }
    cJSON_Delete(m);
}

static void read_in(klipper_t *k, uint32_t now) {
    char tmp[8192];
    for (;;) {
        ssize_t n = read(k->fd, tmp, sizeof tmp);
        if (n > 0) {
            if (buf_append(&k->in, tmp, (size_t)n) != 0) { drop(k, now); return; }
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
        if (n < 0 && errno == EINTR) continue;
        drop(k, now);
        return;
    }
    char *msg;
    int rc = 0;
    while (k->fd >= 0 && (rc = kp_next(&k->in, &msg)) == 1) {
        dispatch(k, msg);
        free(msg);
    }
    if (k->fd >= 0 && rc < 0) drop(k, now);
}

void kl_service(klipper_t *k, short revents, uint32_t now) {
    if (!k->started) { k->started = true; k->next_try = now; }
    if (k->fd < 0) {
        if (due(now, k->next_try)) try_connect(k, now);
        return;
    }
    if (revents & POLLIN) read_in(k, now);
    else if (revents & (POLLHUP | POLLERR)) { drop(k, now); return; }
    if (k->fd >= 0 && k->out.len) flush_out(k, now);
    for (int i = 0; i < KL_MAX_PENDING; i++) {
        if (!k->pend[i].used || !k->pend[i].has_deadline || !due(now, k->pend[i].deadline)) continue;
        struct pending p = k->pend[i];
        k->pend[i].used = false;
        LOGW("klipper: request %d timed out", p.id);
        if (p.cb) p.cb(p.ud, false, NULL);
    }
}

int kl_call(klipper_t *k, const char *method, cJSON *params, kl_reply_cb cb, void *ud,
            uint32_t timeout_ms, uint32_t now) {
    int slot = -1;
    for (int i = 0; i < KL_MAX_PENDING && slot < 0; i++) if (!k->pend[i].used) slot = i;
    if (k->fd < 0 || slot < 0) { cJSON_Delete(params); return -1; }
    int id = ++k->next_id;
    char *s = kp_encode(id, method, params);
    if (!s) return -1;
    int rc = buf_append(&k->out, s, strlen(s));
    free(s);
    if (rc != 0) return -1;
    k->pend[slot] = (struct pending){ true, id, cb, ud, now + timeout_ms, timeout_ms != 0 };
    flush_out(k, now);
    return id;
}
