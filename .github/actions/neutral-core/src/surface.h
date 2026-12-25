#ifndef NEUTRAL_CORE_SURFACE_H
#define NEUTRAL_CORE_SURFACE_H

#include "lists.h"

/**
 * Judges what the whole checkout offers against what the commit `base` offered, and prints each offer that is new and
 * for which no answer names two users.
 *
 * @return How many there are, or -1 when git does not tell what one of the two holds.
 */
long surface_judge(const char *repository, const char *base, const decision_lists *lists, const layered_repo *self);

#endif
