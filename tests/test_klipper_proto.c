#include "check.h"
#include "../src/net/klipper_proto.h"
#include <stdlib.h>

int main(void) {
    buf_t b = {0};
    char *m = NULL;
    buf_append(&b, "{\"a\":1}\x03{\"b\"", 12);
    CHECK(kp_next(&b, &m) == 1);
    CHECK_STR(m, "{\"a\":1}");
    free(m);
    CHECK(kp_next(&b, &m) == 0);        /* partial second message */
    buf_append(&b, ":2}\x03", 4);
    CHECK(kp_next(&b, &m) == 1);
    CHECK_STR(m, "{\"b\":2}");
    free(m);
    CHECK(b.len == 0);

    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "script", "G28");
    char *e = kp_encode(7, "gcode/script", p);   /* consumes p */
    size_t n = strlen(e);
    CHECK(n > 0 && e[n - 1] == 0x03);
    e[n - 1] = 0;
    cJSON *j = cJSON_Parse(e);
    CHECK(cJSON_GetObjectItem(j, "id")->valueint == 7);
    CHECK_STR(cJSON_GetObjectItem(j, "method")->valuestring, "gcode/script");
    CHECK_STR(cJSON_GetObjectItem(cJSON_GetObjectItem(j, "params"), "script")->valuestring, "G28");
    cJSON_Delete(j);
    free(e);

    e = kp_encode(8, "info", NULL);
    CHECK(strstr(e, "params") == NULL);
    free(e);
    buf_free(&b);
    CHECK_DONE();
}
