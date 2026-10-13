#ifndef EMBER_LINEEDIT_H
#define EMBER_LINEEDIT_H

#include "shell.h"

/* Read one line with editing and history (arrows, Home/End, Ctrl-A/E/K/U/W...).
 * Falls back to plain getline when stdin is not a terminal.
 * Returns an xmalloc'd line without the newline, "" if the user pressed
 * Ctrl-C, or NULL at end of input. */
char *lineedit_read(Shell *sh, const char *prompt);

#endif
