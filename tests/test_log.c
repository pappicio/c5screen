#include "check.h"
#include "../src/util/log.h"
#include <stdio.h>
#include <sys/stat.h>

int main(void) {
    const char *p = "/tmp/c5screen-test.log";
    char p1[64];
    snprintf(p1, sizeof p1, "%s.1", p);
    remove(p); remove(p1);
    log_open(p, 1000);
    for (int i = 0; i < 100; i++) LOGI("line %d with some padding text", i);
    struct stat st;
    CHECK(stat(p, &st) == 0 && st.st_size <= 1000);
    CHECK(stat(p1, &st) == 0);      /* rotated once */
    log_open(NULL, 0);
    remove(p); remove(p1);
    CHECK_DONE();
}
