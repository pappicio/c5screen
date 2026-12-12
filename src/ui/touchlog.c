/* touchlog.c: in read-only mode, log every press/click with its screen point and target,
 * so touch orientation and accuracy can be checked from the log after a session. */
#include "touchlog.h"
#include "util/log.h"

static const char *target_text(lv_obj_t *o) {
    for (int depth = 0; o && depth < 3; depth++, o = lv_obj_get_parent(o)) {
        if (lv_obj_check_type(o, &lv_label_class)) return lv_label_get_text(o);
        for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) {
            lv_obj_t *c = lv_obj_get_child(o, (int32_t)i);
            if (lv_obj_check_type(c, &lv_label_class)) return lv_label_get_text(c);
        }
    }
    return "";
}

static void on_indev(lv_event_t *e) {
    lv_indev_t *indev = lv_event_get_target(e);
    lv_obj_t *obj = lv_event_get_param(e);
    lv_point_t pt;
    lv_indev_get_point(indev, &pt);
    const char *what = lv_event_get_code(e) == LV_EVENT_PRESSED ? "press" : "click";
    if (obj && lv_obj_check_type(obj, &lv_buttonmatrix_class)) {
        uint32_t b = lv_buttonmatrix_get_selected_button(obj);
        const char *t = b == LV_BUTTONMATRIX_BUTTON_NONE ? NULL : lv_buttonmatrix_get_button_text(obj, b);
        LOGI("touch %s at %d,%d on buttonmatrix \"%s\"", what, (int)pt.x, (int)pt.y, t ? t : "");
    } else {
        LOGI("touch %s at %d,%d on \"%s\"", what, (int)pt.x, (int)pt.y, obj ? target_text(obj) : "(nothing)");
    }
}

void touchlog_init(void) {
    for (lv_indev_t *i = lv_indev_get_next(NULL); i; i = lv_indev_get_next(i)) {
        lv_indev_add_event_cb(i, on_indev, LV_EVENT_PRESSED, NULL);
        lv_indev_add_event_cb(i, on_indev, LV_EVENT_CLICKED, NULL);
    }
}
