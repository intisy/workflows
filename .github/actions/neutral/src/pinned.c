#include "pinned.h"

#include <stdlib.h>
#include <string.h>

#include "json.h"
#include "say.h"
#include "surface.h"

static const char *const BRANCHES[LONG_LIVED] = {"development", "main"};

int pins_hide_letters(const char *repo_json) {
    return strstr(repo_json, "\\u00") != NULL;
}

/** `named` takes every repo the file depends on, with a commit or without. */
static void take_pin(const json_value *dependency, const decision_lists *lists, const layered_repo *self, text_list *named,
                     pin_list *into) {
    const json_value *id = json_member(dependency, "id", JSON_TEXT);
    const json_value *commit = json_member(dependency, "commit", JSON_TEXT);
    if (id == NULL || strcmp(id->written, self->identity) == 0) {
        return;
    }
    into->is_unclear |= list_holds(named, id->written);
    list_append(named, id->written, strlen(id->written));
    if (commit == NULL) {
        return;
    }
    into->items = memory_grown(into->items, into->count + 1, sizeof *into->items);
    into->items[into->count++] = (pin){text_copy(id->written, strlen(id->written)), layers_repo(&lists->layers, id->written),
                                       text_copy(commit->written, strlen(commit->written))};
}

pin_list pins_of(const char *repo_json, const decision_lists *lists, const layered_repo *self) {
    pin_list pins = {0};
    text_list named = {0};
    json_value whole = {0};
    pins.is_unclear = !json_read(repo_json, &whole) || pins_hide_letters(repo_json);
    const json_value *dependencies = pins.is_unclear ? NULL : json_member(&whole, "dependencies", JSON_LIST);
    for (size_t at = 0; dependencies != NULL && at < dependencies->count; at++) {
        take_pin(&dependencies->items[at], lists, self, &named, &pins);
    }
    list_release(&named);
    json_release(&whole);
    return pins;
}

int pins_hold(const pin_list *pins, const pin *wanted) {
    for (size_t at = 0; at < pins->count; at++) {
        if (strcmp(pins->items[at].identity, wanted->identity) == 0 && strcmp(pins->items[at].commit, wanted->commit) == 0) {
            return 1;
        }
    }
    return 0;
}

void pins_release(pin_list *released) {
    for (size_t at = 0; at < released->count; at++) {
        free(released->items[at].identity);
        free(released->items[at].commit);
    }
    free(released->items);
    *released = (pin_list){0};
}

static int read_tips(const pinned_source *source, pinned_repo *into) {
    int is_read = 1;
    for (size_t at = 0; at < LONG_LIVED && is_read; at++) {
        char *tip = text_joined("refs/heads", "/", BRANCHES[at]);
        is_read = !foreign_has(&into->fetched, tip) ||
                  surface_offers_at(into->fetched.folder, tip, source->lists, into->repo, &into->tips[at]);
        free(tip);
    }
    return is_read;
}

static pinned_repo *repo_of(const pinned_source *source, const layered_repo *wanted) {
    pinned_list *known = source->known;
    for (size_t at = 0; at < known->count; at++) {
        if (known->items[at]->repo == wanted) {
            return known->items[at];
        }
    }
    char *work = text_joined(source->work, "/", "pinned");
    pinned_repo *added = memory_grown(NULL, 1, sizeof *added);
    *added = (pinned_repo){.repo = wanted, .fetched = foreign_named(source->server, wanted->place, work, known->count)};
    known->items = memory_grown(known->items, known->count + 1, sizeof *known->items);
    known->items[known->count++] = added;
    free(work);
    return added;
}

static int branches_known(const pinned_source *source, pinned_repo *repo) {
    if (!repo->are_branches_asked) {
        repo->are_branches_asked = 1;
        foreign_fetch(&repo->fetched, 1, 1);
        repo->are_branches_known = repo->fetched.is_fetched &&
                                   foreign_histories(&repo->fetched, &repo->histories[0], &repo->histories[1]) && read_tips(source, repo);
    }
    return repo->are_branches_known;
}

static const pinned_commit *commit_of(const pinned_source *source, pinned_repo *repo, const char *commit) {
    for (size_t at = 0; at < repo->commit_count; at++) {
        if (strcmp(repo->commits[at].commit, commit) == 0) {
            return &repo->commits[at];
        }
    }
    repo->commits = memory_grown(repo->commits, repo->commit_count + 1, sizeof *repo->commits);
    pinned_commit *added = &repo->commits[repo->commit_count++];
    *added = (pinned_commit){.commit = text_copy(commit, strlen(commit))};
    added->outcome = foreign_fetch_commit(&repo->fetched, commit);
    added->is_read = added->outcome == COMMIT_FETCHED &&
                     surface_offers_at(repo->fetched.folder, commit, source->lists, repo->repo, &added->offers);
    return added;
}

