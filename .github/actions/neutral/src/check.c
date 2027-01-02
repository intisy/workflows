#include "check.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "answered.h"
#include "checkout.h"
#include "git.h"
#include "json.h"
#include "novelty.h"
#include "passing.h"
#include "say.h"
#include "surface.h"

/** @implNote A submodule is changed whatever .gitmodules says of it. */
#define CHANGES "diff --name-only -z --no-renames --ignore-submodules=none"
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
    checkout_reading reading;
    int is_strict;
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

/** The README a repo ignores, since a job renders it on main out of CONTENT.md, which is read. */
static int is_generated(const core_check *check, const char *path) {
    return strcmp(path, "README.md") == 0 && git_ignores(check->repository, path);
}

/** Whether the commit does nothing but write that README on main, being the newest there or the next. */
static int is_rendering(const char *repository) {
    char *main_commit = git_line(repository, "rev-parse --verify refs/remotes/origin/main");
    char *head = git_line(repository, "rev-parse --verify HEAD");
    char *before = git_line(repository, "rev-parse --verify HEAD~1");
    text_list written = {0};
    int is_on_main = main_commit != NULL && head != NULL && before != NULL &&
                     (strcmp(main_commit, head) == 0 || strcmp(main_commit, before) == 0);
    int is_alone = is_on_main && git_items(repository, CHANGES " HEAD~1 HEAD", &written) && written.count == 1;
    list_release(&written);
    free(before);
    free(head);
    free(main_commit);
    return is_alone;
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

static void count_file(core_check *check, const char *path, const git_file *before, const checkout_file *now) {
    if (before->is_there) {
        count_names(check, path, &before->held, -1);
    }
    if (now->outcome == FILE_READ) {
        count_names(check, path, &now->held, 1);
    } else if (now->outcome != FILE_MISSING || !list_holds(&check->deleted, path)) {
        find(check, path, "cannot be read, so nothing says what it holds. Fix: make it a plain, readable file");
    }
    if (is_source_path(path) && text_holds_nul(&now->held) && !text_holds_nul(&before->held)) {
        find(check, path, "holds a NUL byte, as no text people write does. Fix: write it as plain UTF-8");
    }
}

/** Refuses a generated README that somebody committed, since nobody reads what it holds; a job writes it on main alone. */
static void judge_generated(core_check *check, const char *path, const checkout_file *now) {
    if (now->outcome != FILE_MISSING && !(check->is_strict && is_rendering(check->repository))) {
        find(check, path, "is committed though the repo ignores it as generated. Fix: git rm --cached README.md, and write in "
                          "CONTENT.md what it shall say");
    }
}

static int count_changes(core_check *check, const char *base) {
    size_t count = check->changed.count;
    git_file *before = memory_grown(NULL, count + 1, sizeof *before);
    checkout_file *now = memory_grown(NULL, count + 1, sizeof *now);
    memset(before, 0, (count + 1) * sizeof *before);
    int answered = checkout_files(check->repository, check->reading, &check->changed, now) &&
                   (count == 0 || git_files_at(check->repository, base, &check->changed, before));
    for (size_t at = 0; at < count; at++) {
        const char *path = check->changed.items[at];
        if (answered && is_generated(check, path)) {
            judge_generated(check, path, &now[at]);
        } else if (answered) {
            count_file(check, path, &before[at], &now[at]);
        }
        text_release(&before[at].held);
    }
    checkout_files_release(now, count);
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

/** Reads what the repo stands on; 0 where nobody can read it, with whatever there is in `into`. */
static int read_repo_json(const core_check *check, text *into) {
    text_list path = {0};
    checkout_file file = {0};
    list_append(&path, "repo.json", strlen("repo.json"));
    int is_read = checkout_files(check->repository, check->reading, &path, &file) && file.outcome == FILE_READ;
    *into = file.held;
    list_release(&path);
    return is_read && !text_holds_nul(into);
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
    if (!read_repo_json(check, &held)) {
        find(check, "repo.json", "cannot be read, so nothing says what the repo stands on");
    }
    for (const char *at = strstr(held.bytes, "\"git:"); at != NULL; at = strstr(at, "\"git:")) {
        at++;
        char *identity = text_copy(at, strcspn(at, "\""));
        judge_dependency(check, identity);
        free(identity);
    }
    if (pins_hide_letters(held.bytes)) {
        find(check, "repo.json", "writes a letter as an escape, `\\u00..`, behind which a repo could hide. Fix: write the letter");
    }
    judge_references(check, held.bytes);
    text_release(&held);
}

/** Refuses files of which git holds what a filter made, since nobody can read here what that stands for; 0 when git refused. */
static int judge_filters(core_check *check) {
    text_list paths = {0};
    text_list filtered = {0};
    int answered = checkout_paths(check->repository, check->reading, &paths) &&
                   git_filtered(check->repository, check->reading == READS_CHECKOUT, &paths, &filtered);
    for (size_t at = 0; at < filtered.count; at++) {
        find(check, filtered.items[at], "has the attribute `filter`, so git may hold something else than it stands for. Fix: take the "
                                        "attribute out and commit the file itself");
    }
    list_release(&filtered);
    list_release(&paths);
    return answered;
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

/** What stands beside the commit is no part of main even where the commit is, so it is compared with main itself. */
static char *base_of_rest(const core_check *of_commit, const char *base) {
    return of_commit->is_strict ? git_line(of_commit->repository, "rev-parse --verify refs/remotes/origin/main")
                                : text_copy(base, strlen(base));
}

static int find_changes(core_check *check, const char *base) {
    const char *with = check->reading == READS_COMMIT ? "HEAD" : "";
    char *changed = text_formatted(CHANGES " %s %s", base, with);
    char *deleted = text_formatted(CHANGES " --diff-filter=D %s %s", base, with);
    int answered = git_items(check->repository, changed, &check->changed) &&
                   git_items(check->repository, deleted, &check->deleted) &&
                   (check->reading == READS_COMMIT || git_items(check->repository, NEW_FILES, &check->changed));
    free(changed);
    free(deleted);
    return answered;
}

/** What the repo offers at `base` and in the checkout, and what of that is new. */
typedef struct {
    offer_set before;
    offer_set now;
    new_offer_list anew;
    carried_offer_list carried;
    /** Whether something that is not new by itself may be, once the repos it pins are asked. */
    int may_change;
} offers_compared;

static pin_list pins_now(const core_check *check) {
    text held = {0};
    int is_read = read_repo_json(check, &held);
    pin_list pins = pins_of(is_read ? held.bytes : "", check->lists, check->self);
    text_release(&held);
    return pins;
}

/** The pins of a commit, none where it holds no repo.json; 0 when git does not tell. */
static int pins_at(const core_check *check, const char *base, pin_list *into) {
    text_list path = {0};
    git_file file = {0};
    list_append(&path, "repo.json", strlen("repo.json"));
    int answered = git_files_at(check->repository, base, &path, &file);
    if (answered) {
        *into = pins_of(file.is_there ? file.held.bytes : "{}", check->lists, check->self);
    }
    text_release(&file.held);
    list_release(&path);
    return answered;
}

/** Sets aside what the repo only answers; without `users`, who lend the server, it only tells in `may_change` whether to ask. */
static int set_answered_aside(const core_check *check, const char *base, user_list *users, offers_compared *into) {
    two_states states = {.before = &into->before, .now = &into->now, .pins_now = pins_now(check)};
    int is_known = pins_at(check, base, &states.pins_before);
    if (!is_known) {
        say("git does not tell what repo.json pinned in %s", base);
    } else if (users == NULL) {
        into->may_change = answered_may_change(&states);
    } else {
        pinned_source source = {check->lists, users->server, users->work, &users->pinned};
        is_known = answered_set_aside(&states, &source);
    }
    pins_release(&states.pins_before);
    pins_release(&states.pins_now);
    return is_known;
}

static int compare_offers(const core_check *check, const char *base, user_list *users, offers_compared *into) {
    if (!surface_offers_at(check->repository, base, check->lists, check->self, &into->before) ||
        !surface_offers_now(check->repository, check->reading, check->lists, check->self, &into->now)) {
        say("git does not tell what %s offered", base);
        return 0;
    }
    if (!set_answered_aside(check, base, users, into)) {
        return 0;
    }
    into->anew = novelty_between(&into->before, &into->now, &into->carried);
    return 1;
}

static void offers_compared_release(offers_compared *released) {
    free(released->anew.items);
    free(released->carried.items);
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

static int is_first_of(const carried_offer_list *carried, size_t at) {
    for (size_t before = 0; before < at; before++) {
        if (strcmp(carried->items[before].carrier, carried->items[at].carrier) == 0) {
            return 0;
        }
    }
    return 1;
}

/** Says what is new without anybody being asked for it, a line for each thing it comes with. */
static void tell_carried(const carried_offer_list *carried) {
    for (size_t first = 0; first < carried->count; first++) {
        const char *carrier = carried->items[first].carrier;
        text_list keys = {0};
        for (size_t at = first; at < carried->count && is_first_of(carried, first); at++) {
            if (strcmp(carried->items[at].carrier, carrier) == 0) {
                const char *key = carried->items[at].key;
                key += starts_with(key, carrier) && strchr("./", key[strlen(carrier)]) != NULL ? strlen(carrier) + 1 : 0;
                list_append(&keys, key, strlen(key));
            }
        }
        char *joined = words_joined(&keys, 0, keys.count, ", ");
        if (keys.count > 0) {
            tell("new with '%s', which nobody is asked for by itself: %s", carrier, joined);
        }
        free(joined);
        list_release(&keys);
    }
}

/** Answers 0 when nobody can tell who uses what is new. */
static int judge_offers(core_check *check, const offers_compared *offers, user_list *users) {
    passing held = {.repository = check->repository,
                    .reading = check->reading,
                    .lists = check->lists,
                    .self = check->self,
                    .offered = &offers->now,
                    .users = users};
    size_t findings = check->findings;
    if (offers->anew.count > 0 && !users_ask(users)) {
        return 0;
    }
    for (size_t at = 0; at < offers->anew.count; at++) {
        judge_part(check, &held, &offers->anew.items[at]);
    }
    tell_carried(&offers->carried);
    if (check->findings > findings) {
        users_say_unreadable(users, check->self->place);
    }
    passing_release(&held);
    return 1;
}

/** Says that layers.txt tells no place where the repo offers something, since then only its texts are read. */
static void tell_unoffered(const core_check *check) {
    if (!surface_has_place(check->lists, check->self)) {
        printf("::notice title=neutral::layers.txt has no `functions` or `members` line for %s, so nobody is asked for what its "
               "headers offer\n",
               check->self->place);
    }
}

static void release_check(core_check *released) {
    list_release(&released->changed);
    list_release(&released->deleted);
    release_counts(&released->names);
}

static int judge(core_check *check, const char *base, user_list *users) {
    offers_compared offers = {0};
    if (!find_changes(check, base) || !count_changes(check, base) || !judge_filters(check)) {
        say("git does not tell what changed since %s", base);
        return 2;
    }
    judge_names(check);
    judge_dependencies(check);
    int is_judged = compare_offers(check, base, users, &offers) && judge_offers(check, &offers, users);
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
    *check = (core_check){.repository = repository, .is_strict = is_strict, .lists = lists, .self = lists_self(lists, repository)};
    char *base = check->self == NULL ? NULL : base_of(repository, is_strict);
    if (check->self != NULL && base == NULL) {
        say("%s knows no origin/main to compare with. Fix: git fetch origin", repository);
    }
    return base;
}

/** Judges what stands beside the commit too, where anything does. */
static int judge_the_rest(const core_check *of_commit, const char *base, user_list *users) {
    int differs = checkout_differs(of_commit->repository);
    if (differs <= 0) {
        return differs == 0 ? 0 : 2;
    }
    core_check check = {.repository = of_commit->repository,
                        .reading = READS_CHECKOUT,
                        .is_strict = of_commit->is_strict,
                        .lists = of_commit->lists,
                        .self = of_commit->self};
    tell("the same with what the checkout holds beside its commit:");
    char *rest_base = base_of_rest(of_commit, base);
    int code = rest_base == NULL ? 2 : judge(&check, rest_base, users);
    free(rest_base);
    release_check(&check);
    return code;
}

int check_run(const char *repository, const decision_lists *lists, int is_strict, user_list *users) {
    core_check check;
    char *base = check_begun(&check, repository, lists, is_strict);
    int code = 2;
    if (base != NULL) {
        tell_unoffered(&check);
        int of_commit = judge(&check, base, users);
        int of_rest = judge_the_rest(&check, base, users);
        code = of_commit > of_rest ? of_commit : of_rest;
    }
    free(base);
    release_check(&check);
    return code;
}

static int offers_anew(const core_check *check, const char *base) {
    offers_compared offers = {0};
    int answer = compare_offers(check, base, NULL, &offers) ? offers.anew.count > 0 || offers.may_change : -1;
    offers_compared_release(&offers);
    return answer;
}

int check_offers_anew(const char *repository, const decision_lists *lists, int is_strict) {
    core_check check;
    char *base = check_begun(&check, repository, lists, is_strict);
    int answer = base == NULL ? -1 : offers_anew(&check, base);
    if (answer == 0) {
        char *rest_base = base_of_rest(&check, base);
        check.reading = READS_CHECKOUT;
        answer = rest_base == NULL ? -1 : offers_anew(&check, rest_base);
        free(rest_base);
    }
    free(base);
    return answer;
}
