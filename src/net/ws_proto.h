/* ws_proto.h: websocket (RFC 6455) framing and handshake helpers. */
#ifndef WS_PROTO_H
#define WS_PROTO_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
enum { WS_CONT = 0, WS_TEXT = 1, WS_BIN = 2, WS_CLOSE = 8, WS_PING = 9, WS_PONG = 10 };
typedef struct { int opcode; bool fin; uint8_t *payload; size_t len; size_t frame_len; } ws_frame_t;
/* 1 parsed (unmasks in place if masked), 0 need more, -1 bad */
int ws_parse(uint8_t *buf, size_t len, ws_frame_t *f);
/* out must hold len + 14 */
size_t ws_encode(uint8_t *out, int opcode, const void *payload, size_t len, const uint8_t mask[4]);
int ws_handshake_request(char *out, size_t cap, const char *host, int port, const char *path, const char *key);
/* >0 header length (101 seen), 0 need more, -1 refused */
int ws_handshake_response(const char *buf, size_t len);
void ws_make_key(char out[25]);
#endif
