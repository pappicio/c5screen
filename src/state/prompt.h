/* prompt.h: parser for Klipper's "// action:prompt_*" G-code response lines. */
#ifndef PROMPT_H
#define PROMPT_H
#include <stdbool.h>

#define PROMPT_MAX_TEXT 6
#define PROMPT_MAX_BTN 8
typedef struct { char label[48]; char gcode[160]; char style[12]; bool footer; } prompt_btn_t;
typedef struct { bool active; char title[96]; int n_text; char text[PROMPT_MAX_TEXT][160];
                 int n_btn; prompt_btn_t btn[PROMPT_MAX_BTN]; } prompt_t;
enum { PROMPT_NONE, PROMPT_SHOW, PROMPT_END };
int prompt_feed(prompt_t *p, const char *line);  /* one gcode response line */
#endif
