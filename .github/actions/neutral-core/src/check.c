#include "check.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "git.h"
#include "json.h"
#include "surface.h"
#include "totals.h"

#define NEW_FILES "ls-files -z --others --exclude-standard"

/** A thing counted over the changed files: how much more of it there is than before, and where it now stands. */
typedef struct {
    char *item;
    long raise;
    /** How much of the raise stands in files an allowance covers. */
    long covered_raise;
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
        found->covered_raise +=
            answers_cover(&check->lists->answers, check->self->place, found->item, path) ? direction : 0;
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
        fprintf(stderr, "%s holds '%s'\n", found->places.items[at], found->item);
    }
}

/** @implNote Only an allowed name is counted in the whole checkout, since that takes longer than all the rest. */
static int is_allowed(const core_check *check, const counted *found) {
    if (found->raise > found->covered_raise ||
        !totals_are_allowed(check->repository, check->lists, check->self, found->item)) {
        return 0;
    }
    printf("neutral-core: '%s' may stand more often, as answers.txt says\n", found->item);
    return 1;
}

/** How many more there are. What an allowance covers makes no room for more in the files it does not cover. */
static long raise_of(const core_check *check, const counted *found) {
    size_t from = 0;
    long outside = found->raise - found->covered_raise;
    int is_bounded = answers_allow(&check->lists->answers, check->self->place, found->item, &from) != NULL;
    return is_bounded && outside > found->raise ? outside : found->raise;
}

/** Whether names moved into the files an allowance covers, more of them than it says. */
static int is_overfull(const core_check *check, const counted *found) {
    return found->covered_raise > 0 &&
           !totals_are_allowed(check->repository, check->lists, check->self, found->item);
}

static void judge_names(core_check *check) {
    for (size_t at = 0; at < check->names.count; at++) {
        const counted *found = &check->names.items[at];
        long raise = raise_of(check, found);
        if (raise > 0 && !is_allowed(check, found)) {
            print_places(found);
            fprintf(stderr,
                    "neutral-core: %ld more '%s' than on main, among these places. Fix: use an invented name, or leave "
                    "it with the one it serves; an ordinary word gets `unless <the word beside it>` in names.txt\n",
                    raise, found->item);
            check->findings++;
        } else if (raise <= 0 && is_overfull(check, found)) {
            print_places(found);
            fprintf(stderr,
                    "neutral-core: '%s' stands more often in the files answers.txt allows it in than it says there. "
                    "Fix: leave it where it was\n",
                    found->item);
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

static size_t times_written(const char *bytes, const char *part) {
    size_t times = 0;
    for (const char *at = strstr(bytes, part); at != NULL; at = strstr(at + 1, part)) {
        times++;
    }
    return times;
}

/** How many urls an object gives in its list `at` for the repo it names by id. */
static size_t addresses_of(const json_value *reference) {
    const json_value *id = json_member(reference, "id", JSON_TEXT);
    const json_value *places = json_member(reference, "at", JSON_LIST);
    size_t addresses = 0;
    for (size_t at = 0; id != NULL && starts_with(id->written, "git:") && places != NULL && at < places->count; at++) {
        addresses += json_member(&places->items[at], "url", JSON_TEXT) != NULL;
    }
    return addresses;
}

/** The addresses in all that `value` holds; what it says of itself is none. */
static size_t addresses_below(const json_value *value) {
    size_t addresses = 0;
    for (size_t at = 0; at < value->count; at++) {
        addresses += addresses_of(&value->items[at]) + addresses_below(&value->items[at]);
    }
    return addresses;
}

static int is_id_of_no_layer(const json_value *member) {
    return member->name != NULL && strcmp(member->name, "id") == 0 && (member->kind != JSON_TEXT || !starts_with(member->written, "git:"));
}

/** Whether anything below the file's own members is named by an id that layers.txt can place nowhere. */
static int holds_an_id_of_no_layer(const json_value *value, int is_file) {
    for (size_t at = 0; at < value->count; at++) {
        if ((!is_file && is_id_of_no_layer(&value->items[at])) || holds_an_id_of_no_layer(&value->items[at], 0)) {
            return 1;
        }
    }
    return 0;
}

/** Judges how repo.json names other repos: by an id alone can their layer be told. */
static void judge_references(core_check *check, const char *repo_json) {
    json_value whole = {0};
    if (!json_read(repo_json, &whole)) {
        find(check, "repo.json", "is no JSON or can be read in two ways. Fix: write each member once in its object, its name without an escape");
    } else {
        if (times_written(repo_json, "\"url\"") != addresses_below(&whole)) {
            find(check, "repo.json", "a dependency by url tells no layer. Fix: name it by its id, and give the url in the list `at` beside it");
        }
        if (holds_an_id_of_no_layer(&whole, 1)) {
            find(check, "repo.json", "an id that is not `git:<commit>` tells no layer. Fix: name the repo by its root commit");
        }
    }
    json_release(&whole);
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
    if (strstr(held.bytes, "\\u00") != NULL) {
        find(check, "repo.json", "writes a letter as an escape, `\\u00..`, behind which a repo could hide. Fix: write the letter");
    }
    judge_references(check, held.bytes);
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
    long offered_anew = surface_judge(check->repository, base, check->lists, check->self);
    if (offered_anew < 0) {
        fprintf(stderr, "neutral-core: git does not tell what %s offered\n", base);
        return 2;
    }
    check->findings += (size_t)offered_anew;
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
    return code;
}
