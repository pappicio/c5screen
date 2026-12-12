#include "shell.h"
#include "bridge.h"
#include "strings.h"
#include "tabs.h"
#include "theme.h"
#include "widgets.h"
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>

static lv_obj_t *rail_btn[TAB_COUNT], *page[TAB_COUNT];
static lv_obj_t *st_label, *temps_label, *ip_label, *klippy_panel, *klippy_msg;
static int current = -1;

static const struct { const char *sym, *label; void (*create)(lv_obj_t *); } TABS[TAB_COUNT] = {
    { LV_SYMBOL_HOME, STR_HOME, home_create },     { LV_SYMBOL_DIRECTORY, STR_FILES, files_create },
    { LV_SYMBOL_GPS, STR_CONTROL, control_create }, { LV_SYMBOL_SHUFFLE, STR_TOOLS, tools_create },
    { LV_SYMBOL_TINT, STR_DRYER, dryer_create },   { LV_SYMBOL_BARS, STR_MORE, more_create },
};

void shell_select(int tab) {
    if (tab == current || tab < 0 || tab >= TAB_COUNT) return;
    for (int i = 0; i < TAB_COUNT; i++) {
        lv_obj_set_checked(rail_btn[i], i == tab);
        if (page[i]) lv_obj_set_hidden(page[i], true);
    }
    if (!page[tab]) {                                   /* build tabs on first use */
        page[tab] = lv_obj_create(lv_screen_active());
        lv_obj_remove_style_all(page[tab]);
        lv_obj_set_pos(page[tab], 90, 40);
        lv_obj_set_size(page[tab], 710, 440);
        lv_obj_set_style_pad_all(page[tab], 10, 0);
        TABS[tab].create(page[tab]);
        if (klippy_panel) lv_obj_move_foreground(klippy_panel);   /* keep the Klipper panel on top */
    }
    lv_obj_set_hidden(page[tab], false);
    current = tab;
}

static void rail_click(lv_event_t *e) { shell_select((int)(intptr_t)lv_event_get_user_data(e)); }

static void do_estop(void *ud) { (void)ud; link_klipper_method("emergency_stop"); }
static void estop_click(lv_event_t *e) { (void)e; ui_confirm(STR_ESTOP_ASK, STR_ESTOP, do_estop, NULL); }

static void topbar_update(lv_observer_t *o, lv_subject_t *s) {
    (void)o; (void)s;
    const printer_t *p = link_printer();
    char st[48];
    if (!p->kl_connected) snprintf(st, sizeof st, "%s", STR_DISCONNECTED);
    else if (strcmp(p->klippy_state, "ready")) snprintf(st, sizeof st, "%s", !strcmp(p->klippy_state, "startup") ? STR_STARTING : STR_ERROR);
    else if (!strcmp(p->print_state, "printing")) snprintf(st, sizeof st, STR_PRINTING, (int)(p->progress * 100));
    else if (!strcmp(p->print_state, "paused")) snprintf(st, sizeof st, "%s", STR_PAUSED);
    else snprintf(st, sizeof st, "%s", STR_READY);
    if (link_readonly()) {                     /* make the test mode impossible to miss */
        char ro[64];
        snprintf(ro, sizeof ro, "%s %s", STR_READONLY_TAG, st);
        lv_label_set_text(st_label, ro);
    } else lv_label_set_text(st_label, st);
    char t[96];
    int ai = p->active_tool >= 0 && p->active_tool < PR_MAX_TOOLS ? p->active_tool : 0;
    int n = snprintf(t, sizeof t, STR_TOP_TOOL STR_TOP_BED, ai, p->tool[ai].temp, p->bed.temp);
    if (p->chamber.present && n > 0 && (size_t)n < sizeof t)
        snprintf(t + n, sizeof t - (size_t)n, STR_TOP_CHAMBER, p->chamber.temp);
    lv_label_set_text(temps_label, t);
}

static void klippy_update(lv_observer_t *o, lv_subject_t *s) {
    (void)o; (void)s;
    const printer_t *p = link_printer();
    bool show = !p->kl_connected || strcmp(p->klippy_state, "ready");
    if (show) {
        lv_label_set_text(klippy_msg, !p->kl_connected ? STR_WAITING : p->klippy_message);
        lv_obj_set_hidden(klippy_panel, false);
    } else lv_obj_set_hidden(klippy_panel, true);
}

static void fw_restart(lv_event_t *e) { (void)e; link_klipper_method("gcode/firmware_restart"); }
static void restart(lv_event_t *e) { (void)e; link_klipper_method("gcode/restart"); }

/* first non-loopback IPv4 address, refreshed every 10 s (Wi-Fi can change it) */
static void ip_update(lv_timer_t *t) {
    (void)t;
    struct ifaddrs *ifs, *i;
    char ip[INET_ADDRSTRLEN] = "";
    if (getifaddrs(&ifs) == 0) {
        for (i = ifs; i && !ip[0]; i = i->ifa_next) {
            if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || (i->ifa_flags & IFF_LOOPBACK)) continue;
            inet_ntop(AF_INET, &((struct sockaddr_in *)i->ifa_addr)->sin_addr, ip, sizeof ip);
        }
        freeifaddrs(ifs);
    }
    lv_label_set_text(ip_label, ip[0] ? ip : STR_NO_NETWORK);
}

