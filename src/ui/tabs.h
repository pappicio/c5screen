#ifndef TABS_H
#define TABS_H
#include "lvgl.h"
void home_create(lv_obj_t *parent);
void files_create(lv_obj_t *parent);
void control_create(lv_obj_t *parent);
void tools_create(lv_obj_t *parent);
void dryer_create(lv_obj_t *parent);
void more_create(lv_obj_t *parent);
const char *maint_label(const char *key);   /* human label for a creator5_maintenance item */
#endif
