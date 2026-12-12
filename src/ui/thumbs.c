/* thumbs.c: PNG thumbnails from Moonraker, cached (2 MB of PNG bytes) with reference counts,
 * so an entry in use by an lv_image is never freed. HTTP fetches are queued and thumbs_tick()
 * performs at most one per main-loop iteration, so a list of thumbnails never blocks in a burst. */
#include "thumbs.h"
#include "lvgl/src/misc/cache/instance/lv_image_cache.h"
#include "app/link.h"
#include "net/http_get.h"
#include "util/log.h"
#include "util/urlenc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CACHE_BYTES (2u << 20)
#define URL_MAX 1024
typedef struct entry { char url[URL_MAX]; lv_image_dsc_t dsc; int refs; uint32_t used; struct entry *next; } entry_t;
static entry_t *cache;
static size_t cache_bytes;
static uint32_t clock_;

typedef struct req { lv_obj_t *img; char path[256]; int max_w; struct req *next; } req_t;
static req_t *pending;        /* metadata lookups in flight; img is NULLed if the image dies first */

typedef struct job { lv_obj_t *img; struct job *next; char url[]; } job_t;
static job_t *jobs, **jobs_tail = &jobs;   /* FIFO of fetches; img NULLed when dead or superseded */

static void cancel(lv_obj_t *img) {
    for (req_t *q = pending; q; q = q->next) if (q->img == img) q->img = NULL;
    for (job_t *j = jobs; j; j = j->next) if (j->img == img) j->img = NULL;
}

static void evict(void) {
    while (cache_bytes > CACHE_BYTES) {
        entry_t **victim = NULL;
        for (entry_t **e = &cache; *e; e = &(*e)->next)
            if (!(*e)->refs && (!victim || (*e)->used < (*victim)->used)) victim = e;
        if (!victim) return;
        entry_t *v = *victim;
        *victim = v->next;
        lv_image_cache_drop(&v->dsc);
        cache_bytes -= v->dsc.data_size;
        free((void *)v->dsc.data);
        free(v);
    }
}

static entry_t *lookup(const char *url) {
    for (entry_t *e = cache; e; e = e->next) if (!strcmp(e->url, url)) { e->used = ++clock_; return e; }
    return NULL;
}

static entry_t *fetch(const char *url) {
    entry_t *hit = lookup(url);
    if (hit) return hit;
    buf_t body = {0};
    const config_t *c = link_config();
    int st = http_get(c->moonraker_host, c->moonraker_port, url, &body, 2000);
    if (st != 200 || body.len < 8 || memcmp(body.data, "\x89PNG", 4)) { buf_free(&body); LOGW("thumb %s: %d", url, st); return NULL; }
    entry_t *e = calloc(1, sizeof *e);
    snprintf(e->url, sizeof e->url, "%s", url);
    e->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    e->dsc.header.cf = LV_COLOR_FORMAT_RAW;
    e->dsc.data = (const uint8_t *)body.data;     /* ownership moves to the cache */
    e->dsc.data_size = (uint32_t)body.len;
    e->used = ++clock_;
    e->next = cache;
    cache = e;
    cache_bytes += body.len;
    e->refs++;                                    /* keep it alive across evict() */
    evict();
    e->refs--;
    return e;
}

static void unref_img(lv_obj_t *img) {
    entry_t *old = lv_obj_get_user_data(img);
    if (old) old->refs--;
    lv_obj_set_user_data(img, NULL);
}
static void on_img_delete(lv_event_t *e) {
    lv_obj_t *img = lv_event_get_target(e);
    unref_img(img);
    cancel(img);
}

static void hook(lv_obj_t *img) {
    lv_obj_remove_event_cb(img, on_img_delete);             /* hook the delete event once */
    lv_obj_add_event_cb(img, on_img_delete, LV_EVENT_DELETE, NULL);
}

