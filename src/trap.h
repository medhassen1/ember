#ifndef EMBER_TRAP_H
#define EMBER_TRAP_H

#include <signal.h>

#include "shell.h"

/* Set by the signal handler whenever a trapped signal arrives. */
extern volatile sig_atomic_t trap_pending;

/* The `trap` builtin. */
int cmd_trap(Shell *sh, int argc, char **argv);

/* Run the commands of any trapped signals that have arrived. The value of $?
 * is preserved across them. Does nothing while a trap is already running. */
void trap_run_pending(Shell *sh);

/* Run the EXIT trap once, as the shell is about to leave with `status`.
 * Returns the status to exit with (a trap that calls `exit N` overrides it). */
int trap_run_exit(Shell *sh, int status);

/* In a forked subshell: forget caught traps (ignored signals stay ignored). */
void trap_reset_in_child(Shell *sh);

#endif
