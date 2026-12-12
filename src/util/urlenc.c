#include "urlenc.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>

void url_path_encode(const char *in, char *out, size_t cap) {
    size_t o = 0;
    for (; *in && o + 4 < cap; in++) {
        unsigned char c = (unsigned char)*in;
        if (isalnum(c) || strchr("-._~/", c)) out[o++] = (char)c;
        else o += (size_t)snprintf(out + o, cap - o, "%%%02X", c);
    }
    out[o] = 0;
}
