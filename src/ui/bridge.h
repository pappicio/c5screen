#ifndef BRIDGE_H
#define BRIDGE_H
#include "app/link.h"
#include "lvgl.h"
extern lv_subject_t pr_subj[PRB_COUNT];
extern lv_subject_t mr_subj;
void bridge_init(void);
link_hooks_t bridge_hooks(void);
#endif
