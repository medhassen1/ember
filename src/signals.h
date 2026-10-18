#ifndef EMBER_SIGNALS_H
#define EMBER_SIGNALS_H

/* Signal number for "INT", "SIGINT" or "2"; -1 if unknown. */
int signal_from_name(const char *name);

/* Name without the SIG prefix ("INT"), or NULL for an unknown number. */
const char *signal_name(int sig);

/* Highest signal number in the table plus one. */
int signal_count(void);

#endif
