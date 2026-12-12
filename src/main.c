#include "app/link.h"
#include "hal/hal.h"
#include "lvgl.h"
#ifdef C5SCREEN_HOST
#include "hal/host_debug.h"
#endif
#include "ui/bridge.h"
#include "ui/shell.h"
#include "ui/theme.h"
#include "ui/thumbs.h"
#include "ui/touchlog.h"
#include "util/log.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>

static volatile sig_atomic_t stop;
static void on_signal(int s) { (void)s; stop = 1; }

int main(int argc, char **argv) {
    config_t cfg;
    config_defaults(&cfg);
    if (argc > 1) setenv("CONFIG_FILE", argv[1], 1);   /* More > System saves back to the same file */
    const char *cfg_path = getenv("CONFIG_FILE");
    if (cfg_path && config_load(&cfg, cfg_path) != 0) fprintf(stderr, "config %s not readable, using defaults\n", cfg_path);
    const char *log_path = getenv("C5SCREEN_LOG");
#ifdef C5SCREEN_HOST
    log_open(log_path, 512 * 1024);
#else
    log_open(log_path ? log_path : "/tmp/c5screen.log", 512 * 1024);
#endif
    LOGI("c5screen %s starting", C5SCREEN_VERSION);
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    signal(SIGPIPE, SIG_IGN);

    lv_init();
    if (hal_init(&cfg) != 0) { LOGE("no display or touch device"); return 1; }
    theme_init(lv_display_get_default());
    bridge_init();
    link_init(&cfg, bridge_hooks());
    if (link_readonly()) touchlog_init();
    shell_create();
#ifdef C5SCREEN_HOST
    host_debug_init();
#endif
    sleep_init();
    while (!stop) {
        uint32_t wait = lv_timer_handler();
        if (wait > 30) wait = 30;
        link_poll((int)wait);
        sleep_tick();
        thumbs_tick();   /* at most one thumbnail HTTP GET per iteration */
#ifdef C5SCREEN_HOST
        if (host_debug_tick()) break;
#endif
    }
    hal_blank(false);   /* never leave the panel dark for whatever runs next */
    LOGI("c5screen stopping");
    return 0;
}
