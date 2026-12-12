/* urlenc.h: percent-encode a URL path. */
#ifndef URLENC_H
#define URLENC_H
#include <stddef.h>
void url_path_encode(const char *in, char *out, size_t cap);
#endif
