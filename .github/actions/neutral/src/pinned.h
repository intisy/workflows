#ifndef NEUTRAL_PINNED_H
#define NEUTRAL_PINNED_H

#include "foreign.h"
#include "lists.h"
#include "offers.h"

/** @file The other core repos a repo.json pins, and what they offer at the pinned commits. */

typedef struct {
    const layered_repo *core;
    char *commit;
} pin;

typedef struct {
    pin *items;
    size_t count;
} pin_list;

/**
 * The core repos but `self` that `dependencies` names, each with its one commit, as the file writes it. One named twice is left
 * out, and a repo.json that is no sound JSON pins none.
 */
pin_list pins_of(const char *repo_json, const decision_lists *lists, const layered_repo *self);
int pins_are_same(const pin_list *first, const pin_list *second);
void pins_release(pin_list *released);

/** What a core repo offered at a commit one of its long-lived branches holds. */
typedef struct {
    char *commit;
    int is_read;
    offer_set offers;
} pinned_commit;

enum { LONG_LIVED = 2 };

typedef struct {
    const layered_repo *core;
    foreign_repo repo;
    int is_known;
    /** Of its development and of its main all commits, and what the tip offers. */
    text_list histories[LONG_LIVED];
    offer_set tips[LONG_LIVED];
    pinned_commit *commits;
    size_t commit_count;
} pinned_repo;

/** Each repo and each commit is fetched once, when somebody first needs to know. */
typedef struct {
    pinned_repo **items;
    size_t count;
} pinned_list;

void pinned_release(pinned_list *released);

typedef enum { PINNED_OFFERS, PINNED_OFFERS_NOT, PINNED_UNKNOWN } pinned_answer;

/** Where the pinned repos come from and go to. */
typedef struct {
    const decision_lists *lists;
    const char *server;
    const char *work;
    pinned_list *known;
} pinned_source;

/**
 * Whether a text of the pinned repo offers the contract with that revision at the pinned commit, which its development or its
 * main holds. With `is_at_tip` the tip of that branch has to offer all of it still, since a check judges the tip alone and
 * what a branch only passed through may never have been judged.
 *
 * `why` takes what to say of it, for the caller to free.
 */
pinned_answer pinned_offers(const pinned_source *source, const pin *held, const char *id, const char *revision, int is_at_tip, char **why);

#endif