static void rail_visibility(lv_observer_t *o, lv_subject_t *s) {
    (void)o; (void)s;
    const printer_t *p = link_printer();
    lv_obj_set_hidden(rail_btn[TAB_TOOLS], !p->n_tools && !p->n_lanes);
    lv_obj_set_hidden(rail_btn[TAB_DRYER], !p->dryer_present);
    if ((current == TAB_TOOLS && !p->n_tools && !p->n_lanes) || (current == TAB_DRYER && !p->dryer_present)) shell_select(TAB_HOME);
}

void shell_create(void) {
    lv_obj_t *scr = lv_screen_active();
    lv_obj_t *rail = lv_obj_create(scr);
    lv_obj_remove_style_all(rail);
    lv_obj_set_size(rail, 90, 480);
    lv_obj_set_style_bg_color(rail, C_PANEL(), 0);
    lv_obj_set_style_bg_opa(rail, LV_OPA_COVER, 0);
    lv_obj_set_flex_flow(rail, LV_FLEX_FLOW_COLUMN);
    for (int i = 0; i < TAB_COUNT; i++) {
        lv_obj_t *b = lv_button_create(rail);
        lv_obj_set_size(b, 90, 80);
        lv_obj_set_style_radius(b, 0, 0);
        lv_obj_set_style_bg_color(b, C_PANEL(), 0);
        lv_obj_set_style_bg_color(b, C_PANEL2(), LV_STATE_CHECKED);
        lv_obj_set_style_text_color(b, C_ACCENT(), LV_STATE_CHECKED);
        lv_obj_set_style_shadow_width(b, 0, 0);
        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text_fmt(l, "%s\n%s", TABS[i].sym, TABS[i].label);
        lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_font(l, font_s, 0);
        lv_obj_center(l);
        lv_obj_add_event_cb(b, rail_click, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        rail_btn[i] = b;
    }
    lv_obj_t *top = lv_obj_create(scr);
    lv_obj_remove_style_all(top);
    lv_obj_set_pos(top, 90, 0);
    lv_obj_set_size(top, 710, 40);
    lv_obj_set_style_pad_hor(top, 12, 0);
    st_label = ui_label(top, "", font_m, C_TEXT());
    lv_obj_set_width(st_label, 190);
    lv_label_set_long_mode(st_label, LV_LABEL_LONG_DOT);
    lv_obj_align(st_label, LV_ALIGN_LEFT_MID, 0, 0);
    temps_label = ui_label(top, "", font_s, C_MUTED());
    lv_obj_align(temps_label, LV_ALIGN_LEFT_MID, 196, 0);   /* ~250 px worst case, ends ~x446 */
    ip_label = ui_label(top, "", font_s, C_MUTED());
    lv_obj_align(ip_label, LV_ALIGN_RIGHT_MID, -102, 0);    /* <=15 chars ~115 px, starts ~x470 */
    ip_update(NULL);
    lv_timer_create(ip_update, 10000, NULL);
    lv_obj_t *es = lv_button_create(top);
    lv_obj_set_size(es, 90, 36);
    lv_obj_align(es, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_ext_click_area(es, 12);                       /* 60 px touch target in a 40 px bar */
    lv_obj_set_style_bg_color(es, C_ERR(), 0);
    lv_obj_t *esl = lv_label_create(es);
    lv_label_set_text(esl, LV_SYMBOL_STOP " " STR_ESTOP);
    lv_obj_center(esl);
    lv_obj_add_event_cb(es, estop_click, LV_EVENT_CLICKED, NULL);

    /* full-screen panel while Klipper is down or not ready; the rail stays usable for More */
    klippy_panel = ui_card(scr);
    lv_obj_set_pos(klippy_panel, 90, 40);
    lv_obj_set_size(klippy_panel, 710, 440);
    lv_obj_set_flex_align(klippy_panel, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ui_label(klippy_panel, STR_KLIPPY_TITLE, font_l, C_TEXT());
    klippy_msg = ui_label(klippy_panel, "", font_m, C_MUTED());
    lv_label_set_long_mode(klippy_msg, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(klippy_msg, 600);
    lv_obj_set_style_text_align(klippy_msg, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_t *r = ui_row(klippy_panel);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ui_btn(r, STR_FW_RESTART, fw_restart, NULL);
    ui_btn(r, STR_RESTART, restart, NULL);

    shell_select(TAB_HOME);
    lv_obj_move_foreground(klippy_panel);
    lv_subject_add_observer_obj(&pr_subj[PRB_KLIPPY], topbar_update, st_label, NULL);
    lv_subject_add_observer_obj(&pr_subj[PRB_PRINT], topbar_update, st_label, NULL);
    lv_subject_add_observer_obj(&pr_subj[PRB_TEMPS], topbar_update, st_label, NULL);
    lv_subject_add_observer_obj(&pr_subj[PRB_KLIPPY], klippy_update, klippy_panel, NULL);
    lv_subject_add_observer_obj(&pr_subj[PRB_KLIPPY], rail_visibility, rail, NULL);
    lv_subject_add_observer_obj(&pr_subj[PRB_TOOLS], rail_visibility, rail, NULL);
    lv_subject_add_observer_obj(&pr_subj[PRB_DRYER], rail_visibility, rail, NULL);
}