void pinned_release(pinned_list *released) {
    for (size_t at = 0; at < released->count; at++) {
        pinned_repo *repo = released->items[at];
        for (size_t commit = 0; commit < repo->commit_count; commit++) {
            free(repo->commits[commit].commit);
            offers_release(&repo->commits[commit].offers);
        }
        for (size_t branch = 0; branch < LONG_LIVED; branch++) {
            list_release(&repo->histories[branch]);
            offers_release(&repo->tips[branch]);
        }
        foreign_release(&repo->fetched);
        free(repo->commits);
        free(repo);
    }
    free(released->items);
    *released = (pinned_list){0};
}

/** Whether any text there tells of the contract at that revision. */
static int tells(const offer_set *offers, const char *id, const char *revision) {
    for (size_t at = 0; at < offers->count; at++) {
        const offer *held = &offers->items[at];
        if (held->kind == OFFER_CONTRACT && strcmp(held->key, id) == 0 && strcmp(held->revision, revision) == 0) {
            return 1;
        }
    }
    return 0;
}

/** The lines of the only text that tells of the contract, at any revision; NULL for none or several. */
static const char *lines_of_one(const offer_set *offers, const char *id) {
    const char *lines = NULL;
    for (size_t at = 0; at < offers->count; at++) {
        if (offers->items[at].kind == OFFER_CONTRACT && strcmp(offers->items[at].key, id) == 0) {
            if (lines != NULL) {
                return NULL;
            }
            lines = offers->items[at].lines;
        }
    }
    return lines;
}

static int tells_the_same(const offer_set *offers, const offer_set *others, const char *id) {
    const char *lines = lines_of_one(offers, id);
    const char *others_lines = lines_of_one(others, id);
    return lines != NULL && others_lines != NULL && strcmp(lines, others_lines) == 0;
}

static pinned_answer answered_with(pinned_answer answer, char **why, char *said) {
    *why = said;
    return answer;
}

/** Why nobody can tell what the commit offered. */
static pinned_answer unread(const pinned_commit *commit, char **why) {
    switch (commit->outcome) {
    case COMMIT_IS_NO_ID:
        return answered_with(PINNED_LOST, why, text_formatted("which is no whole id of a commit"));
    case COMMIT_GONE:
        return answered_with(PINNED_LOST, why, text_formatted("a commit that repo does not hold any more"));
    default:
        return answered_with(PINNED_UNKNOWN, why, text_formatted("which cannot be fetched"));
    }
}

pinned_answer pinned_may_have_offered(const pinned_source *source, const pin *held, const char *id, const char *revision, char **why) {
    if (held->repo == NULL) {
        return answered_with(PINNED_OFFERS, why, text_formatted("which layers.txt places nowhere, so nobody can tell what it offered"));
    }
    pinned_repo *repo = repo_of(source, held->repo);
    const pinned_commit *commit = commit_of(source, repo, held->commit);
    if (!commit->is_read) {
        return unread(commit, why);
    }
    return tells(&commit->offers, id, revision)
               ? answered_with(PINNED_OFFERS, why, text_formatted("which offered it"))
               : answered_with(PINNED_OFFERS_NOT, why, text_formatted("where no text it offers tells of it at revision %s", revision));
}

pinned_answer pinned_offers(const pinned_source *source, const pin *held, const char *id, const char *revision, char **why) {
    pinned_repo *repo = repo_of(source, held->repo);
    if (!branches_known(source, repo)) {
        return answered_with(PINNED_UNKNOWN, why, text_formatted("which cannot be fetched"));
    }
    int is_held[LONG_LIVED] = {list_holds(&repo->histories[0], held->commit), list_holds(&repo->histories[1], held->commit)};
    if (!is_held[0] && !is_held[1]) {
        return answered_with(PINNED_OFFERS_NOT, why, text_formatted("which neither its development nor its main holds"));
    }
    pinned_answer told = pinned_may_have_offered(source, held, id, revision, why);
    if (told != PINNED_OFFERS) {
        return told;
    }
    free(*why);
    for (size_t at = 0; at < LONG_LIVED; at++) {
        if (is_held[at] && tells_the_same(&commit_of(source, repo, held->commit)->offers, &repo->tips[at], id)) {
            return answered_with(PINNED_OFFERS, why, text_formatted("which its %s holds", BRANCHES[at]));
        }
    }
    return answered_with(PINNED_OFFERS_NOT, why, text_formatted("of which the branch that holds it tells something else by now"));
}
