#ifndef RELEASED_NUMBERS_RELEASE_H
#define RELEASED_NUMBERS_RELEASE_H

#include <stddef.h>

/** Judges the last commit of one checkout and prints each program's verdict. */
int release_checked(const char *repository);

/**
 * Judges every checkout a release is made from, before it is built. `last` names a file with a line `<id> <number>` for
 * each program of the release before; it and the records have to say the same.
 */
int release_begun(const char *last, char **repositories, size_t count);

/**
 * Writes a release into the records of the checkouts it was made from. `made` names a file with a line `<id> <number>`
 * for each program it holds, which has to be every recorded one with the number of its checkout; nothing is written
 * otherwise.
 */
int release_recorded(const char *made, char **repositories, size_t count);

#endif
