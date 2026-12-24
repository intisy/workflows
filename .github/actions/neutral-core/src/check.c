#include "check.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "git.h"
#include "offers.h"
#include "totals.h"

#define NEW_FILES "ls-files -z --others --exclude-standard"

/** A thing counted over the changed files: how much more of it there is than before, and where it now stands. */
typedef struct {
    char *item;
    long raise;
    text_list places;
} counted;

typedef struct {
    counted *items;
    size_t count;
} count_list;

typedef struct {
    const char *repository;
    const decision_lists *lists;
    const layered_repo *self;
    text_list changed;
    text_list deleted;
    count_list names;
    count_list offers;
    size_t findings;
} core_check;

static counted *counted_item(count_list *list, const char *item) {
    for (size_t at = 0; at < list->count; at++) {
        if (strcmp(list->items[at].item, item) == 0) {
            return &list->items[at];
        }
    }
    list->items = memory_grown(list->items, list->count + 1, sizeof *list->items);
    counted *added = &list->items[list->count++];
    memset(added, 0, sizeof *added);
    added->item = text_copy(item, strlen(item));
    return added;
}

static void release_counts(count_list *released) {
    for (size_t at = 0; at < released->count; at++) {
        free(released->items[at].item);
        list_release(&released->items[at].places);
    }
    free(released->items);
}

/** @implNote The README on main is rendered from CONTENT.md, which is read, and ignored on every other branch. */
static int is_generated(const core_check *check, const char *path) {
    return strcmp(path, "README.md") == 0 && git_ignores(check->repository, path);
}

static void append_place(text_list *places, const char *path, size_t line) {
    char number[32];
    snprintf(number, sizeof number, "%zu", line);
    char *place = line == 0 ? text_joined(path, ":", " its path") : text_joined(path, ":", number);
    list_append(places, place, strlen(place));
    free(place);
}

/** Counts the names in a text; where the text is the path itself, `is_path` gives its hits no line. */
static void count_names_in(core_check *check, const char *path, const text *held, int is_path, int direction) {
    hit_list hits = {0};
    names_find(&check->lists->names, check->self->layer, path, held->bytes, held->length, &hits);
    for (size_t at = 0; at < hits.count; at++) {
        counted *found = counted_item(&check->names, check->lists->names.items[hits.items[at].name].shown);
        found->raise += direction;
        if (direction > 0) {
            append_place(&found->places, path, is_path ? 0 : hits.items[at].line);
        }
    }
    hits_release(&hits);
}

static void count_names(core_check *check, const char *path, const text *held, int direction) {
    text whole = {0};
    text_append(&whole, path, strlen(path));
    count_names_in(check, path, held, 0, direction);
    count_names_in(check, path, &whole, 1, direction);
    text_release(&whole);
}

static void count_offers(core_check *check, const char *path, const text *held, int direction) {
    text_list offered = {0};
    for (size_t at = 0; at < check->lists->layers.offer_count; at++) {
        const offered_place *offer = &check->lists->layers.offers[at];
        if (strcmp(offer->place, check->self->place) == 0 && starts_with(path, offer->path_start) &&
            ends_with(path, offer->is_members ? ".c" : ".h")) {
            (offer->is_members ? offers_of_reader : offers_of_header)(held->bytes, &offered);
        }
    }
    for (size_t at = 0; at < offered.count; at++) {
        counted *found = counted_item(&check->offers, offered.items[at]);
        found->raise += direction;
        if (direction > 0) {
            list_append(&found->places, path, strlen(path));
        }
    }
    list_release(&offered);
}

static void count_text(core_check *check, const char *path, const text *held, int direction) {
    count_names(check, path, held, direction);
    count_offers(check, path, held, direction);
}

static void find(core_check *check, const char *path, const char *what) {
    fprintf(stderr, "%s: %s\n", path, what);
    check->findings++;
}

static int holds_nul(const text *held) {
    return held->length > 0 && memchr(held->bytes, '\0', held->length) != NULL;
}

static void count_file(core_check *check, const char *path, const git_file *before) {
    text now = {0};
    char *full = text_joined(check->repository, "/", path);
    file_outcome outcome = file_read(full, &now);
    if (before->is_there) {
        count_text(check, path, &before->held, -1);
    }
    if (outcome == FILE_READ) {
        count_text(check, path, &now, 1);
    } else if (outcome != FILE_MISSING || !list_holds(&check->deleted, path)) {
        find(check, path, "cannot be read, so nothing says what it holds. Fix: make it a plain, readable file");
    }
    if (is_source_path(path) && holds_nul(&now) && !holds_nul(&before->held)) {
        find(check, path, "holds a NUL byte, as no text people write does. Fix: write it as plain UTF-8");
    }
    free(full);
    text_release(&now);
}

static int count_changes(core_check *check, const char *base) {
    git_file *before = memory_grown(NULL, check->changed.count + 1, sizeof *before);
    memset(before, 0, (check->changed.count + 1) * sizeof *before);
    int answered = check->changed.count == 0 || git_files_at(check->repository, base, &check->changed, before);
    for (size_t at = 0; at < check->changed.count; at++) {
        if (answered && !is_generated(check, check->changed.items[at])) {
            count_file(check, check->changed.items[at], &before[at]);
        }
        text_release(&before[at].held);
    }
    free(before);
    return answered;
}

static void print_places(const counted *found, const char *what) {
    for (size_t at = 0; at < found->places.count; at++) {
        fprintf(stderr, "%s %s '%s'\n", found->places.items[at], what, found->item);
    }
}

