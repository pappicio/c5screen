#include "http_get.h"
#include "util/log.h"
#include <arpa/inet.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

int http_parse_head(const char *buf, size_t len, int *status, size_t *body_off, long *content_length) {
    const char *end = NULL;
    for (size_t i = 0; i + 3 < len; i++) if (!memcmp(buf + i, "\r\n\r\n", 4)) { end = buf + i + 4; break; }
    if (!end) return 0;
    if (len < 12 || memcmp(buf, "HTTP/1.", 7)) return -1;
    *status = atoi(buf + 9);
    *body_off = (size_t)(end - buf);
    if (content_length) {
        *content_length = -1;
        for (const char *p = memchr(buf, '\n', (size_t)(end - buf)); p && p + 1 < end; ) {
            p++;
            if ((size_t)(end - p) > 15 && !strncasecmp(p, "content-length:", 15)) { *content_length = atol(p + 15); break; }
            p = memchr(p, '\n', (size_t)(end - p));
        }
    }
    return 1;
}

int http_get(const char *host, int port, const char *path, buf_t *body, int timeout_ms) {
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port) };
    if (inet_pton(AF_INET, host, &a.sin_addr) != 1) return -1;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct timeval tv = { timeout_ms / 1000, (timeout_ms % 1000) * 1000 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    if (connect(fd, (struct sockaddr *)&a, sizeof a) != 0) { close(fd); return -1; }
    char req[1200];
    int n = snprintf(req, sizeof req, "GET %s HTTP/1.1\r\nHost: %s:%d\r\nConnection: close\r\n\r\n", path, host, port);
    if (n <= 0 || n >= (int)sizeof req || write(fd, req, (size_t)n) != n) { close(fd); return -1; }
    buf_t all = {0};
    char tmp[8192];
    ssize_t r;
    while ((r = read(fd, tmp, sizeof tmp)) > 0) {
        if (buf_append(&all, tmp, (size_t)r) || all.len > (1u << 20)) { r = -1; break; }
    }
    close(fd);
    int status = -1;
    size_t off;
    long cl;
    if (r == 0 && http_parse_head(all.data ? all.data : "", all.len, &status, &off, &cl) == 1 &&
        (cl < 0 || (size_t)cl == all.len - off)) {
        if (buf_append(body, all.data + off, all.len - off) != 0) status = -1;
    } else status = -1;
    buf_free(&all);
    return status;
}
