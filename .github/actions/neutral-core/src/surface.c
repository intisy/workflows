#include "surface.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "git.h"
#include "novelty.h"
#include "releases.h"

#define TEXT_SEARCH "grep -z -l --full-name -e \"^weivel-contracts [0-9]\""

int surface_is_made_up(const char *path) {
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
        if (offered_place_of(lists, self, path) != NULL || (is_text && !surface_is_made_up(path))) {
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

/** Appends the files a search finds the first line of a text of contracts in, each path after `skipped` bytes. */
static int append_texts(const char *repository, const char *where, size_t skipped, text_list *into) {
    text_list found = {0};
    char *search = text_joined(TEXT_SEARCH, " ", where);
    int answered = git_found(repository, search, &found);
    for (size_t at = 0; at < found.count; at++) {
        list_append(into, found.items[at] + skipped, strlen(found.items[at] + skipped));
    }
    list_release(&found);
    free(search);
    return answered;
}

int surface_offers_at(const char *repository, const char *commit, const decision_lists *lists,
                      const layered_repo *self, offer_set *into) {
    text_list all = {0};
    text_list texts = {0};
    char *listing = text_joined("ls-tree -r -z --name-only --full-tree", " ", commit);
    int answered = append_texts(repository, commit, strlen(commit) + 1, &texts) && git_items(repository, listing, &all);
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

/**
 * @implNote Tracked files are searched by themselves, since a search among untracked ones passes over what is ignored.
 * A file that cannot be read is a finding of the check over the changed files, so here it offers nothing.
 */
static int offers_now(const char *repository, const decision_lists *lists, const layered_repo *self,
                      offer_set *into) {
    text_list all = {0};
    text_list texts = {0};
    int answered = append_texts(repository, "", 0, &texts) && append_texts(repository, "--untracked", 0, &texts) &&
                   git_items(repository, "ls-files -z --cached --others --exclude-standard", &all);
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

static void report(const char *place, const char *key, const layered_repo *self) {
    fprintf(stderr,
            "%s offers '%s'\nneutral-core: '%s' is offered anew, and nothing says who uses it. Fix: name two users "
            "that serve different things in answers.txt, `used %s %s <repo>:<file> <repo>:<file>`, or leave it with "
            "the one it serves\n",
            place, key, key, self->place, key);
}

static int is_answered(const char *repository, const char *key, const offer_set *now, const decision_lists *lists,
                       const layered_repo *self) {
    source_tree checkout = {repository, NULL};
    return answers_name_users(&lists->answers, self->place, key) ||
           through_names_users(&lists->through, &checkout, now, self->place, key);
}

/** Whether it frees what an operation hands out that is answered itself. */
static int is_release_of_answered(const char *repository, const char *key, const offer_set *now,
                                  const decision_lists *lists, const layered_repo *self) {
    for (size_t at = 0; at < now->count; at++) {
        for (size_t of = 0; of < now->count && strcmp(now->items[at].key, key) == 0; of++) {
            if (release_belongs_to(&now->items[at], &now->items[of], now) &&
                is_answered(repository, now->items[of].key, now, lists, self)) {
                return 1;
            }
        }
    }
    return 0;
}

/** Whether headers declare the function, and always as one that answers a table. */
static int is_getter(const offer_set *offers, const char *key) {
    size_t declared = 0;
    for (size_t at = 0; at < offers->count; at++) {
        const offer *held = &offers->items[at];
        if (held->kind == OFFER_FUNCTION && strcmp(held->key, key) == 0) {
            if (!held->is_getter) {
                return 0;
            }
            declared++;
        }
    }
    return declared > 0;
}

/** Whether every text that tells of the contract names that function for it. */
static int is_named_alike(const offer_set *offers, const char *contract, const char *getter) {
    for (size_t at = 0; at < offers->count; at++) {
        const offer *held = &offers->items[at];
        if (held->kind == OFFER_CONTRACT && strcmp(held->key, contract) == 0 && strcmp(held->getter, getter) != 0) {
            return 0;
        }
    }
    return 1;
}

/** Whether it is the function the texts of a contract name for its table, and that contract is answered itself. */
static int is_getter_of_answered(const char *repository, const char *key, const offer_set *now,
                                 const decision_lists *lists, const layered_repo *self) {
    for (size_t at = 0; at < now->count && is_getter(now, key); at++) {
        const offer *contract = &now->items[at];
        if (contract->kind == OFFER_CONTRACT && is_named_alike(now, contract->key, key) &&
            is_answered(repository, contract->key, now, lists, self)) {
            return 1;
        }
    }
    return 0;
}

static long judge_offers(const char *repository, const offer_set *before, const offer_set *now,
                         const decision_lists *lists, const layered_repo *self) {
    long findings = 0;
    new_offer_list found = novelty_between(before, now);
    for (size_t at = 0; at < found.count; at++) {
        const char *key = found.items[at].key;
        if (!is_answered(repository, key, now, lists, self) &&
            !is_release_of_answered(repository, key, now, lists, self) &&
            !is_getter_of_answered(repository, key, now, lists, self)) {
            report(found.items[at].place, key, self);
            findings++;
        }
    }
    free(found.items);
    return findings;
}

long surface_judge(const char *repository, const char *base, const decision_lists *lists, const layered_repo *self) {
    offer_set before = {0};
    offer_set now = {0};
    long findings = -1;
    if (surface_offers_at(repository, base, lists, self, &before) && offers_now(repository, lists, self, &now)) {
        findings = judge_offers(repository, &before, &now, lists, self);
    }
    offers_release(&before);
    offers_release(&now);
    return findings;
}
