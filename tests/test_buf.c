#include "check.h"
#include "../src/util/buf.h"

int main(void) {
    buf_t b = {0};
    CHECK(buf_append(&b, "hello", 5) == 0);
    CHECK(b.len == 5);
    CHECK_STR(b.data, "hello");          /* always NUL-terminated */
    CHECK(buf_append(&b, " world", 6) == 0);
    CHECK_STR(b.data, "hello world");
    buf_consume(&b, 6);
    CHECK_STR(b.data, "world");
    CHECK(b.len == 5);
    buf_consume(&b, 99);
    CHECK(b.len == 0);
    CHECK_STR(b.data, "");
    char big[10000];
    memset(big, 'x', sizeof big);
    CHECK(buf_append(&b, big, sizeof big) == 0);
    CHECK(b.len == sizeof big && b.cap > sizeof big);
    buf_free(&b);
    CHECK(b.data == NULL && b.len == 0 && b.cap == 0);
    CHECK_DONE();
}
