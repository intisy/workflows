#ifndef NEUTRAL_ANSWERED_H
#define NEUTRAL_ANSWERED_H

#include "offers.h"
#include "pinned.h"

/**
 * @file Ids a library.json serves although another core repo offers them. Such a repo answers a contract and offers none, so
 * nobody is asked for it here: the other repo had to name its users.
 */

/** Two states of a repo: what each offers, and what its repo.json pins. */
typedef struct {
    offer_set *before;
    offer_set *now;
    pin_list pins_before;
    pin_list pins_now;
} two_states;

/** Whether an id only library.json stated before stands otherwise now, so that `answered_set_aside` may find it new. */
int answered_may_change(const two_states *states);

/**
 * Takes the answered ids out of both states, so that one is offered anew as soon as it is no longer answered. An id that is
 * served as it was stays in both while no pin that told of it is gone. Answers 0, saying why, when nobody can tell whether one
 * was answered before.
 */
int answered_set_aside(const two_states *states, const pinned_source *source);

#endif
