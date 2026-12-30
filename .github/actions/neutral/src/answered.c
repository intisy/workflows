#include "answered.h"

#include <stdlib.h>
#include <string.h>

#include "say.h"

/** The revision of an id library.json serves and no text of the repo tells of, not even one of its tests; NULL for any other. */
static const char *revision_only_served(const offer_set *offers, const char *id) {
    int is_told = offers_contract_told(offers, id) != NULL || list_holds(&offers->made_up, id);
    return is_told ? NULL : offers_revision_served(offers, id);
}

static int stands_as_before(const two_states *states, const char *id) {
    const char *before = revision_only_served(states->before, id);
    const char *now = revision_only_served(states->now, id);
    return before != NULL && now != NULL && strcmp(before, now) == 0 && pins_are_same(&states->pins_before, &states->pins_now);
}

/** The ids the state before only served and that stand otherwise now. */
static text_list changed_ids(const two_states *states) {
    text_list changed = {0};
    for (size_t at = 0; at < states->before->declared.count; at++) {
        const char *id = states->before->declared.items[at];
        if (revision_only_served(states->before, id) != NULL && !stands_as_before(states, id) && !list_holds(&changed, id)) {
            list_append(&changed, id, strlen(id));
        }
    }
    return changed;
}

int answered_may_change(const two_states *states) {
    text_list changed = changed_ids(states);
    int may_change = changed.count > 0;
    list_release(&changed);
    return may_change;
}

static int forget_answered_before(const two_states *states, const pinned_source *source, const char *id) {
    const char *revision = revision_only_served(states->before, id);
    pinned_answer answer = PINNED_OFFERS_NOT;
    for (size_t at = 0; at < states->pins_before.count && answer != PINNED_OFFERS; at++) {
        char *why = NULL;
        pinned_answer one = pinned_offers(source, &states->pins_before.items[at], id, revision, 0, &why);
        answer = one == PINNED_OFFERS_NOT ? answer : one;
        free(why);
    }
    if (answer == PINNED_UNKNOWN) {
        say("nobody can tell whether main only answered '%s', since a core repo it pins cannot be fetched. Fix: run this job again", id);
        return 0;
    }
    if (answer == PINNED_OFFERS) {
        offers_forget_declared(states->before, id);
    }
    return 1;
}

/** Says which pinned repo offers the id, or of each why it does not count. */
static int is_answered_now(const two_states *states, const pinned_source *source, const char *id, const char *revision) {
    text_list short_of = {0};
    int is_answered = 0;
    for (size_t at = 0; at < states->pins_now.count && !is_answered; at++) {
        const pin *held = &states->pins_now.items[at];
        char *why = NULL;
        is_answered = pinned_offers(source, held, id, revision, 1, &why) == PINNED_OFFERS;
        char *said = text_formatted("%s at %.12s, %s", held->core->place, held->commit, why);
        if (is_answered) {
            tell("'%s' is answered here, not offered: by %s", id, said);
        }
        list_append(&short_of, said, strlen(said));
        free(said);
        free(why);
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
    text_list changed = changed_ids(states);
    int is_known = 1;
    for (size_t at = 0; at < changed.count && is_known; at++) {
        is_known = forget_answered_before(states, source, changed.items[at]);
    }
    list_release(&changed);
    if (is_known) {
        forget_answered_now(states, source);
    }
    return is_known;
}
