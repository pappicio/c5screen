#include "check.h"
#include "../src/state/prompt.h"

int main(void) {
    prompt_t p = {0};
    CHECK(prompt_feed(&p, "echo: hello") == PROMPT_NONE);
    CHECK(prompt_feed(&p, "// action:prompt_begin Filament loaded?") == PROMPT_NONE);
    CHECK_STR(p.title, "Filament loaded?");
    prompt_feed(&p, "// action:prompt_text Did filament come out of the nozzle?");
    prompt_feed(&p, "// action:prompt_button_group_start");
    prompt_feed(&p, "// action:prompt_button No, purge again|C5_PURGE_AGAIN|warning");
    prompt_feed(&p, "// action:prompt_button_group_end");
    prompt_feed(&p, "// action:prompt_footer_button Yes|C5_LOAD_DONE|primary");
    prompt_feed(&p, "// action:prompt_button Plain");
    CHECK(prompt_feed(&p, "// action:prompt_show") == PROMPT_SHOW);
    CHECK(p.active && p.n_text == 1 && p.n_btn == 3);
    CHECK_STR(p.btn[0].label, "No, purge again");
    CHECK_STR(p.btn[0].gcode, "C5_PURGE_AGAIN");
    CHECK_STR(p.btn[0].style, "warning");
    CHECK(!p.btn[0].footer && p.btn[1].footer);
    CHECK_STR(p.btn[2].gcode, "Plain");          /* gcode defaults to the label */
    CHECK(prompt_feed(&p, "// action:prompt_end") == PROMPT_END);
    CHECK(!p.active);
    CHECK(prompt_feed(&p, "// action:prompt_begin Second") == PROMPT_NONE);
    CHECK(p.n_btn == 0 && p.n_text == 0);        /* begin resets */
    CHECK_DONE();
}
