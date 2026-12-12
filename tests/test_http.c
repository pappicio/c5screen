#include "check.h"
#include "../src/net/http_get.h"

int main(void) {
    int st; size_t off; long cl;
    const char *r = "HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\nabc";
    CHECK(http_parse_head(r, strlen(r), &st, &off, &cl) == 1);
    CHECK(cl == 3);
    CHECK(st == 200 && !strcmp(r + off, "abc"));
    CHECK(http_parse_head("HTTP/1.1 200 OK\r\n", 17, &st, &off, &cl) == 0);
    CHECK(http_parse_head("garbage\r\n\r\n", 11, &st, &off, &cl) == -1);
    const char *r2 = "HTTP/1.1 200 OK\r\nX: y\r\ncontent-LENGTH: 12\r\n\r\n";
    CHECK(http_parse_head(r2, strlen(r2), &st, &off, &cl) == 1 && cl == 12);
    const char *r3 = "HTTP/1.1 200 OK\r\nX: y\r\n\r\nabc";
    CHECK(http_parse_head(r3, strlen(r3), &st, &off, &cl) == 1 && cl == -1);
    CHECK(http_parse_head(r3, strlen(r3), &st, &off, NULL) == 1);
    buf_t b = {0};
    CHECK(http_get("127.0.0.1", 1, "/x", &b, 200) == -1);   /* nothing listens on port 1 */
    buf_free(&b);
    CHECK_DONE();
}
