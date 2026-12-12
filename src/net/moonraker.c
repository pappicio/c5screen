#include "moonraker.h"
#include "ws_proto.h"
#include "util/buf.h"
#include "util/log.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define MR_MAX_PENDING 64
#define MR_CONNECT_TIMEOUT_MS 5000   /* connect + websocket handshake */
enum { ST_IDLE, ST_CONNECTING, ST_HANDSHAKE, ST_OPEN };
struct pending { bool used; int id; mr_reply_cb cb; void *ud; uint32_t deadline; bool has_deadline; };
struct moonraker {
    char host[64]; int port; mr_handlers_t h;
    int fd, st; bool started;
    uint32_t next_try, backoff, connect_at;
    buf_t in, out, msg;                 /* msg: reassembled fragmented text message */
    int next_id;
    struct pending pend[MR_MAX_PENDING];
};

static bool due(uint32_t now, uint32_t t) { return (int32_t)(now - t) >= 0; }

moonraker_t *mr_create(const char *host, int port, mr_handlers_t h) {
    moonraker_t *m = calloc(1, sizeof *m);
    if (!m) return NULL;
    snprintf(m->host, sizeof m->host, "%s", host);
    m->port = port; m->h = h; m->fd = -1; m->backoff = 1000;
    return m;
}

int mr_fd(const moonraker_t *m) { return m->fd; }
bool mr_connected(const moonraker_t *m) { return m->st == ST_OPEN; }
short mr_events(const moonraker_t *m) {
    if (m->fd < 0) return 0;
    if (m->st == ST_CONNECTING) return POLLOUT;
    return (short)(POLLIN | (m->out.len ? POLLOUT : 0));
}

static void fail_all(moonraker_t *m) {
    for (int i = 0; i < MR_MAX_PENDING; i++) {
        if (!m->pend[i].used) continue;
        struct pending p = m->pend[i];
        m->pend[i].used = false;
        if (p.cb) p.cb(p.ud, false, NULL);
    }
}

static void drop(moonraker_t *m, uint32_t now) {
    bool was_open = m->st == ST_OPEN;
    if (m->fd >= 0) close(m->fd);
    m->fd = -1; m->st = ST_IDLE;
    buf_consume(&m->in, m->in.len); buf_consume(&m->out, m->out.len); buf_consume(&m->msg, m->msg.len);
    m->next_try = now + m->backoff;
    if (m->backoff < 30000) m->backoff = m->backoff * 2 > 30000 ? 30000 : m->backoff * 2;
    fail_all(m);
    if (was_open) { LOGW("moonraker: disconnected"); if (m->h.on_disconnect) m->h.on_disconnect(m->h.ud); }
}

void mr_destroy(moonraker_t *m) {
    if (!m) return;
    if (m->fd >= 0) close(m->fd);
    fail_all(m);
    buf_free(&m->in); buf_free(&m->out); buf_free(&m->msg);
    free(m);
}

static int send_frame(moonraker_t *m, int opcode, const void *p, size_t n) {
    uint8_t mask[4] = { (uint8_t)rand(), (uint8_t)rand(), (uint8_t)rand(), (uint8_t)rand() };
    uint8_t *f = malloc(n + 14);
    if (!f) return -1;
    size_t fl = ws_encode(f, opcode, p, n, mask);
    int rc = buf_append(&m->out, f, fl);
    free(f);
    return rc;
}

static void start_connect(moonraker_t *m, uint32_t now) {
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)m->port) };
    if (inet_pton(AF_INET, m->host, &a.sin_addr) != 1) { LOGE("moonraker: host must be numeric IPv4"); m->next_try = now + 30000; return; }
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) { m->next_try = now + m->backoff; return; }
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    m->fd = fd;
    m->connect_at = now;
    if (connect(fd, (struct sockaddr *)&a, sizeof a) == 0 || errno == EINPROGRESS) { m->st = ST_CONNECTING; return; }
    drop(m, now);
}

static int begin_handshake(moonraker_t *m) {
    char key[25], req[512];
    ws_make_key(key);
    int n = ws_handshake_request(req, sizeof req, m->host, m->port, "/websocket", key);
    if (n <= 0 || n >= (int)sizeof req || buf_append(&m->out, req, (size_t)n) != 0) return -1;
    m->st = ST_HANDSHAKE;
    return 0;
}

static void dispatch(moonraker_t *m, const char *text, size_t len) {
    cJSON *j = cJSON_ParseWithLength(text, len);
    if (!j) { LOGW("moonraker: bad JSON"); return; }
    cJSON *id = cJSON_GetObjectItemCaseSensitive(j, "id");
    if (cJSON_IsNumber(id)) {
        for (int i = 0; i < MR_MAX_PENDING; i++) {
            if (!m->pend[i].used || m->pend[i].id != id->valueint) continue;
            struct pending p = m->pend[i];
            m->pend[i].used = false;
            cJSON *err = cJSON_GetObjectItemCaseSensitive(j, "error");
            if (p.cb) p.cb(p.ud, !err, err ? err : cJSON_GetObjectItemCaseSensitive(j, "result"));
            break;
        }
    } else if (m->h.on_notify) m->h.on_notify(m->h.ud, j);
    cJSON_Delete(j);
}

