#ifndef NEUTRAL_NOVELTY_H
#define NEUTRAL_NOVELTY_H

#include "offers.h"

typedef struct {
    const char *place;
    const char *key;
} new_offer;

typedef struct {
    new_offer *items;
    size_t count;
} new_offer_list;

/** Something new that nobody is asked for, as it stands in something else that is new. */
typedef struct {
    const char *key;
    /** What it passes with: a contract, or the table, struct or enum a part stands in. */
    const char *carrier;
} carried_offer;

typedef struct {
    carried_offer *items;
    size_t count;
} carried_offer_list;

/**
 * What `now` offers that `before` did not, each once, its texts borrowed from `now`.
 *
 * - A new contract stands for every table, struct and enum in it, a new table for all of its operations.
 * - A table, struct or enum is only renamed where the old one is gone and both have the very same parts, a contract
 *   where the old id is gone and the table, or in library.json the description, is the same one. What is gone stands
 *   for one new thing, not for several.
 * - The structs and enums of a contract that no text described before are not new, since a header does not tell which
 *   contract they belong to.
 * - A function of a contract a text told of before is new even where it is the first.
 *
 * `carried` takes what is new besides, unless it is NULL, so that somebody can say it.
 */
new_offer_list novelty_between(const offer_set *before, const offer_set *now, carried_offer_list *carried);

#endif
