#include "check.h"
#include "../src/net/ws_proto.h"
#include "../src/util/urlenc.h"

int main(void) {
    uint8_t out[300], m[4] = { 1, 2, 3, 4 };
    size_t n = ws_encode(out, WS_TEXT, "hi", 2, m);
    CHECK(n == 8 && out[0] == 0x81 && out[1] == (0x80 | 2));
    CHECK(out[6] == ('h' ^ 1) && out[7] == ('i' ^ 2));
    ws_frame_t f;
    CHECK(ws_parse(out, n, &f) == 1);          /* masked frames are unmasked in place */
    CHECK(f.opcode == WS_TEXT && f.fin && f.len == 2 && !memcmp(f.payload, "hi", 2) && f.frame_len == 8);

    uint8_t srv[4 + 200];
    srv[0] = 0x81; srv[1] = 126; srv[2] = 0; srv[3] = 200;
    memset(srv + 4, 'a', 200);
    CHECK(ws_parse(srv, 3, &f) == 0);
    CHECK(ws_parse(srv, 100, &f) == 0);
    CHECK(ws_parse(srv, sizeof srv, &f) == 1 && f.len == 200 && f.frame_len == 204);

    /* 64-bit lengths: up to 4 MB waits for more data, anything larger is refused */
    uint8_t big[10] = { 0x81, 127, 0, 0, 0, 0, 0, 0x40, 0, 0 };      /* exactly 4 MB */
    CHECK(ws_parse(big, sizeof big, &f) == 0);
    big[8] = 0; big[9] = 1;                                          /* 4 MB + 1 */
    CHECK(ws_parse(big, sizeof big, &f) == -1);

    char req[512];
    CHECK(ws_handshake_request(req, sizeof req, "127.0.0.1", 7125, "/websocket", "dGhlIHNhbXBsZSBub25jZQ==") > 0);
    CHECK(strstr(req, "GET /websocket HTTP/1.1\r\n") == req);
    CHECK(strstr(req, "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n") != NULL);
    const char *ok = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n\r\n\x81\x00";
    CHECK(ws_handshake_response(ok, strlen(ok)) == (int)(strstr(ok, "\r\n\r\n") - ok + 4));
    CHECK(ws_handshake_response("HTTP/1.1 101 Sw", 15) == 0);
    CHECK(ws_handshake_response("HTTP/1.1 404 No\r\n\r\n", 19) == -1);
    char key[25];
    ws_make_key(key);
    CHECK(strlen(key) == 24 && key[22] == '=' && key[23] == '=');

    char enc[128];
    url_path_encode("my dir/Benchy #1.gcode", enc, sizeof enc);
    CHECK_STR(enc, "my%20dir/Benchy%20%231.gcode");
    CHECK_DONE();
}