/** @implNote Only an allowed name is counted in the whole checkout, since that takes longer than all the rest. */
static size_t whole_count(const core_check *check, const char *shown) {
    size_t *times = totals_count(check->repository, check->lists, check->self);
    size_t held = (size_t)-1;
    for (size_t at = 0; times != NULL && at < check->lists->names.count; at++) {
        held = strcmp(check->lists->names.items[at].shown, shown) == 0 ? times[at] : held;
    }
    free(times);
    return held;
}

static int is_allowed(const core_check *check, const counted *found) {
    const allowed_bound *allowed = answers_allow(&check->lists->answers, check->self->place, found->item);
    if (allowed == NULL || whole_count(check, found->item) > (size_t)allowed->times) {
        return 0;
    }
    printf("neutral-core: '%s' may stand %ld times, as answers.txt says: %s\n", found->item, allowed->times,
           allowed->reason);
    return 1;
}

static void judge_names(core_check *check) {
    for (size_t at = 0; at < check->names.count; at++) {
        const counted *found = &check->names.items[at];
        if (found->raise > 0 && !is_allowed(check, found)) {
            print_places(found, "holds");
            fprintf(stderr,
                    "neutral-core: %ld more '%s' than on main, among these places. Fix: use an invented name, or leave "
                    "it with the one it serves; an ordinary word gets `unless <the word beside it>` in names.txt\n",
                    found->raise, found->item);
            check->findings++;
        }
    }
}

static void judge_offers(core_check *check) {
    for (size_t at = 0; at < check->offers.count; at++) {
        const counted *found = &check->offers.items[at];
        if (found->raise > 0 && !answers_name_users(&check->lists->answers, check->self->place, found->item)) {
            print_places(found, "offers");
            fprintf(stderr,
                    "neutral-core: '%s' is offered anew, and nothing says who uses it. Fix: name two users that serve "
                    "different things in answers.txt, `used %s %s <repo>:<file> <repo>:<file>`, or leave it with the "
                    "one it serves\n",
                    found->item, check->self->place, found->item);
            check->findings++;
        }
    }
}

static void judge_dependency(core_check *check, const char *identity) {
    const layered_repo *repo = layers_repo(&check->lists->layers, identity);
    if (repo == NULL || repo->layer > check->self->layer) {
        fprintf(stderr, "repo.json: holds %s, %s. Fix: a core repo stands on its own layer and those below\n",
                identity, repo == NULL ? "which layers.txt places nowhere" : repo->place);
        check->findings++;
    }
}

static void judge_dependencies(core_check *check) {
    text held = {0};
    char *path = text_joined(check->repository, "/", "repo.json");
    if (file_read(path, &held) != FILE_READ) {
        find(check, "repo.json", "cannot be read, so nothing says what the repo stands on");
    }
    for (const char *at = strstr(held.bytes, "\"git:"); at != NULL; at = strstr(at, "\"git:")) {
        at++;
        char *identity = text_copy(at, strcspn(at, "\""));
        judge_dependency(check, identity);
        free(identity);
    }
    if (strstr(held.bytes, "\"url\"") != NULL) {
        find(check, "repo.json", "a dependency by url tells no layer. Fix: name it by its id");
    }
    free(path);
    text_release(&held);
}

/** The commit to compare with; NULL for none, which is never taken for nothing new. */
static char *base_of(const char *repository, int is_strict) {
    char *main_commit = git_line(repository, "rev-parse --verify refs/remotes/origin/main");
    char *head = git_line(repository, "rev-parse --verify HEAD");
    char *base = NULL;
    if (main_commit != NULL && head != NULL && is_strict) {
        int is_main = strcmp(main_commit, head) == 0;
        base = is_main ? git_line(repository, "rev-parse --verify HEAD~1") : text_copy(main_commit, strlen(main_commit));
    } else if (main_commit != NULL) {
        base = git_line(repository, "merge-base HEAD refs/remotes/origin/main");
    }
    free(main_commit);
    free(head);
    return base;
}

static int find_changes(core_check *check, const char *base) {
    char *changed = text_joined("diff --name-only -z --no-renames", " ", base);
    char *deleted = text_joined("diff --name-only -z --no-renames --diff-filter=D", " ", base);
    int answered = git_items(check->repository, changed, &check->changed) &&
                   git_items(check->repository, deleted, &check->deleted) &&
                   git_items(check->repository, NEW_FILES, &check->changed);
    free(changed);
    free(deleted);
    return answered;
}

static int judge(core_check *check, const char *base) {
    if (!find_changes(check, base) || !count_changes(check, base)) {
        fprintf(stderr, "neutral-core: git does not tell what changed since %s\n", base);
        return 2;
    }
    judge_names(check);
    judge_offers(check);
    judge_dependencies(check);
    if (check->findings > 0) {
        fprintf(stderr, "neutral-core: %zu findings in %s since %.12s\n", check->findings, check->self->place, base);
        return 1;
    }
    printf("neutral-core: %s, %zu files changed since %.12s: nothing new\n", check->self->place, check->changed.count,
           base);
    return 0;
}

int check_run(const char *repository, const decision_lists *lists, int is_strict) {
    core_check check = {0};
    check.repository = repository;
    check.lists = lists;
    check.self = lists_self(lists, repository);
    char *base = check.self == NULL ? NULL : base_of(repository, is_strict);
    if (check.self != NULL && base == NULL) {
        fprintf(stderr, "neutral-core: %s knows no origin/main to compare with. Fix: git fetch origin\n", repository);
    }
    int code = base == NULL ? 2 : judge(&check, base);
    free(base);
    list_release(&check.changed);
    list_release(&check.deleted);
    release_counts(&check.names);
    release_counts(&check.offers);
    return code;
}
