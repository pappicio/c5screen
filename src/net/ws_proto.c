#include "ws_proto.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

int ws_parse(uint8_t *b, size_t len, ws_frame_t *f) {
    if (len < 2) return 0;
    f->fin = b[0] & 0x80;
    f->opcode = b[0] & 0x0f;
    bool masked = b[1] & 0x80;
    uint64_t pl = b[1] & 0x7f;
    size_t h = 2;
    if (pl == 126) { if (len < 4) return 0; pl = ((uint64_t)b[2] << 8) | b[3]; h = 4; }
    else if (pl == 127) {
        if (len < 10) return 0;
        pl = 0;
        for (int i = 0; i < 8; i++) pl = (pl << 8) | b[2 + i];
        h = 10;
        if (pl > (4u << 20)) return -1;             /* refuse frames over 4 MB */
    }
    uint8_t *mask = NULL;
    if (masked) { if (len < h + 4) return 0; mask = b + h; h += 4; }
    if (len < h + pl) return 0;
    f->payload = b + h;
    f->len = (size_t)pl;
    f->frame_len = h + (size_t)pl;
    if (mask) for (size_t i = 0; i < f->len; i++) f->payload[i] ^= mask[i & 3];
    return 1;
}

size_t ws_encode(uint8_t *out, int opcode, const void *payload, size_t len, const uint8_t mask[4]) {
    size_t h = 0;
    out[h++] = (uint8_t)(0x80 | opcode);
    if (len < 126) out[h++] = (uint8_t)(0x80 | len);
    else if (len < 65536) { out[h++] = 0x80 | 126; out[h++] = (uint8_t)(len >> 8); out[h++] = (uint8_t)len; }
    else { out[h++] = 0x80 | 127; for (int i = 7; i >= 0; i--) out[h++] = (uint8_t)((uint64_t)len >> (8 * i)); }
    memcpy(out + h, mask, 4);
    h += 4;
    const uint8_t *p = payload;
    for (size_t i = 0; i < len; i++) out[h + i] = p[i] ^ mask[i & 3];
    return h + len;
}

int ws_handshake_request(char *out, size_t cap, const char *host, int port, const char *path, const char *key) {
    return snprintf(out, cap, "GET %s HTTP/1.1\r\nHost: %s:%d\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                    "Sec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\n\r\n", path, host, port, key);
}

int ws_handshake_response(const char *buf, size_t len) {
    const char *end = NULL;
    for (size_t i = 0; i + 3 < len; i++)
        if (!memcmp(buf + i, "\r\n\r\n", 4)) { end = buf + i + 4; break; }
    if (!end) return 0;
    if (len < 12 || memcmp(buf, "HTTP/1.1 101", 12)) return -1;
    return (int)(end - buf);
}

void ws_make_key(char out[25]) {
    static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint8_t r[16];
    FILE *f = fopen("/dev/urandom", "rb");
    if (!f || fread(r, 1, 16, f) != 16) { srand((unsigned)time(NULL)); for (int i = 0; i < 16; i++) r[i] = (uint8_t)rand(); }
    if (f) fclose(f);
    int o = 0;
    for (int i = 0; i < 15; i += 3) {
        uint32_t v = ((uint32_t)r[i] << 16) | ((uint32_t)r[i + 1] << 8) | r[i + 2];
        out[o++] = b64[(v >> 18) & 63]; out[o++] = b64[(v >> 12) & 63];
        out[o++] = b64[(v >> 6) & 63];  out[o++] = b64[v & 63];
    }
    uint32_t v = (uint32_t)r[15] << 16;
    out[o++] = b64[(v >> 18) & 63]; out[o++] = b64[(v >> 12) & 63];
    out[o++] = '='; out[o++] = '=';
    out[o] = 0;
}
