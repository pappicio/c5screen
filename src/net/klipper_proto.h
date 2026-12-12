/* klipper_proto.h: Klipper API server framing (JSON objects ended by 0x03). */
#ifndef KLIPPER_PROTO_H
#define KLIPPER_PROTO_H
#include "util/buf.h"
#include "cjson/cJSON.h"
int   kp_next(buf_t *in, char **out);
char *kp_encode(int id, const char *method, cJSON *params);
#endif
