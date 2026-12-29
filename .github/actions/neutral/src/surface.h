#ifndef NEUTRAL_SURFACE_H
#define NEUTRAL_SURFACE_H

#include "checkout.h"
#include "lists.h"
#include "offers.h"

/** What the repo offers as a commit holds it; 0 when git does not tell. */
int surface_offers_at(const char *repository, const char *commit, const decision_lists *lists,
                      const layered_repo *self, offer_set *into);

/** What the checkout offers, by its commit or as it stands; 0 when git does not tell. */
int surface_offers_now(const char *repository, checkout_reading reading, const decision_lists *lists, const layered_repo *self,
                       offer_set *into);

/** Whether layers.txt tells any place where the repo offers something. */
int surface_has_place(const decision_lists *lists, const layered_repo *self);

/** Whether it is a header the repo offers the functions of, or stands in a folder `include` as those do. */
int surface_is_public(const decision_lists *lists, const layered_repo *self, const char *path);

/** Whether a file stands in a folder whose texts and declarations are made up for tests, so that it offers nothing. */
int surface_is_made_up(const char *path);

#endif
