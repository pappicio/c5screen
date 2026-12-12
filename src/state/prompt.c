#include "prompt.h"
#include <stdio.h>
#include <string.h>

/* Copy with deliberate truncation (no -Wformat-truncation noise). */
static void copy_trunc(char *dst, size_t n, const char *src) {
    size_t l = strlen(src);
    if (l >= n) l = n - 1;
    memcpy(dst, src, l);
    dst[l] = 0;
}

static void split_button(prompt_btn_t *b, const char *spec, bool footer) {
    char tmp[256];
    snprintf(tmp, sizeof tmp, "%s", spec);
    char *f[3] = { tmp, NULL, NULL };
    char *bar = strchr(tmp, '|');
    if (bar) { *bar = 0; f[1] = bar + 1; bar = strchr(f[1], '|'); if (bar) { *bar = 0; f[2] = bar + 1; } }
    copy_trunc(b->label, sizeof b->label, f[0]);
    copy_trunc(b->gcode, sizeof b->gcode, f[1] && *f[1] ? f[1] : f[0]);
    copy_trunc(b->style, sizeof b->style, f[2] ? f[2] : "");
    b->footer = footer;
}

int prompt_feed(prompt_t *p, const char *line) {
    static const char key[] = "// action:prompt_";
    if (strncmp(line, key, sizeof key - 1)) return PROMPT_NONE;
    const char *c = line + sizeof key - 1;
#define IS(w) (!strncmp(c, w, sizeof(w) - 1) && (c[sizeof(w) - 1] == ' ' || c[sizeof(w) - 1] == 0))
#define ARG(w) (c[sizeof(w) - 1] ? c + sizeof(w) : "")
    if (IS("begin")) {
        memset(p, 0, sizeof *p);
        snprintf(p->title, sizeof p->title, "%s", ARG("begin"));
    } else if (IS("text")) {
        if (p->n_text < PROMPT_MAX_TEXT) snprintf(p->text[p->n_text++], sizeof p->text[0], "%s", ARG("text"));
    } else if (IS("button")) {
        if (p->n_btn < PROMPT_MAX_BTN) split_button(&p->btn[p->n_btn++], ARG("button"), false);
    } else if (IS("footer_button")) {
        if (p->n_btn < PROMPT_MAX_BTN) split_button(&p->btn[p->n_btn++], ARG("footer_button"), true);
    } else if (IS("show")) {
        p->active = true;
        return PROMPT_SHOW;
    } else if (IS("end")) {
        p->active = false;
        return PROMPT_END;
    }
#undef IS
#undef ARG
    return PROMPT_NONE;
}
