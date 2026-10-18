#ifndef EMBER_LINEEDIT_H
#define EMBER_LINEEDIT_H

#include <signal.h>

#include "shell.h"

/* Read one line with editing and history (arrows, Home/End, Ctrl-A/E/K/U/W...).
 * Falls back to plain getline when stdin is not a terminal.
 * Returns an xmalloc'd line without the newline, "" if the user pressed
 * Ctrl-C, or NULL at end of input. */
/* Set by the SIGWINCH handler so the editor redraws at the new width. */
extern volatile sig_atomic_t lineedit_winch;

char *lineedit_read(Shell *sh, const char *prompt);

#endif
