#include "bridge.h"
#include "widgets.h"

/* 9.6 deprecates lv_subject_init_*; the API contract needs static subjects, so init in place. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"

lv_subject_t pr_subj[PRB_COUNT];
lv_subject_t mr_subj;

void bridge_init(void) {
    for (int i = 0; i < PRB_COUNT; i++) lv_subject_init_int(&pr_subj[i], 0);
    lv_subject_init_int(&mr_subj, 0);
}

static void changed(unsigned mask) {
    for (int i = 0; i < PRB_COUNT; i++)
        if (mask & PR_BIT(i)) lv_subject_set_int(&pr_subj[i], lv_subject_get_int(&pr_subj[i]) + 1);
}
static void moonraker(bool up) { lv_subject_set_int(&mr_subj, up); }

link_hooks_t bridge_hooks(void) { return (link_hooks_t){ changed, ui_error, ui_prompt, moonraker }; }
#pragma GCC diagnostic pop
