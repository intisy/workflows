#ifndef NEUTRAL_SAY_H
#define NEUTRAL_SAY_H

#include "text.h"

/**
 * Writes one line to the errors, or to the output for `tell`. Paths and texts of strangers stand in it, so it begins with a
 * word of its own and holds no byte below a blank: a runner would take a line that begins with `::` as a command.
 */
void say(const char *format, ...);
void tell(const char *format, ...);

/** Puts a `?` for every byte below a blank, and where `##[` begins, which starts a command of a runner anywhere in a line. */
void say_cleaned(char *line);

/** The text of a format; the caller frees it. */
char *text_formatted(const char *format, ...);

#endif
