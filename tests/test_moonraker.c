#include "check.h"
#include "../src/net/moonraker.h"
#include "../src/net/ws_proto.h"
#include <arpa/inet.h>
#include <poll.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

static int connected, replies, last_ok = -1;
static void on_connect(void *ud) { (void)ud; connected++; }
static void on_disconnect(void *ud) { (void)ud; connected--; }
static void on_notify(void *ud, const cJSON *m) { (void)ud; (void)m; }
static void on_reply(void *ud, bool ok, const cJSON *b) {
    (void)ud; replies++; last_ok = ok;
    if (ok) CHECK_STR(cJSON_GetObjectItem(b, "x")->valuestring, "y");
}
static void pump(moonraker_t *m, uint32_t now) {
    struct pollfd p = { mr_fd(m), mr_events(m), 0 };
    if (p.fd >= 0) poll(&p, 1, 50);
    mr_service(m, p.fd >= 0 ? p.revents : 0, now);
}

int main(void) {
    int ls = socket(AF_INET, SOCK_STREAM, 0), one = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = 0 };
    inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
    CHECK(bind(ls, (struct sockaddr *)&a, sizeof a) == 0);
    socklen_t al = sizeof a;
    getsockname(ls, (struct sockaddr *)&a, &al);
    listen(ls, 1);

    moonraker_t *m = mr_create("127.0.0.1", ntohs(a.sin_port), (mr_handlers_t){ on_connect, on_disconnect, on_notify, NULL });
    for (uint32_t t = 0; t < 5; t++) pump(m, t);             /* connect + send handshake */
    int s = accept(ls, NULL, NULL);
    char hs[1024] = {0};
    CHECK(read(s, hs, sizeof hs - 1) > 0 && strstr(hs, "Upgrade: websocket"));
    const char *resp = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n\r\n";
    write(s, resp, strlen(resp));
    for (uint32_t t = 5; t < 10 && !connected; t++) pump(m, t);
    CHECK(connected == 1 && mr_connected(m));

    int id = mr_call(m, "server.info", NULL, on_reply, NULL, 1000, 10);
    CHECK(id > 0);
    pump(m, 11);
    uint8_t fr[1024];
    ssize_t n = read(s, fr, sizeof fr);
    ws_frame_t f;
    CHECK(n > 0 && ws_parse(fr, (size_t)n, &f) == 1 && f.opcode == WS_TEXT);
    char body[512];
    snprintf(body, sizeof body, "%.*s", (int)f.len, (char *)f.payload);
    CHECK(strstr(body, "\"method\":\"server.info\"") && strstr(body, "\"jsonrpc\":\"2.0\""));
    char rep[128];
    int rl = snprintf(rep, sizeof rep, "{\"jsonrpc\":\"2.0\",\"id\":%d,\"result\":{\"x\":\"y\"}}", id);
    uint8_t out[256];
    out[0] = 0x81; out[1] = (uint8_t)rl;                     /* server frames are not masked */
    memcpy(out + 2, rep, rl);
    write(s, out, rl + 2);
    pump(m, 12);
    CHECK(replies == 1 && last_ok == 1);
    close(s);
    pump(m, 13);
    CHECK(connected == 0 && !mr_connected(m));
    mr_destroy(m);

    /* a server that accepts but never answers the handshake is dropped after 5 s */
    m = mr_create("127.0.0.1", ntohs(a.sin_port), (mr_handlers_t){ on_connect, on_disconnect, on_notify, NULL });
    for (uint32_t t = 100; t < 105; t++) pump(m, t);
    s = accept(ls, NULL, NULL);
    CHECK(s >= 0 && mr_fd(m) >= 0);
    pump(m, 4000);
    CHECK(mr_fd(m) >= 0);
    pump(m, 5200);
    CHECK(mr_fd(m) < 0 && !mr_connected(m) && connected == 0);
    close(s);
    mr_destroy(m);
    close(ls);
    CHECK_DONE();
}
