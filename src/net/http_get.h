/* http_get.h: tiny blocking HTTP/1.1 GET (thumbnails). */
#ifndef HTTP_GET_H
#define HTTP_GET_H
#include <stddef.h>
#include "util/buf.h"
/* 1 complete, 0 need more, -1 bad */
/* content_length (optional, may be NULL) is set to -1 when the header is absent */
int http_parse_head(const char *buf, size_t len, int *status, size_t *body_off, long *content_length);
/* HTTP status, or -1 */
int http_get(const char *host, int port, const char *path, buf_t *body, int timeout_ms);
#endif
