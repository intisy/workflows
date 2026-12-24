#ifndef NEUTRAL_CORE_TOTALS_H
#define NEUTRAL_CORE_TOTALS_H

#include "lists.h"

/** Counts each name of the list in the whole checkout, new files included; NULL when a file cannot be read. */
size_t *totals_count(const char *repository, const decision_lists *lists, const layered_repo *self);

/**
 * Counts every name in the whole checkout and prints `total <core repo> <times> <name>` for each, to hold the next
 * count against. A name that rose above its count in the file `earlier` is refused, whatever became of the history in
 * between; one that `earlier` does not know is new to the list and only counted.
 *
 * @return 0, 1 for a rise, 2 when something could not be counted.
 */
int totals_run(const char *repository, const decision_lists *lists, const char *earlier);

#endif
