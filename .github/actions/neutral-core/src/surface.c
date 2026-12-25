#include "surface.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "git.h"
#include "offers.h"

#define TEXT_SEARCH "grep -z -l --full-name -e \"^weivel-contracts [0-9]\""

/** Folders whose texts and declarations are made up for tests, so they offer nothing. */
static int is_made_up(const char *path) {
    static const char *const FOLDERS[] = {"test", "tests", "testing", "vectors", "proof"};
    while (strchr(path, '/') != NULL) {
        size_t length = strcspn(path, "/");
        for (size_t at = 0; at < sizeof FOLDERS / sizeof FOLDERS[0]; at++) {
            if (length == strlen(FOLDERS[at]) && strncmp(path, FOLDERS[at], length) == 0) {
                return 1;
            }
        }
        path += length + 1;
    }
    return 0;
}

static int is_declaration(const char *path) {
    const char *slash = strrchr(path, '/');
    return strcmp(slash == NULL ? path : slash + 1, "library.json") == 0;
}

static const offered_place *offered_place_of(const decision_lists *lists, const layered_repo *self,
                                             const char *path) {
    for (size_t at = 0; at < lists->layers.offer_count; at++) {
        const offered_place *place = &lists->layers.offers[at];
        if (strcmp(place->place, self->place) == 0 && starts_with(path, place->path_start) &&
            ends_with(path, place->is_members ? ".c" : ".h")) {
            return place;
        }
    }
    return NULL;
}

/** The files that may offer something, out of all; `texts` are those git found the first line of a text in. */
static text_list offering_files(const decision_lists *lists, const layered_repo *self, const text_list *all,
                                const text_list *texts) {
    text_list offering = {0};
    for (size_t at = 0; at < all->count; at++) {
        const char *path = all->items[at];
        int is_text = is_contracts_text(path, "") || is_declaration(path) || list_holds(texts, path);
        if (offered_place_of(lists, self, path) != NULL || (is_text && !is_made_up(path))) {
            list_append(&offering, path, strlen(path));
        }
    }
    return offering;
}

static void take_offers(const decision_lists *lists, const layered_repo *self, const char *path, const char *bytes,
                        offer_set *into) {
    const offered_place *place = offered_place_of(lists, self, path);
    if (place != NULL) {
        (place->is_members ? offers_of_reader : offers_of_header)(bytes, path, into);
    } else if (is_contracts_text(path, bytes)) {
        offers_of_contracts(bytes, path, into);
    } else if (is_declaration(path)) {
        offers_of_declaration(bytes, into);
    }
}

/**
 * The files that may be texts of contracts, at the commit or, for NULL, in the checkout.
 *
 * @implNote `git grep` ends with a refusal where it finds nothing, so its answer is not asked for one.
 */
static text_list texts_at(const char *repository, const char *commit) {
    text_list found = {0};
    text_list paths = {0};
    char *search = text_joined(TEXT_SEARCH, " ", commit == NULL ? "--untracked" : commit);
    git_items(repository, search, &found);
    for (size_t at = 0; at < found.count; at++) {
        const char *path = found.items[at] + (commit == NULL ? 0 : strlen(commit) + 1);
        list_append(&paths, path, strlen(path));
    }
    list_release(&found);
    free(search);
    return paths;
}

static int offers_at(const char *repository, const char *commit, const decision_lists *lists,
                     const layered_repo *self, offer_set *into) {
    text_list all = {0};
    text_list texts = texts_at(repository, commit);
    char *listing = text_joined("ls-tree -r -z --name-only --full-tree", " ", commit);
    int answered = git_items(repository, listing, &all);
    text_list files = offering_files(lists, self, &all, &texts);
    git_file *held = memory_grown(NULL, files.count + 1, sizeof *held);
    memset(held, 0, (files.count + 1) * sizeof *held);
    answered = answered && (files.count == 0 || git_files_at(repository, commit, &files, held));
    for (size_t at = 0; at < files.count; at++) {
        if (answered) {
            take_offers(lists, self, files.items[at], held[at].held.bytes, into);
        }
        text_release(&held[at].held);
    }
    free(held);
    free(listing);
    list_release(&files);
    list_release(&texts);
    list_release(&all);
    return answered;
}

/** @implNote A file that cannot be read is a finding of the check over the changed files, so here it offers nothing. */
static int offers_now(const char *repository, const decision_lists *lists, const layered_repo *self,
                      offer_set *into) {
    text_list all = {0};
    text_list texts = texts_at(repository, NULL);
    int answered = git_items(repository, "ls-files -z --cached --others --exclude-standard", &all);
    text_list files = offering_files(lists, self, &all, &texts);
    for (size_t at = 0; at < files.count; at++) {
        text held = {0};
        char *path = text_joined(repository, "/", files.items[at]);
        if (file_read(path, &held) == FILE_READ) {
            take_offers(lists, self, files.items[at], held.bytes, into);
        }
        free(path);
        text_release(&held);
    }
    list_release(&files);
    list_release(&texts);
    list_release(&all);
    return answered;
}

