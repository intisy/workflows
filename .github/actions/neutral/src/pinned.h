#ifndef NEUTRAL_PINNED_H
#define NEUTRAL_PINNED_H

#include "foreign.h"
#include "lists.h"
#include "offers.h"

/** @file The other repos a repo.json pins, and what they offer at the pinned commits. */

typedef struct {
    char *identity;
    /** Its line in layers.txt; NULL where it has none. */
    const layered_repo *repo;
    char *commit;
} pin;

typedef struct {
    pin *items;
    size_t count;
    /** Whether two readers could take the file for two things, so that it tells no pins at all. */
    int is_unclear;
} pin_list;

/** Whether a letter is written as an escape, behind which a second pin of a repo, or one of a layer above, could hide. */
int pins_hide_letters(const char *repo_json);

/** What `dependencies` names with a commit, but for `self`. A repo.json that names one repo twice is unclear. */
pin_list pins_of(const char *repo_json, const decision_lists *lists, const layered_repo *self);
int pins_hold(const pin_list *pins, const pin *wanted);
void pins_release(pin_list *released);

/** What a repo offered at a commit. */
typedef struct {
    char *commit;
    commit_outcome outcome;
    int is_read;
    offer_set offers;
} pinned_commit;

enum { LONG_LIVED = 2 };

typedef struct {
    const layered_repo *repo;
    foreign_repo fetched;
    int are_branches_asked;
    int are_branches_known;
    /** Of its development and of its main all commits, and what the tip offers. */
    text_list histories[LONG_LIVED];
    offer_set tips[LONG_LIVED];
    pinned_commit *commits;
    size_t commit_count;
} pinned_repo;

/** Each commit, and the branches of each repo, are fetched once, when somebody first needs to know. */
typedef struct {
    pinned_repo **items;
    size_t count;
} pinned_list;

void pinned_release(pinned_list *released);

/** Unknown is what another run may tell, and lost what none will. */
typedef enum { PINNED_OFFERS, PINNED_OFFERS_NOT, PINNED_UNKNOWN, PINNED_LOST } pinned_answer;

/** Where the pinned repos come from and go to. */
typedef struct {
    const decision_lists *lists;
    const char *server;
    const char *work;
    pinned_list *known;
} pinned_source;

/**
 * For a pin of a core repo: whether the one text it has of the contract offers it with that revision at the pinned commit, which its
 * development or its main holds. The tip of that branch has to tell the contract in the same words still, since a check judges
 * the tip alone and what a branch only passed through may never have been judged.
 *
 * `why` takes what to say of it, for the caller to free.
 */
pinned_answer pinned_offers(const pinned_source *source, const pin *held, const char *id, const char *revision, char **why);

/**
 * Whether the pin may have been what answered the contract. A commit tells the same whatever became of its branch and of its
 * line in layers.txt, so it is fetched by its id alone, from repos with other branches too; a repo without a line may have told anything.
 */
pinned_answer pinned_may_have_offered(const pinned_source *source, const pin *held, const char *id, const char *revision, char **why);

#endif