static void process_in(moonraker_t *m, uint32_t now) {
    if (m->st == ST_HANDSHAKE) {
        int h = ws_handshake_response(m->in.data ? m->in.data : "", m->in.len);
        if (h == 0) return;
        if (h < 0) { LOGW("moonraker: websocket refused"); drop(m, now); return; }
        buf_consume(&m->in, (size_t)h);
        m->st = ST_OPEN;
        m->backoff = 1000;
        LOGI("moonraker: connected");
        if (m->h.on_connect) m->h.on_connect(m->h.ud);
        if (m->fd < 0) return;
    }
    ws_frame_t f;
    int r = 0;
    while (m->fd >= 0 && (r = ws_parse((uint8_t *)m->in.data, m->in.len, &f)) == 1) {
        if (f.opcode == WS_PING) { if (send_frame(m, WS_PONG, f.payload, f.len) != 0) { drop(m, now); return; } }
        else if (f.opcode == WS_CLOSE) { drop(m, now); return; }
        else if (f.opcode == WS_TEXT || f.opcode == WS_CONT) {
            if (buf_append(&m->msg, f.payload, f.len) != 0) { drop(m, now); return; }
            if (f.fin) { dispatch(m, m->msg.data, m->msg.len); buf_consume(&m->msg, m->msg.len); }
        }
        if (m->fd >= 0) buf_consume(&m->in, f.frame_len);
    }
    if (r < 0) drop(m, now);
}

static void flush_out(moonraker_t *m, uint32_t now) {
    while (m->fd >= 0 && m->out.len) {
        ssize_t n = write(m->fd, m->out.data, m->out.len);
        if (n > 0) { buf_consume(&m->out, (size_t)n); continue; }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return;
        if (n < 0 && errno == EINTR) continue;
        drop(m, now);
        return;
    }
}

void mr_service(moonraker_t *m, short rev, uint32_t now) {
    if (!m->started) { m->started = true; m->next_try = now; }
    if (m->fd < 0) { if (due(now, m->next_try)) start_connect(m, now); return; }
    if (m->st != ST_OPEN && due(now, m->connect_at + MR_CONNECT_TIMEOUT_MS)) {
        LOGW("moonraker: connect timed out");
        drop(m, now);
        return;
    }
    if (m->st == ST_CONNECTING) {
        if (!(rev & (POLLOUT | POLLERR | POLLHUP))) return;
        int err = 0; socklen_t l = sizeof err;
        getsockopt(m->fd, SOL_SOCKET, SO_ERROR, &err, &l);
        if (err) { drop(m, now); return; }
        if (begin_handshake(m) != 0) { drop(m, now); return; }
    }
    if (rev & POLLIN) {
        char tmp[16384];
        for (;;) {
            ssize_t n = read(m->fd, tmp, sizeof tmp);
            if (n > 0) {
                if (buf_append(&m->in, tmp, (size_t)n) != 0) { drop(m, now); return; }
                continue;
            }
            if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
            if (n < 0 && errno == EINTR) continue;
            drop(m, now);
            return;
        }
        process_in(m, now);
    } else if (rev & (POLLHUP | POLLERR)) { drop(m, now); return; }
    if (m->fd >= 0) flush_out(m, now);
    for (int i = 0; i < MR_MAX_PENDING; i++) {
        if (!m->pend[i].used || !m->pend[i].has_deadline || !due(now, m->pend[i].deadline)) continue;
        struct pending p = m->pend[i];
        m->pend[i].used = false;
        if (p.cb) p.cb(p.ud, false, NULL);
    }
}

int mr_call(moonraker_t *m, const char *method, cJSON *params, mr_reply_cb cb, void *ud,
            uint32_t timeout_ms, uint32_t now) {
    int slot = -1;
    for (int i = 0; i < MR_MAX_PENDING && slot < 0; i++) if (!m->pend[i].used) slot = i;
    if (m->st != ST_OPEN || slot < 0) { cJSON_Delete(params); return -1; }
    int id = ++m->next_id;
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "jsonrpc", "2.0");
    cJSON_AddStringToObject(o, "method", method);
    if (params) cJSON_AddItemToObject(o, "params", params);
    cJSON_AddNumberToObject(o, "id", id);
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    if (!s) return -1;
    int rc = send_frame(m, WS_TEXT, s, strlen(s));
    free(s);
    if (rc != 0) return -1;
    m->pend[slot] = (struct pending){ true, id, cb, ud, now + timeout_ms, timeout_ms != 0 };
    flush_out(m, now);
    return id;
}
