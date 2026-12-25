#ifndef NEUTRAL_CORE_TOTALS_H
#define NEUTRAL_CORE_TOTALS_H

#include "lists.h"

/** Whether each bound answers.txt gives the name is kept: it stands no more often in the files that one covers. */
int totals_are_allowed(const char *repository, const decision_lists *lists, const layered_repo *self,
                       const char *shown);

/**
 * Counts every name in the whole checkout, but for the files an allowance covers by their path, and prints
 * `total <core repo> <times> <name>` for each, to hold the next count against. A name that rose above its count in the
 * file `earlier` is refused, whatever became of the history in between, and so is one that stands more often than such
 * an allowance says. One that `earlier` does not know is new to the list and only counted.
 *
 * @return 0, 1 for a rise, 2 when something could not be counted.
 */
int totals_run(const char *repository, const decision_lists *lists, const char *earlier);

#endif
