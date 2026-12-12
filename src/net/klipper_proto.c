#include "klipper_proto.h"
#include <stdlib.h>
#include <string.h>

int kp_next(buf_t *in, char **out) {
    char *e = in->len ? memchr(in->data, 0x03, in->len) : NULL;
    if (!e) return 0;
    size_t n = (size_t)(e - in->data);
    char *m = malloc(n + 1);
    if (!m) return -1;
    memcpy(m, in->data, n);
    m[n] = 0;
    buf_consume(in, n + 1);
    *out = m;
    return 1;
}

char *kp_encode(int id, const char *method, cJSON *params) {
    cJSON *o = cJSON_CreateObject();
    cJSON_AddNumberToObject(o, "id", id);
    cJSON_AddStringToObject(o, "method", method);
    if (params) cJSON_AddItemToObject(o, "params", params);
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    if (!s) return NULL;
    size_t n = strlen(s);
    char *r = realloc(s, n + 2);
    if (!r) { free(s); return NULL; }
    r[n] = 0x03;
    r[n + 1] = 0;
    return r;
}