static void attach(lv_obj_t *img, entry_t *e) {
    hook(img);
    unref_img(img);
    if (!e) { lv_image_set_src(img, NULL); return; }
    e->refs++;
    lv_obj_set_user_data(img, e);
    lv_image_set_src(img, &e->dsc);
}

static int item_width(const cJSON *t) {
    const cJSON *w = cJSON_GetObjectItemCaseSensitive(t, "width");
    return cJSON_IsNumber(w) ? w->valueint : 0;
}

void thumbs_set_from_metadata(lv_obj_t *img, const char *path, const cJSON *md, int max_w) {
    const cJSON *t, *best = NULL, *smallest = NULL;
    cJSON_ArrayForEach(t, cJSON_GetObjectItemCaseSensitive(md, "thumbnails")) {
        int w = item_width(t);
        if (w <= max_w && w > (best ? item_width(best) : 0)) best = t;
        if (w > 0 && (!smallest || w < item_width(smallest))) smallest = t;
    }
    int scale = LV_SCALE_NONE;
    if (!best && smallest) {                                /* only large ones: use the smallest, scaled down */
        best = smallest;
        int target = max_w, ow = (int)lv_obj_get_style_width(img, LV_PART_MAIN);
        if (ow > 0 && ow < target) target = ow;             /* fit the image object */
        scale = 256 * target / item_width(best);
        if (scale < 1) scale = 1;
    }
    lv_image_set_scale(img, (uint32_t)scale);
    const cJSON *rel = cJSON_GetObjectItemCaseSensitive(best, "relative_path");
    if (!cJSON_IsString(rel)) { attach(img, NULL); return; }
    char dir[256], raw[640], url[1024];
    snprintf(dir, sizeof dir, "%s", path);
    char *slash = strrchr(dir, '/');
    if (slash) slash[1] = 0; else dir[0] = 0;
    snprintf(raw, sizeof raw, "/server/files/gcodes/%s%s", dir, rel->valuestring);
    url_path_encode(raw, url, sizeof url);
    for (job_t *j = jobs; j; j = j->next) if (j->img == img) j->img = NULL;   /* superseded */
    entry_t *hit = lookup(url);
    if (hit) { attach(img, hit); return; }
    attach(img, NULL);                                      /* blank until the fetch lands */
    size_t n = strlen(url);
    if (n >= URL_MAX) { LOGW("thumb url too long"); return; }
    job_t *j = malloc(sizeof *j + n + 1);
    if (!j) return;
    j->img = img; j->next = NULL;
    memcpy(j->url, url, n + 1);
    *jobs_tail = j; jobs_tail = &j->next;
}

void thumbs_tick(void) {
    while (jobs) {
        job_t *j = jobs;
        jobs = j->next;
        if (!jobs) jobs_tail = &jobs;
        lv_obj_t *img = j->img;
        if (img) attach(img, fetch(j->url));                /* one blocking GET at most */
        free(j);
        if (img) return;
    }
}

static void on_meta(void *ud, bool ok, const cJSON *body) {
    req_t *r = ud;
    for (req_t **p = &pending; *p; p = &(*p)->next) if (*p == r) { *p = r->next; break; }
    if (ok && r->img) thumbs_set_from_metadata(r->img, r->path, body, r->max_w);
    free(r);
}

void thumbs_set(lv_obj_t *img, const char *path, int max_w) {
    hook(img);
    cancel(img);                                            /* drop stale lookups and fetches */
    if (!path || !*path) { attach(img, NULL); return; }
    req_t *r = calloc(1, sizeof *r);
    r->img = img; r->max_w = max_w;
    snprintf(r->path, sizeof r->path, "%s", path);
    r->next = pending; pending = r;
    cJSON *p = cJSON_CreateObject();
    cJSON_AddStringToObject(p, "filename", path);
    if (link_mr_call("server.files.metadata", p, on_meta, r) < 0) {
        pending = r->next; free(r);
    }
}
