#include "log.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static FILE *log_fp;
static char log_path[256];
static long log_cap;

void log_open(const char *path, long cap_bytes) {
    if (log_fp) fclose(log_fp);
    log_fp = NULL;
    log_cap = cap_bytes;
    if (!path) { log_path[0] = 0; return; }
    snprintf(log_path, sizeof log_path, "%s", path);
    log_fp = fopen(path, "a");
    if (log_fp) fseek(log_fp, 0, SEEK_END);    /* ftell is unreliable in append mode until the first write */
}

void log_write(char level, const char *fmt, ...) {
    char line[512];
    time_t t = time(NULL);
    struct tm tm;
    gmtime_r(&t, &tm);
    int n = snprintf(line, sizeof line, "%04d-%02d-%02dT%02d:%02d:%02dZ %c ",
                     tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, level);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line + n, sizeof line - n, fmt, ap);
    va_end(ap);
    FILE *f = log_fp ? log_fp : stderr;
    /* Rotate first when this line would push a non-empty file past the cap. */
    if (log_fp && log_cap > 0) {
        long pos = ftell(log_fp);
        if (pos > 0 && pos + (long)strlen(line) + 1 > log_cap) {
            char old[270];
            snprintf(old, sizeof old, "%s.1", log_path);
            fclose(log_fp);
            rename(log_path, old);
            log_fp = fopen(log_path, "w");
            f = log_fp ? log_fp : stderr;
        }
    }
    fprintf(f, "%s\n", line);
    fflush(f);
}
