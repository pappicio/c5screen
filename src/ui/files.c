#include "app/link.h"
#include "bridge.h"
#include "shell.h"
#include "strings.h"
#include "tabs.h"
#include "theme.h"
#include "thumbs.h"
#include "widgets.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_ROWS 200
#define THUMB_ROWS 20          /* only the first rows fetch thumbnails */
static lv_obj_t *root, *list, *status, *detail;
static char cwd[256];
static unsigned detail_seq, dir_seq;   /* request tokens: stale replies are dropped */
typedef struct { unsigned seq; char path[256]; } dreq_t;          /* relative to gcodes/, "" = top */

typedef struct { char name[192]; double modified; bool dir; } entry_t;
static int cmp_entry(const void *a, const void *b) {
    const entry_t *x = a, *y = b;
    if (x->dir != y->dir) return x->dir ? -1 : 1;
    return x->modified < y->modified ? 1 : x->modified > y->modified ? -1 : 0;
}

static void load(void);
/* Truncates on overflow (callers pass buffers larger than any path Moonraker returns). */
static void join(char *out, size_t n, const char *name) {
    if (snprintf(out, n, "%s%s%s", cwd, *cwd ? "/" : "", name) < 0) out[0] = 0;
}

static void detail_close(lv_event_t *e) { (void)e; detail_seq++; lv_obj_set_hidden(detail, true); }
static void on_print_start(void *ud, bool ok, const cJSON *res) {
    (void)ud;
    if (ok) { shell_select(TAB_HOME); return; }
    const cJSON *m = cJSON_GetObjectItemCaseSensitive(res, "message");   /* Moonraker's error object */
    ui_error(cJSON_IsString(m) ? m->valuestring : STR_PRINT_FAILED);
}
static void print_click(lv_event_t *e) {
    char *path = lv_event_get_user_data(e);
    detail_seq++;
    lv_obj_set_hidden(detail, true);                       /* before the RPC: a double tap can't send it twice */
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "filename", path);
    if (link_mr_call("printer.print.start", p, on_print_start, NULL) < 0) ui_error(STR_MR_NOT_UP);
}
static void free_ud(lv_event_t *e) { lv_free(lv_event_get_user_data(e)); }

static void on_detail_meta(void *ud, bool ok, const cJSON *md) {
    dreq_t *rq = ud;
    if (rq->seq != detail_seq) { free(rq); return; }       /* user moved on */
    char *path = lv_strdup(rq->path);
    free(rq);
    lv_obj_clean(detail);
    lv_obj_t *img = lv_image_create(detail);
    lv_obj_set_size(img, 300, 300);
    lv_obj_t *col = lv_obj_create(detail);
    lv_obj_remove_style_all(col);
    lv_obj_set_flex_grow(col, 1);
    lv_obj_set_height(col, LV_PCT(100));
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_gap(col, 10, 0);
    const char *base = strrchr(path, '/');
    lv_obj_t *t = ui_label(col, base ? base + 1 : path, font_m, C_TEXT());
    lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(t, LV_PCT(100));
    if (ok) {
        thumbs_set_from_metadata(img, path, md, 300);
        const cJSON *v;
        char d[32];
        if (cJSON_IsNumber(v = cJSON_GetObjectItemCaseSensitive(md, "estimated_time"))) {
            fmt_duration(d, sizeof d, v->valuedouble);
            lv_label_set_text_fmt(ui_label(col, "", font_s, C_MUTED()), STR_EST_TIME, d);
        }
        if (cJSON_IsNumber(v = cJSON_GetObjectItemCaseSensitive(md, "filament_total")))
            lv_label_set_text_fmt(ui_label(col, "", font_s, C_MUTED()), STR_FILAMENT, v->valuedouble / 1000);
        if (cJSON_IsString(v = cJSON_GetObjectItemCaseSensitive(md, "filament_type")))
            lv_label_set_text_fmt(ui_label(col, "", font_s, C_MUTED()), STR_FIL_TYPES, v->valuestring);
    }
    lv_obj_t *r = ui_row(col);
    ui_btn(r, STR_CANCEL, detail_close, NULL);
    lv_obj_t *pb = ui_btn(r, LV_SYMBOL_PLAY " " STR_PRINT, print_click, path);
    lv_obj_add_event_cb(pb, free_ud, LV_EVENT_DELETE, path);      /* path freed with the button */
    lv_obj_set_hidden(detail, false);
}

static void file_click(lv_event_t *e) {
    const char *name = lv_event_get_user_data(e);
    dreq_t *rq = malloc(sizeof *rq);
    rq->seq = ++detail_seq;
    join(rq->path, sizeof rq->path, name);
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "filename", rq->path);
    if (link_mr_call("server.files.metadata", p, on_detail_meta, rq) < 0) { free(rq); ui_error(STR_MR_NOT_UP); }
}
static void dir_click(lv_event_t *e) {
    char next[256];
    join(next, sizeof next, lv_event_get_user_data(e));
    snprintf(cwd, sizeof cwd, "%s", next);
    detail_seq++;
    load();
}
static void up_click(lv_event_t *e) {
    (void)e;
    char *s = strrchr(cwd, '/');
    if (s) *s = 0; else cwd[0] = 0;
    detail_seq++;
    load();
}

