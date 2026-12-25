#ifndef NEUTRAL_CORE_SURFACE_H
#define NEUTRAL_CORE_SURFACE_H

#include "lists.h"

/**
 * Judges what the whole checkout offers against what the commit `base` offered, so that nothing moved, renamed as a
 * whole or described in another form counts as new. Prints each offer that is new and that no answer names two users
 * for.
 *
 * @return How many there are, or -1 when git does not tell what one of the two holds.
 */
long surface_judge(const char *repository, const char *base, const decision_lists *lists, const layered_repo *self);

#endif
