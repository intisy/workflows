#ifndef NEUTRAL_CORE_SURFACE_H
#define NEUTRAL_CORE_SURFACE_H

#include "lists.h"
#include "offers.h"

/**
 * Judges what the whole checkout offers against what the commit `base` offered, and prints each offer that is new and
 * for which no answer names two users, its own or those of a function it is used for.
 *
 * @return How many there are, or -1 when git does not tell what one of the two holds.
 */
long surface_judge(const char *repository, const char *base, const decision_lists *lists, const layered_repo *self);

/** What the repo offers as a commit holds it; 0 when git does not tell. */
int surface_offers_at(const char *repository, const char *commit, const decision_lists *lists,
                      const layered_repo *self, offer_set *into);

/** Whether a file stands in a folder whose texts and declarations are made up for tests, so that it offers nothing. */
int surface_is_made_up(const char *path);

#endif
