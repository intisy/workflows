#include "surface.h"

#include <stdlib.h>
#include <string.h>

#include "git.h"

#define TEXT_SEARCH "grep -z -l --full-name -e \"^[a-z0-9][a-z0-9]*-contracts [0-9]\""

/** Whether a folder on the way to the file is one of these. */
static int stands_in(const char *path, const char *const *folders, size_t count) {
    while (strchr(path, '/') != NULL) {
        size_t length = strcspn(path, "/");
        for (size_t at = 0; at < count; at++) {
            if (length == strlen(folders[at]) && strncmp(path, folders[at], length) == 0) {
                return 1;
            }
        }
        path += length + 1;
    }
    return 0;
}

int surface_is_made_up(const char *path) {
    static const char *const FOLDERS[] = {"test", "tests", "testing", "vectors", "proof"};
    return stands_in(path, FOLDERS, sizeof FOLDERS / sizeof FOLDERS[0]);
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

int surface_has_place(const decision_lists *lists, const layered_repo *self) {
    for (size_t at = 0; at < lists->layers.offer_count; at++) {
        if (strcmp(lists->layers.offers[at].place, self->place) == 0) {
            return 1;
        }
    }
    return 0;
}

int surface_is_public(const decision_lists *lists, const layered_repo *self, const char *path) {
    static const char *const FOLDERS[] = {"include"};
    return offered_place_of(lists, self, path) != NULL || stands_in(path, FOLDERS, 1);
}

/** The files that may offer something and the texts in folders of tests, out of all; `texts` are those git found the first line of a text in. */
static text_list offering_files(const decision_lists *lists, const layered_repo *self, const text_list *all,
                                const text_list *texts) {
    text_list offering = {0};
    for (size_t at = 0; at < all->count; at++) {
        const char *path = all->items[at];
        int is_text = is_contracts_text(path, "") || list_holds(texts, path);
        if (offered_place_of(lists, self, path) != NULL || is_text || (is_declaration(path) && !surface_is_made_up(path))) {
            list_append(&offering, path, strlen(path));
        }
    }
    return offering;
}

static void take_offers(const decision_lists *lists, const layered_repo *self, const char *path, const char *bytes,
                        offer_set *into) {
    const offered_place *place = offered_place_of(lists, self, path);
    int is_text = is_contracts_text(path, bytes);
    if (is_text && surface_is_made_up(path)) {
        offers_of_made_up_contracts(bytes, into);
    } else if (is_text) {
        offers_of_contracts(bytes, path, into);
    }
    if (place != NULL) {
        (place->is_members ? offers_of_reader : offers_of_header)(bytes, path, into);
    } else if (!is_text && is_declaration(path)) {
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
 * What the checkout offers as it stands, its uncommitted files included.
 *
 * @implNote Tracked files are searched by themselves, since a search among untracked ones passes over what is ignored.
 * A file that cannot be read is a finding of the check over the changed files, so here it offers nothing.
 */
static int offers_checked_out(const char *repository, const decision_lists *lists, const layered_repo *self, offer_set *into) {
    text_list all = {0};
    text_list texts = {0};
    int answered = append_texts(repository, "", 0, &texts) &&
                   append_texts(repository, "--cached", 0, &texts) && append_texts(repository, "--untracked", 0, &texts) &&
                   checkout_paths(repository, READS_CHECKOUT, &all);
    text_list files = offering_files(lists, self, &all, &texts);
    checkout_file *held = memory_grown(NULL, files.count + 1, sizeof *held);
    answered = checkout_files(repository, READS_CHECKOUT, &files, held) && answered;
    for (size_t at = 0; at < files.count; at++) {
        if (held[at].outcome == FILE_READ) {
            take_offers(lists, self, files.items[at], held[at].held.bytes, into);
        }
    }
    checkout_files_release(held, files.count);
    list_release(&files);
    list_release(&texts);
    list_release(&all);
    return answered;
}

int surface_offers_now(const char *repository, checkout_reading reading, const decision_lists *lists, const layered_repo *self,
                       offer_set *into) {
    return reading == READS_COMMIT ? surface_offers_at(repository, "HEAD", lists, self, into)
                                   : offers_checked_out(repository, lists, self, into);
}
