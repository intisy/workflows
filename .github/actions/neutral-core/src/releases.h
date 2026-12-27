#ifndef NEUTRAL_CORE_RELEASES_H
#define NEUTRAL_CORE_RELEASES_H

#include "offers.h"

/** @file Which release of a table needs no users of its own, as a binding calls it for whoever uses the operation it belongs to. */

/**
 * Fills in what the operation of a header frees and hands out. Its name's parenthesis opens at `opened`, `end` is behind its
 * parameters, and `start` is where the struct's body begins.
 */
void release_read(const char *code, size_t start, size_t opened, size_t end, const char *name, offer *into);

/** Appends the types a header declares, those with a body to `filled` too. */
void release_types(const char *code, offer_set *into);

/**
 * Whether `release` alone of its table frees what `operation` hands out: a type of the library's own whose pointer that answers or
 * fills in, or, in a text of contracts, whatever the text names it for there.
 */
int release_belongs_to(const offer *release, const offer *operation, const offer_set *all);

#endif
