#ifndef APEX_SHELL_H
#define APEX_SHELL_H
#include "types.h"

void shell_run(void);
/* Run a single command line; returns when it finishes. */
int  shell_exec_line(const char *line);

#endif
