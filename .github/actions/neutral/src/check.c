#include "check.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "git.h"
#include "novelty.h"
#include "passing.h"
#include "say.h"
#include "surface.h"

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

static void find(core_check *check, const char *path, const char *what) {
    say("%s: %s", path, what);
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
        count_names(check, path, &before->held, -1);
    }
    if (outcome == FILE_READ) {
        count_names(check, path, &now, 1);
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

static void print_places(const counted *found) {
    for (size_t at = 0; at < found->places.count; at++) {
        say("%s holds '%s'", found->places.items[at], found->item);
    }
}

static void judge_names(core_check *check) {
    for (size_t at = 0; at < check->names.count; at++) {
        const counted *found = &check->names.items[at];
        if (found->raise > 0) {
            print_places(found);
            say("%ld more '%s' than on main, among these places. Fix: use an invented name, or leave it with the one it serves; an "
                "ordinary word gets `unless <the word beside it>` in names.txt",
                found->raise, found->item);
            check->findings++;
        }
    }
}

static void judge_dependency(core_check *check, const char *identity) {
    const layered_repo *repo = layers_repo(&check->lists->layers, identity);
    if (repo == NULL || repo->layer > check->self->layer) {
        say("repo.json: holds %s, %s. Fix: a core repo stands on its own layer and those below", identity,
            repo == NULL ? "which layers.txt places nowhere" : repo->place);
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

/** What the repo offers at `base` and in the checkout, and what of that is new. */
typedef struct {
    offer_set before;
    offer_set now;
    new_offer_list anew;
} offers_compared;

static int compare_offers(const core_check *check, const char *base, offers_compared *into) {
    if (!surface_offers_at(check->repository, base, check->lists, check->self, &into->before) ||
        !surface_offers_now(check->repository, check->lists, check->self, &into->now)) {
        say("git does not tell what %s offered", base);
        return 0;
    }
    into->anew = novelty_between(&into->before, &into->now);
    return 1;
}

static void offers_compared_release(offers_compared *released) {
    free(released->anew.items);
    offers_release(&released->before);
    offers_release(&released->now);
}

static void judge_part(core_check *check, passing *held, const new_offer *part) {
    char *why = passing_reason(held, part->key);
    if (why == NULL) {
        passing_say_missing(held, part->place, part->key);
        check->findings++;
    } else {
        tell("'%s' is new and passes: %s", part->key, why);
    }
    free(why);
}

/** Answers 0 when nobody can tell who uses what is new. */
static int judge_offers(core_check *check, const offers_compared *offers, user_list *users) {
    passing held = {.repository = check->repository, .lists = check->lists, .self = check->self, .offered = &offers->now, .users = users};
    size_t findings = check->findings;
    if (offers->anew.count > 0 && !users_ask(users)) {
        return 0;
    }
    for (size_t at = 0; at < offers->anew.count; at++) {
        judge_part(check, &held, &offers->anew.items[at]);
    }
    if (check->findings > findings) {
        users_say_unreadable(users, check->self->place);
    }
    passing_release(&held);
    return 1;
}

static int judge(core_check *check, const char *base, user_list *users) {
    offers_compared offers = {0};
    if (!find_changes(check, base) || !count_changes(check, base)) {
        say("git does not tell what changed since %s", base);
        return 2;
    }
    judge_names(check);
    judge_dependencies(check);
    int is_judged = compare_offers(check, base, &offers) && judge_offers(check, &offers, users);
    offers_compared_release(&offers);
    if (!is_judged) {
        return 2;
    }
    if (check->findings > 0) {
        say("%zu findings in %s since %.12s", check->findings, check->self->place, base);
        return 1;
    }
    tell("%s, %zu files changed since %.12s: nothing refused", check->self->place, check->changed.count, base);
    return 0;
}

/** The commit a checkout of a core repo is compared with; NULL, saying why, for a checkout that cannot be judged. */
static char *check_begun(core_check *check, const char *repository, const decision_lists *lists, int is_strict) {
    check->repository = repository;
    check->lists = lists;
    check->self = lists_self(lists, repository);
    char *base = check->self == NULL ? NULL : base_of(repository, is_strict);
    if (check->self != NULL && base == NULL) {
        say("%s knows no origin/main to compare with. Fix: git fetch origin", repository);
    }
    return base;
}

int check_run(const char *repository, const decision_lists *lists, int is_strict, user_list *users) {
    core_check check = {0};
    char *base = check_begun(&check, repository, lists, is_strict);
    int code = base == NULL ? 2 : judge(&check, base, users);
    free(base);
    list_release(&check.changed);
    list_release(&check.deleted);
    release_counts(&check.names);
    return code;
}

int check_offers_anew(const char *repository, const decision_lists *lists, int is_strict) {
    core_check check = {0};
    offers_compared offers = {0};
    char *base = check_begun(&check, repository, lists, is_strict);
    int answer = base == NULL || !compare_offers(&check, base, &offers) ? -1 : offers.anew.count > 0;
    offers_compared_release(&offers);
    free(base);
    return answer;
}
