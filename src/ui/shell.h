#ifndef SHELL_H
#define SHELL_H
enum { TAB_HOME, TAB_FILES, TAB_CONTROL, TAB_TOOLS, TAB_DRYER, TAB_MORE, TAB_COUNT };
void shell_create(void);
void shell_select(int tab);
#endif
