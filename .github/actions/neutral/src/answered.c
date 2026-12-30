#include "answered.h"

#include <stdlib.h>
#include <string.h>

#include "say.h"

/** The revision of an id library.json serves and no text of the repo tells of, not even one of its tests; NULL for any other. */
static const char *revision_only_served(const offer_set *offers, const char *id) {
    int is_told = offers_contract_told(offers, id) != NULL || list_holds(&offers->made_up, id);
    return is_told ? NULL : offers_revision_served(offers, id);
}

/** Whether the id is served as before; which repo answered it is another question. */
static int is_served_alike(const two_states *states, const char *id) {
    const char *before = revision_only_served(states->before, id);
    const char *now = revision_only_served(states->now, id);
    return before != NULL && now != NULL && strcmp(before, now) == 0;
}

/** A pin that stays answers what it did, as its commit does not change. */
static int stays(const two_states *states, const pin *held) {
    return !states->pins_now.is_unclear && pins_hold(&states->pins_now, held);
}

static int is_a_pin_gone(const two_states *states) {
    int is_gone = states->pins_before.is_unclear;
    for (size_t at = 0; at < states->pins_before.count && !is_gone; at++) {
        is_gone = !stays(states, &states->pins_before.items[at]);
    }
    return is_gone;
}

/** The ids main only serves whose answer may be gone. */
static text_list doubtful_ids(const two_states *states) {
    text_list doubtful = {0};
    int is_gone = is_a_pin_gone(states);
    for (size_t at = 0; at < states->before->declared.count; at++) {
        const char *id = states->before->declared.items[at];
        if (revision_only_served(states->before, id) != NULL && (is_gone || !is_served_alike(states, id)) && !list_holds(&doubtful, id)) {
            list_append(&doubtful, id, strlen(id));
        }
    }
    return doubtful;
}

int answered_may_change(const two_states *states) {
    text_list doubtful = doubtful_ids(states);
    int may_change = doubtful.count > 0;
    list_release(&doubtful);
    return may_change;
}

/** Asks the pins of main whether one of them answered the id, those that stay only where the id is served otherwise now. */
static pinned_answer answer_before(const two_states *states, const pinned_source *source, const char *id, char **said) {
    const pin_list *pins = &states->pins_before;
    int is_alike = is_served_alike(states, id);
    pinned_answer answer = pins->is_unclear ? PINNED_OFFERS : PINNED_OFFERS_NOT;
    *said = text_formatted("its repo.json can be read in two ways");
    for (size_t at = 0; at < pins->count && answer != PINNED_OFFERS; at++) {
        const pin *held = &pins->items[at];
        char *why = NULL;
        if (is_alike && stays(states, held)) {
            continue;
        }
        pinned_answer one = pinned_may_have_offered(source, held, id, revision_only_served(states->before, id), &why);
        if (one != PINNED_OFFERS_NOT) {
            free(*said);
            *said = text_formatted("it pins %s at %.12s, %s", held->repo == NULL ? held->identity : held->repo->place, held->commit, why);
            answer = one;
        }
        free(why);
    }
    return answer;
}

static int forget_answered_before(const two_states *states, const pinned_source *source, const char *id) {
    char *said = NULL;
    pinned_answer answer = answer_before(states, source, id, &said);
    if (answer == PINNED_UNKNOWN) {
        say("nobody can tell whether main only answered '%s': %s. Fix: run this job again, or leave that pin and '%s' as main has "
            "them where the repo is gone for good", id, said, id);
    } else if (answer == PINNED_LOST) {
        say("nobody can tell whether main only answered '%s': %s. Fix: leave that pin and '%s' as main has them, or have that repo "
            "hold the commit again", id, said, id);
    } else if (answer == PINNED_OFFERS) {
        tell("'%s' is judged as if it were new, since main may only have answered it: %s", id, said);
        offers_forget_declared(states->before, id);
    }
    free(said);
    return answer != PINNED_UNKNOWN && answer != PINNED_LOST;
}

/** Says which pinned repo offers the id, or of each why it does not count. */
static int is_answered_now(const two_states *states, const pinned_source *source, const char *id, const char *revision) {
    text_list short_of = {0};
    int is_answered = 0;
    for (size_t at = 0; at < states->pins_now.count && !states->pins_now.is_unclear && !is_answered; at++) {
        const pin *held = &states->pins_now.items[at];
        char *why = NULL;
        if (held->repo == NULL || !held->repo->is_core) {
            continue;
        }
        is_answered = pinned_offers(source, held, id, revision, &why) == PINNED_OFFERS;
        char *said = text_formatted("%s at %.12s, %s", held->repo->place, held->commit, why);
        if (is_answered) {
            tell("'%s' is answered here, not offered: by %s", id, said);
        }
        list_append(&short_of, said, strlen(said));
        free(said);
        free(why);
    }
    if (states->pins_now.is_unclear) {
        tell("'%s' does not count as answered: repo.json can be read in two ways", id);
    }
    for (size_t at = 0; at < short_of.count && !is_answered; at++) {
        tell("'%s' does not count as answered by %s", id, short_of.items[at]);
    }
    list_release(&short_of);
    return is_answered;
}

static void forget_answered_now(const two_states *states, const pinned_source *source) {
    text_list declared = {0};
    for (size_t at = 0; at < states->now->declared.count; at++) {
        const char *id = states->now->declared.items[at];
        if (!offers_have_contract(states->before, id) && !list_holds(&declared, id)) {
            list_append(&declared, id, strlen(id));
        }
    }
    for (size_t at = 0; at < declared.count; at++) {
        const char *id = declared.items[at];
        const char *revision = revision_only_served(states->now, id);
        if (revision != NULL && is_answered_now(states, source, id, revision)) {
            offers_forget_declared(states->now, id);
        } else if (list_holds(&states->now->made_up, id)) {
            tell("'%s' does not count as answered: a folder of tests holds a text of its own for it", id);
        }
    }
    list_release(&declared);
}

int answered_set_aside(const two_states *states, const pinned_source *source) {
    text_list doubtful = doubtful_ids(states);
    int is_known = 1;
    for (size_t at = 0; at < doubtful.count && is_known; at++) {
        is_known = forget_answered_before(states, source, doubtful.items[at]);
    }
    list_release(&doubtful);
    if (is_known) {
        forget_answered_now(states, source);
    }
    return is_known;
}