static void on_dir(void *ud, bool ok, const cJSON *res) {
    if ((unsigned)(uintptr_t)ud != dir_seq) return;        /* superseded by a newer load */
    lv_obj_clean(list);
    if (!ok) { lv_label_set_text(status, STR_MR_DOWN); return; }
    static entry_t ents[MAX_ROWS];
    int n = 0;
    const cJSON *it;
    cJSON_ArrayForEach(it, cJSON_GetObjectItemCaseSensitive(res, "dirs")) {
        const cJSON *dn = cJSON_GetObjectItemCaseSensitive(it, "dirname");
        if (n < MAX_ROWS && cJSON_IsString(dn) && dn->valuestring[0] != '.') {
            snprintf(ents[n].name, sizeof ents[n].name, "%s", dn->valuestring);
            ents[n].modified = 0; ents[n++].dir = true;
        }
    }
    cJSON_ArrayForEach(it, cJSON_GetObjectItemCaseSensitive(res, "files")) {
        const cJSON *fn = cJSON_GetObjectItemCaseSensitive(it, "filename"), *m = cJSON_GetObjectItemCaseSensitive(it, "modified");
        if (n < MAX_ROWS && cJSON_IsString(fn)) {
            snprintf(ents[n].name, sizeof ents[n].name, "%s", fn->valuestring);
            ents[n].modified = cJSON_IsNumber(m) ? m->valuedouble : 0; ents[n++].dir = false;
        }
    }
    qsort(ents, (size_t)n, sizeof ents[0], cmp_entry);
    lv_label_set_text(status, n ? "" : STR_NO_FILES);
    for (int i = 0; i < n; i++) {
        lv_obj_t *row = lv_button_create(list);
        lv_obj_set_size(row, LV_PCT(100), 64);
        lv_obj_set_style_bg_color(row, C_PANEL(), 0);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_gap(row, 12, 0);
        char *name = lv_strdup(ents[i].name);
        if (ents[i].dir) {
            ui_label(row, LV_SYMBOL_DIRECTORY, font_m, C_ACCENT());
            lv_obj_add_event_cb(row, dir_click, LV_EVENT_CLICKED, name);
        } else {
            lv_obj_t *img = lv_image_create(row);
            lv_obj_set_size(img, 48, 48);
            if (i < THUMB_ROWS) { char path[256]; join(path, sizeof path, name); thumbs_set(img, path, 64); }
            lv_obj_add_event_cb(row, file_click, LV_EVENT_CLICKED, name);
        }
        lv_obj_t *l = ui_label(row, name, font_m, C_TEXT());
        lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
        lv_obj_set_flex_grow(l, 1);
        lv_obj_add_event_cb(row, free_ud, LV_EVENT_DELETE, name);
    }
}

static void load(void) {
    dir_seq++;
    if (!link_mr_up()) { lv_obj_clean(list); lv_label_set_text(status, STR_MR_DOWN); return; }
    lv_label_set_text(status, STR_LOADING);
    char path[300];
    snprintf(path, sizeof path, "gcodes%s%s", *cwd ? "/" : "", cwd);
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "path", path);
    link_mr_call("server.files.get_directory", p, on_dir, (void *)(uintptr_t)dir_seq);
}

static void refresh_click(lv_event_t *e) { (void)e; load(); }
static void mr_changed(lv_observer_t *o, lv_subject_t *s) { (void)o; (void)s; load(); }

void files_create(lv_obj_t *parent) {
    root = parent;
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_gap(parent, 8, 0);
    lv_obj_t *r = ui_row(parent);
    ui_btn(r, LV_SYMBOL_UP " " STR_UP, up_click, NULL);
    ui_btn(r, LV_SYMBOL_REFRESH " " STR_REFRESH, refresh_click, NULL);
    status = ui_label(r, "", font_s, C_MUTED());
    list = lv_obj_create(parent);
    lv_obj_remove_style_all(list);
    lv_obj_set_width(list, LV_PCT(100));
    lv_obj_set_flex_grow(list, 1);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_gap(list, 6, 0);
    lv_obj_set_scrollable(list, true);
    detail = ui_card(parent);
    lv_obj_set_floating(detail, true);
    lv_obj_set_hidden(detail, true);
    lv_obj_set_size(detail, 690, 420);
    lv_obj_set_flex_flow(detail, LV_FLEX_FLOW_ROW);
    lv_obj_align(detail, LV_ALIGN_CENTER, 0, 0);
    lv_subject_add_observer_obj(&mr_subj, mr_changed, list, NULL);
}
