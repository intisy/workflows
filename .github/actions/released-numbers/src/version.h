#ifndef RELEASED_NUMBERS_VERSION_H
#define RELEASED_NUMBERS_VERSION_H

#include <stddef.h>

typedef struct {
    unsigned long parts[3];
} version;

/** Reads `MAJOR.MINOR.PATCH` and nothing after it, no part with a zero before it; 0 for any other text. */
int version_read(const char *written, version *into);

/** Below, at or above 0 as the first is below, equal to or above the second. */
int version_compared(const version *first, const version *second);

/** Where a number stands in a file: its first byte and its length. */
typedef struct {
    size_t at;
    size_t length;
} number_place;

typedef enum { NUMBER_FOUND, NUMBER_MISSING, NUMBER_TWICE } number_outcome;

/**
 * Finds the number behind `before`, which begins a line of `bytes` but for blanks; blanks and one quote may stand
 * between the two.
 */
number_outcome number_find(const char *bytes, const char *before, number_place *into);

#endif