static int is_known(const offer_set *before, const char *key) {
    return offers_find(before, key) != NULL || list_holds(&before->declared, key);
}

/** How much of what stood in `former` stands in `renamed` under the same name, in both cases without counting twice. */
static size_t shared_parts(const offer_set *before, const char *former, const offer_set *now, const char *renamed,
                           size_t *parts) {
    size_t shared = 0;
    *parts = 0;
    for (size_t at = 0; at < before->count; at++) {
        const offer *part = &before->items[at];
        if (strcmp(part->parent, former) != 0 || offers_find(before, part->key) != part) {
            continue;
        }
        char *key = text_joined(renamed, "", part->key + strlen(former));
        shared += offers_find(now, key) != NULL;
        (*parts)++;
        free(key);
    }
    return shared;
}

/** The name a table or struct had before, where one is gone whose parts, for the most part, stand in this one. */
static const char *former_name(const offer_set *before, const offer_set *now, const char *key) {
    for (size_t at = 0; at < before->count; at++) {
        const char *former = before->items[at].key;
        size_t parts;
        if (strchr(former, '.') == NULL && offers_find(now, former) == NULL &&
            shared_parts(before, former, now, key, &parts) * 2 > parts) {
            return former;
        }
    }
    return NULL;
}

/** Whether a contract now has this table, so that the answer for the contract stands for the table too. */
static int is_table_of_a_contract(const offer_set *now, const char *key) {
    for (size_t at = 0; at < now->count; at++) {
        if (strcmp(now->items[at].table, key) == 0) {
            return 1;
        }
    }
    return 0;
}

static int is_new_part(const offer_set *before, const offer_set *now, const offer *held) {
    if (is_known(before, held->parent)) {
        return 1;
    }
    const char *former = former_name(before, now, held->parent);
    if (former == NULL) {
        return 0;
    }
    char *key = text_joined(former, "", held->key + strlen(held->parent));
    int is_new = offers_find(before, key) == NULL;
    free(key);
    return is_new;
}

/** Whether a text of contracts told of it before, a contract with its table or a table within its contract. */
static int was_described(const offer_set *before, const char *key) {
    for (size_t at = 0; at < before->count; at++) {
        const offer *held = &before->items[at];
        if (strcmp(held->key, key) == 0 && (held->table[0] != '\0' || held->parent[0] != '\0')) {
            return 1;
        }
    }
    return 0;
}

/**
 * A table, struct or enum of a contract is new only where a text told of the contract before: headers never told of
 * them all, so the first text of a contract offers nothing anew.
 */
static int is_new_shape(const offer_set *before, const offer_set *now, const offer *held) {
    return was_described(before, held->parent) && former_name(before, now, held->key) == NULL;
}

static int is_new(const offer_set *before, const offer_set *now, const offer *held) {
    if (!held->is_asked || is_known(before, held->key)) {
        return 0;
    }
    if (held->parent[0] != '\0') {
        return (strchr(held->key, '.') == NULL ? is_new_shape : is_new_part)(before, now, held);
    }
    const char *shape = held->table[0] != '\0' ? held->table : held->key;
    if (held->table[0] == '\0' && is_table_of_a_contract(now, held->key)) {
        return 0;
    }
    return offers_find(before, shape) == NULL && former_name(before, now, shape) == NULL;
}

static void report(const char *place, const char *key, const layered_repo *self) {
    fprintf(stderr,
            "%s offers '%s'\nneutral-core: '%s' is offered anew, and nothing says who uses it. Fix: name two users "
            "that serve different things in answers.txt, `used %s %s <repo>:<file> <repo>:<file>`, or leave it with "
            "the one it serves\n",
            place, key, key, self->place, key);
}

static long judge_offers(const offer_set *before, const offer_set *now, const decision_lists *lists,
                         const layered_repo *self) {
    long findings = 0;
    int is_anything_new = 0;
    for (size_t at = 0; at < now->count; at++) {
        const offer *held = &now->items[at];
        if (offers_find(now, held->key) != held || !is_new(before, now, held)) {
            continue;
        }
        is_anything_new = 1;
        if (!answers_name_users(&lists->answers, self->place, held->key)) {
            report(held->place, held->key, self);
            findings++;
        }
    }
    for (size_t at = 0; !is_anything_new && at < now->declared.count; at++) {
        const char *id = now->declared.items[at];
        if (!is_known(before, id) && offers_find(now, id) == NULL &&
            !answers_name_users(&lists->answers, self->place, id)) {
            report("library.json", id, self);
            findings++;
        }
    }
    return findings;
}

long surface_judge(const char *repository, const char *base, const decision_lists *lists, const layered_repo *self) {
    offer_set before = {0};
    offer_set now = {0};
    long findings = -1;
    if (offers_at(repository, base, lists, self, &before) && offers_now(repository, lists, self, &now)) {
        findings = judge_offers(&before, &now, lists, self);
    }
    offers_release(&before);
    offers_release(&now);
    return findings;
}
