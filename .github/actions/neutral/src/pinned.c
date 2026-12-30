#include "pinned.h"

#include <stdlib.h>
#include <string.h>

#include "json.h"
#include "say.h"
#include "surface.h"

static const char *const BRANCHES[LONG_LIVED] = {"development", "main"};

static int is_named_twice(const json_value *dependencies, const char *identity) {
    size_t times = 0;
    for (size_t at = 0; at < dependencies->count; at++) {
        const json_value *id = json_member(&dependencies->items[at], "id", JSON_TEXT);
        times += id != NULL && strcmp(id->written, identity) == 0;
    }
    return times > 1;
}

static void take_pin(const json_value *dependencies, size_t at, const decision_lists *lists, const layered_repo *self, pin_list *into) {
    const json_value *id = json_member(&dependencies->items[at], "id", JSON_TEXT);
    const json_value *commit = json_member(&dependencies->items[at], "commit", JSON_TEXT);
    const layered_repo *core = id == NULL ? NULL : layers_repo(&lists->layers, id->written);
    if (core == NULL || !core->is_core || core == self || commit == NULL || is_named_twice(dependencies, id->written)) {
        return;
    }
    into->items = memory_grown(into->items, into->count + 1, sizeof *into->items);
    into->items[into->count++] = (pin){core, text_copy(commit->written, strlen(commit->written))};
}

pin_list pins_of(const char *repo_json, const decision_lists *lists, const layered_repo *self) {
    pin_list pins = {0};
    json_value whole = {0};
    const json_value *dependencies = json_read(repo_json, &whole) ? json_member(&whole, "dependencies", JSON_LIST) : NULL;
    for (size_t at = 0; dependencies != NULL && at < dependencies->count; at++) {
        take_pin(dependencies, at, lists, self, &pins);
    }
    json_release(&whole);
    return pins;
}

static int pins_hold(const pin_list *pins, const pin *wanted) {
    for (size_t at = 0; at < pins->count; at++) {
        if (pins->items[at].core == wanted->core && strcmp(pins->items[at].commit, wanted->commit) == 0) {
            return 1;
        }
    }
    return 0;
}

int pins_are_same(const pin_list *first, const pin_list *second) {
    int is_same = first->count == second->count;
    for (size_t at = 0; at < first->count && is_same; at++) {
        is_same = pins_hold(second, &first->items[at]);
    }
    return is_same;
}

void pins_release(pin_list *released) {
    for (size_t at = 0; at < released->count; at++) {
        free(released->items[at].commit);
    }
    free(released->items);
    *released = (pin_list){0};
}

static int read_tips(const pinned_source *source, pinned_repo *into) {
    int is_read = 1;
    for (size_t at = 0; at < LONG_LIVED && is_read; at++) {
        char *tip = text_joined("refs/heads", "/", BRANCHES[at]);
        is_read = !foreign_has(&into->repo, tip) || surface_offers_at(into->repo.folder, tip, source->lists, into->core, &into->tips[at]);
        free(tip);
    }
    return is_read;
}

static pinned_repo *repo_of(const pinned_source *source, const layered_repo *core) {
    pinned_list *known = source->known;
    for (size_t at = 0; at < known->count; at++) {
        if (known->items[at]->core == core) {
            return known->items[at];
        }
    }
    char *work = text_joined(source->work, "/", "pinned");
    pinned_repo *added = memory_grown(NULL, 1, sizeof *added);
    *added = (pinned_repo){.core = core, .repo = foreign_named(source->server, core->place, work, known->count)};
    foreign_fetch(&added->repo, 1, 1);
    added->is_known = added->repo.is_fetched && foreign_histories(&added->repo, &added->histories[0], &added->histories[1]) &&
                      read_tips(source, added);
    known->items = memory_grown(known->items, known->count + 1, sizeof *known->items);
    known->items[known->count++] = added;
    free(work);
    return added;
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
    added->is_read = foreign_fetch_commit(&repo->repo, commit) &&
                     surface_offers_at(repo->repo.folder, commit, source->lists, repo->core, &added->offers);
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
        foreign_release(&repo->repo);
        free(repo->commits);
        free(repo);
    }
    free(released->items);
    *released = (pinned_list){0};
}

static int tells(const offer_set *offers, const char *id, const char *revision) {
    const offer *told = offers_contract_told(offers, id);
    return told != NULL && strcmp(told->revision, revision) == 0;
}

static int holds_offer(const offer_set *offers, const offer *wanted) {
    for (size_t at = 0; at < offers->count; at++) {
        const offer *held = &offers->items[at];
        if (held->kind == wanted->kind && strcmp(held->key, wanted->key) == 0 && strcmp(held->contract, wanted->contract) == 0 &&
            strcmp(held->origin, wanted->origin) == 0) {
            return 1;
        }
    }
    return 0;
}

/** Whether `tip` offers whatever `offers` does in the contract. */
static int holds_all_of(const offer_set *tip, const offer_set *offers, const char *id) {
    for (size_t at = 0; at < offers->count; at++) {
        if (strcmp(offers->items[at].contract, id) == 0 && !holds_offer(tip, &offers->items[at])) {
            return 0;
        }
    }
    return 1;
}

static pinned_answer answered_with(pinned_answer answer, char **why, char *said) {
    *why = said;
    return answer;
}

pinned_answer pinned_offers(const pinned_source *source, const pin *held, const char *id, const char *revision, int is_at_tip,
                            char **why) {
    pinned_repo *repo = repo_of(source, held->core);
    if (!repo->is_known) {
        return answered_with(PINNED_UNKNOWN, why, text_formatted("which cannot be fetched"));
    }
    int is_held[LONG_LIVED] = {list_holds(&repo->histories[0], held->commit), list_holds(&repo->histories[1], held->commit)};
    if (!is_held[0] && !is_held[1]) {
        return answered_with(PINNED_OFFERS_NOT, why, text_formatted("which neither its development nor its main holds"));
    }
    const pinned_commit *commit = commit_of(source, repo, held->commit);
    if (!commit->is_read) {
        return answered_with(PINNED_UNKNOWN, why, text_formatted("a commit that cannot be fetched"));
    }
    if (!tells(&commit->offers, id, revision)) {
        return answered_with(PINNED_OFFERS_NOT, why, text_formatted("where no text it offers tells of it at revision %s", revision));
    }
    for (size_t at = 0; at < LONG_LIVED; at++) {
        if (is_held[at] && (!is_at_tip || (tells(&repo->tips[at], id, revision) && holds_all_of(&repo->tips[at], &commit->offers, id)))) {
            return answered_with(PINNED_OFFERS, why, text_formatted("which its %s holds", BRANCHES[at]));
        }
    }
    return answered_with(PINNED_OFFERS_NOT, why, text_formatted("of which the branch that holds it tells something else by now"));
}
