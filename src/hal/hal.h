#ifndef HAL_H
#define HAL_H
#include <stdbool.h>
#include "util/config.h"
int  hal_init(const config_t *cfg);   /* creates display + pointer input; 0 ok */
void hal_blank(bool off);             /* true = screen off */
void sleep_init(void);
void sleep_tick(void);
#endif
