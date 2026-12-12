/* host_debug.h: host-only hooks to check the UI without a human (C5SCREEN_HOST builds). */
#ifndef HOST_DEBUG_H
#define HOST_DEBUG_H
void host_debug_init(void);   /* after shell_create: C5SCREEN_TAB */
int  host_debug_tick(void);   /* each loop pass: C5SCREEN_SHOT; returns 1 when the main loop should exit */
#endif
