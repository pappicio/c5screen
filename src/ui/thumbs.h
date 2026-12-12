#ifndef THUMBS_H
#define THUMBS_H
#include "lvgl.h"
#include "cjson/cJSON.h"
void thumbs_set(lv_obj_t *img, const char *gcode_path, int max_w);
void thumbs_set_from_metadata(lv_obj_t *img, const char *gcode_path, const cJSON *metadata, int max_w);
void thumbs_tick(void);   /* main loop: performs at most one queued thumbnail fetch */
#endif
