#include "check.h"
#include "../src/net/klipper.h"
#include <poll.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static int connects, disconnects, notifies, replies, last_ok = -1;
static void on_connect(void *ud) { (void)ud; connects++; }
static void on_disconnect(void *ud) { (void)ud; disconnects++; }
static void on_notify(void *ud, const cJSON *m) { (void)ud; if (cJSON_GetObjectItem(m, "params")) notifies++; }
static void on_reply(void *ud, bool ok, const cJSON *body) {
    (void)ud; replies++; last_ok = ok;
    if (ok) CHECK(cJSON_GetObjectItem(body, "state") != NULL);
}

static void pump(klipper_t *k, uint32_t now) {
    struct pollfd p = { kl_fd(k), kl_events(k), 0 };
    if (p.fd >= 0) poll(&p, 1, 50);
    kl_service(k, p.fd >= 0 ? p.revents : 0, now);
}

int main(void) {
    const char *path = "/tmp/c5screen-test-uds";
    unlink(path);
    int ls = socket(AF_UNIX, SOCK_STREAM, 0);
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    snprintf(a.sun_path, sizeof a.sun_path, "%s", path);
    CHECK(bind(ls, (struct sockaddr *)&a, sizeof a) == 0);
    CHECK(listen(ls, 1) == 0);

    klipper_t *k = kl_create(path, (kl_handlers_t){ on_connect, on_disconnect, on_notify, NULL });
    pump(k, 0);
    CHECK(connects == 1 && kl_connected(k));
    int s = accept(ls, NULL, NULL);
    CHECK(s >= 0);

    int id = kl_call(k, "info", NULL, on_reply, NULL, 1000, 0);
    CHECK(id > 0);
    pump(k, 1);                                    /* flush the request */
    char req[256] = {0};
    ssize_t n = read(s, req, sizeof req - 1);
    CHECK(n > 0 && req[n - 1] == 0x03);
    char reply[128];
    int rn = snprintf(reply, sizeof reply, "{\"id\":%d,\"result\":{\"state\":\"ready\"}}\x03"
                      "{\"method\":\"status\",\"params\":{\"status\":{}}}\x03", id);
    CHECK(write(s, reply, rn) == rn);
    pump(k, 2);
    CHECK(replies == 1 && last_ok == 1 && notifies == 1);

    /* timeout */
    kl_call(k, "info", NULL, on_reply, NULL, 100, 10);
    pump(k, 200);
    CHECK(replies == 2 && last_ok == 0);

    /* pending call fails on disconnect, then reconnect after 2 s */
    kl_call(k, "info", NULL, on_reply, NULL, 0, 300);
    close(s);
    pump(k, 400);
    CHECK(disconnects == 1 && replies == 3 && !kl_connected(k));
    pump(k, 1000);
    CHECK(connects == 1);                          /* too early */
    pump(k, 2500);
    CHECK(connects == 2);
    kl_destroy(k);
    close(ls);
    unlink(path);
    CHECK_DONE();
}
