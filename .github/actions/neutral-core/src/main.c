#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "git.h"
#include "layers.h"
#include "names.h"
#include "offers.h"
#include "record.h"

#define WORKFLOW_PATH ".github/workflows/test.yml"
#define USAGE \
    "usage: neutral-core <checkout> <folder of names.txt and layers.txt> [--record]\n" \
    "       neutral-core --core-repos <folder of names.txt and layers.txt>\n"

typedef struct {
    const char *repository;
    layer_map layers;
    name_list names;
    const layered_repo *self;
    text_list files;
    record held;
    int has_record;
    /** What the tree holds today, as the entries a record would have. */
    record found;
    size_t findings;
} core_check;

static text file_of(const core_check *check, const char *path, file_outcome *outcome) {
    text held = {0};
    char *full = text_joined(check->repository, "/", path);
    *outcome = file_read(full, &held);
    free(full);
    return held;
}

/** @implNote The README on the default branch is rendered from CONTENT.md, which is read, and ignored elsewhere. */
static int is_generated(const core_check *check, const char *path) {
    return strcmp(path, "README.md") == 0 && git_ignores(check->repository, path);
}

static void find_in_file(const core_check *check, const char *path, const text *held, hit_list *hits) {
    names_find(&check->names, check->self->layer, path, strlen(path), hits);
    for (size_t at = 0; at < hits->count; at++) {
        hits->items[at].line = 0;
    }
    if (strcmp(path, RECORD_PATH) == 0) {
        char *kept = record_without_places(held->bytes);
        names_find(&check->names, check->self->layer, kept, strlen(kept), hits);
        free(kept);
    } else {
        names_find(&check->names, check->self->layer, held->bytes, held->length, hits);
    }
}

static void report_hits(const char *path, const hit_list *hits) {
    for (size_t at = 0; at < hits->count; at++) {
        if (hits->items[at].line == 0) {
            fprintf(stderr, "%s: its path holds '%s'\n", path, hits->items[at].shown);
        } else {
            fprintf(stderr, "%s:%zu: names '%s'\n", path, hits->items[at].line, hits->items[at].shown);
        }
    }
}

static void judge_names_in(core_check *check, const char *path) {
    hit_list hits = {0};
    file_outcome outcome;
    text held = file_of(check, path, &outcome);
    if (outcome == FILE_UNREADABLE) {
        fprintf(stderr, "%s: cannot be read, so nothing says what it names\n", path);
        check->findings++;
    } else if (outcome == FILE_READ && !is_generated(check, path)) {
        find_in_file(check, path, &held, &hits);
    }
    size_t known = record_times(&check->held, ENTRY_KNOWN, path, "");
    if (hits.count > known) {
        report_hits(path, &hits);
        fprintf(stderr, "%s: %zu names, and %zu are recorded. Fix: take out what was added\n", path, hits.count,
                known);
        check->findings++;
    }
    if (hits.count > 0) {
        record_append(&check->found, ENTRY_KNOWN, path, "", "", hits.count);
    }
    hits_release(&hits);
    text_release(&held);
}

static int is_offered_in(const core_check *check, const offered_place *offer, const char *path) {
    return strcmp(offer->place, check->self->place) == 0 && starts_with(path, offer->path_start) &&
           ends_with(path, offer->is_members ? ".c" : ".h");
}

static text_list offers_in(const core_check *check, const char *path) {
    text_list offered = {0};
    for (size_t at = 0; at < check->layers.offer_count; at++) {
        const offered_place *offer = &check->layers.offers[at];
        if (is_offered_in(check, offer, path)) {
            file_outcome outcome;
            text held = file_of(check, path, &outcome);
            (offer->is_members ? offers_of_reader : offers_of_header)(held.bytes, &offered);
            text_release(&held);
        }
    }
    return offered;
}

static void judge_offers_in(core_check *check, const char *path) {
    text_list offered = offers_in(check, path);
    for (size_t at = 0; at < offered.count; at++) {
        const char *item = offered.items[at];
        int is_answered = record_times(&check->held, ENTRY_USED, path, item) > 0;
        if (!is_answered && record_times(&check->held, ENTRY_OPEN, path, item) == 0) {
            fprintf(stderr,
                    "%s: offers '%s', and nothing says who uses it. Fix: name two users that share nothing in "
                    RECORD_PATH ", `used %s %s | <one> | <another>`, or leave it with the one it serves\n",
                    path, item, path, item);
            check->findings++;
        }
        record_append(&check->found, is_answered ? ENTRY_USED : ENTRY_OPEN, path, item, "", 1);
    }
    list_release(&offered);
}

static void report_entry(const record_entry *entry, const char *what) {
    fprintf(stderr, RECORD_PATH ": %s%s%s %s\n", entry->path, entry->item[0] == '\0' ? "" : " ", entry->item, what);
}

/** What the record holds beyond the tree has to go, or a later change could fill it again unseen. */
static void judge_slack(core_check *check) {
    for (size_t at = 0; at < check->held.count; at++) {
        const record_entry *entry = &check->held.entries[at];
        size_t today = record_times(&check->found, entry->kind, entry->path, entry->item);
        if (today < entry->times) {
            char what[160];
            snprintf(what, sizeof what, "is recorded %zu times and stands %zu times. Fix: lower it, or run --record",
                     entry->times, today);
            report_entry(entry, what);
            check->findings++;
        }
    }
}

static void judge_against_earlier(core_check *check, const record *earlier, const char *commit) {
    for (size_t at = 0; at < check->held.count; at++) {
        const record_entry *entry = &check->held.entries[at];
        int is_compared = entry->kind == ENTRY_OPEN ||
                          (entry->kind == ENTRY_KNOWN && earlier->names_version == check->held.names_version);
        size_t before = record_times(earlier, entry->kind, entry->path, entry->item);
        if (is_compared && entry->times > before) {
            char what[160];
            snprintf(what, sizeof what, "was raised to %zu, %.12s had %zu. Fix: clear the place, a record only shrinks",
                     entry->times, commit, before);
            report_entry(entry, what);
            check->findings++;
        }
    }
}

/**
 * @implNote Every record this branch ever had is compared, not only the last, so a raise that was once pushed stays
 * refused, and taking it back is enough to be green again.
 */
static void judge_history(core_check *check) {
    text_list commits = {0};
    if (!git_commits_of(check->repository, RECORD_PATH, &commits)) {
        fprintf(stderr, "neutral-core: git tells no history of " RECORD_PATH "\n");
        check->findings++;
    }
    for (size_t at = 0; at < commits.count; at++) {
        text held = {0};
        record earlier = {0};
        if (git_file_at(check->repository, commits.items[at], RECORD_PATH, &held) &&
            record_read(held.bytes, &earlier)) {
            judge_against_earlier(check, &earlier, commits.items[at]);
        }
        record_release(&earlier);
        text_release(&held);
    }
    list_release(&commits);
}

static void judge_dependency(core_check *check, const char *identity) {
    const layered_repo *repo = layers_repo(&check->layers, identity);
    if (repo == NULL || repo->layer > check->self->layer) {
        fprintf(stderr, "repo.json: holds %s, %s. Fix: a core repo stands on its own layer and those below\n",
                identity, repo == NULL ? "which layers.txt places nowhere" : repo->place);
        check->findings++;
    }
}

static void judge_dependencies(core_check *check) {
    file_outcome outcome;
    text held = file_of(check, "repo.json", &outcome);
    for (const char *at = strstr(held.bytes, "\"git:"); at != NULL; at = strstr(at, "\"git:")) {
        at++;
        char *identity = text_copy(at, strcspn(at, "\""));
        judge_dependency(check, identity);
        free(identity);
    }
    if (strstr(held.bytes, "\"url\"") != NULL) {
        fprintf(stderr, "repo.json: a dependency by url tells no layer. Fix: name it by its id\n");
        check->findings++;
    }
    text_release(&held);
}

/** Whether a job calls the check at a commit and reads its lists there too, not those of an older one. */
static int calls_the_check(const char *workflow) {
    static const char CALL[] = "/neutral-core.yml@";
    const char *call = strstr(workflow, CALL);
    if (call == NULL) {
        return 0;
    }
    const char *pinned = call + strlen(CALL);
    char *commit = text_copy(pinned, strcspn(pinned, " \r\n"));
    char *input = text_joined("commit:", " ", commit);
    int is_same = commit[0] != '\0' && strstr(call, input) != NULL;
    free(input);
    free(commit);
    return is_same;
}

static int promotion_waits(const char *workflow) {
    const char *promotion = strstr(workflow, "\n  promote:");
    const char *needs = promotion == NULL ? NULL : strstr(promotion, "needs:");
    if (needs == NULL) {
        return 0;
    }
    char *awaited = text_copy(needs, strcspn(needs, "]"));
    int waits = strstr(awaited, "neutral") != NULL;
    free(awaited);
    return waits;
}

static void judge_wiring(core_check *check) {
    file_outcome outcome;
    text held = file_of(check, WORKFLOW_PATH, &outcome);
    if (!calls_the_check(held.bytes) || !promotion_waits(held.bytes)) {
        fprintf(stderr, WORKFLOW_PATH ": its promotion does not wait for this check. Fix: a job `neutral` that calls "
                                      "neutral-core.yml, its `commit` the one it is pinned to, and is named in the "
                                      "`needs` of `promote`\n");
        check->findings++;
    }
    text_release(&held);
}

static int is_same_list(const core_check *check) {
    return check->has_record && check->held.names_version == check->names.version;
}

static void judge(core_check *check) {
    for (size_t at = 0; at < check->files.count; at++) {
        judge_names_in(check, check->files.items[at]);
    }
    for (size_t at = 0; at < check->files.count; at++) {
        judge_offers_in(check, check->files.items[at]);
    }
    if (check->has_record && !is_same_list(check)) {
        fprintf(stderr, RECORD_PATH ": made with list %d, and this is %d. Fix: write it again with --record\n",
                check->held.names_version, check->names.version);
        check->findings++;
    }
    judge_slack(check);
    judge_history(check);
    judge_dependencies(check);
    judge_wiring(check);
}

static size_t recorded_next(const core_check *check, const record_entry *entry) {
    size_t recorded = record_times(&check->held, entry->kind, entry->path, entry->item);
    int is_first = !check->has_record || (entry->kind == ENTRY_KNOWN && !is_same_list(check));
    return is_first || entry->times < recorded ? entry->times : recorded;
}

/** What was recorded, lowered to today; the first record, and one for a new list of names, is today's own. */
static record next_record(const core_check *check) {
    record next = {0};
    next.names_version = check->names.version;
    for (size_t at = 0; at < check->found.count; at++) {
        const record_entry *entry = &check->found.entries[at];
        size_t times = recorded_next(check, entry);
        if (times > 0 && entry->kind != ENTRY_USED) {
            record_append(&next, entry->kind, entry->path, entry->item, "", times);
        }
    }
    for (size_t at = 0; at < check->held.count; at++) {
        const record_entry *entry = &check->held.entries[at];
        if (entry->kind == ENTRY_USED && record_times(&check->found, ENTRY_USED, entry->path, entry->item) > 0) {
            record_append(&next, ENTRY_USED, entry->path, entry->item, entry->answers, 1);
        }
    }
    return next;
}

static int write_file(const char *path, const char *bytes) {
    FILE *file = fopen(path, "wb");
    if (file == NULL) {
        return 0;
    }
    int is_written = fwrite(bytes, 1, strlen(bytes), file) == strlen(bytes);
    return fclose(file) == 0 && is_written;
}

static int write_record(const core_check *check) {
    record next = next_record(check);
    if (next.count == 0 && !check->has_record) {
        puts("neutral-core: nothing to record");
        return 0;
    }
    char *path = text_joined(check->repository, "/", RECORD_PATH);
    char *written = record_written(&next);
    int is_written = write_file(path, written);
    puts(is_written ? "neutral-core: wrote " RECORD_PATH : "neutral-core: cannot write " RECORD_PATH);
    free(written);
    free(path);
    record_release(&next);
    return is_written ? 0 : 2;
}

static int find_self(core_check *check) {
    text_list identities = {0};
    git_identities(check->repository, &identities);
    for (size_t at = 0; at < identities.count && check->self == NULL; at++) {
        check->self = layers_repo(&check->layers, identities.items[at]);
    }
    list_release(&identities);
    return check->self != NULL && check->self->is_core;
}

static int read_held_record(core_check *check) {
    file_outcome outcome;
    text held = file_of(check, RECORD_PATH, &outcome);
    check->has_record = outcome == FILE_READ;
    int is_sound = record_read(held.bytes, &check->held);
    text_release(&held);
    return is_sound;
}

static int read_data(const char *directory, core_check *check) {
    char *layers_path = text_joined(directory, "/", "layers.txt");
    char *names_path = text_joined(directory, "/", "names.txt");
    int is_read = layers_read(layers_path, &check->layers) &&
                  names_read(names_path, &check->layers.names, &check->names);
    if (!is_read) {
        fprintf(stderr, "neutral-core: %s holds no usable names.txt and layers.txt\n", directory);
    }
    free(layers_path);
    free(names_path);
    return is_read;
}

static int prepare(core_check *check) {
    if (git_is_shallow(check->repository)) {
        fprintf(stderr, "neutral-core: %s is no checkout with its whole history. Fix: fetch it whole\n",
                check->repository);
        return 0;
    }
    if (!find_self(check)) {
        fprintf(stderr, "neutral-core: layers.txt lists no core repo with the first commit of %s\n",
                check->repository);
        return 0;
    }
    if (!git_files(check->repository, &check->files) || check->files.count == 0) {
        fprintf(stderr, "neutral-core: git lists no files in %s, so nothing was checked\n", check->repository);
        return 0;
    }
    return read_held_record(check);
}

static size_t known_names(const core_check *check) {
    size_t times = 0;
    for (size_t at = 0; at < check->held.count; at++) {
        times += check->held.entries[at].kind == ENTRY_KNOWN ? check->held.entries[at].times : 0;
    }
    return times;
}

static int answer(const core_check *check) {
    if (check->findings > 0) {
        fprintf(stderr, "neutral-core: %zu findings in %s\n", check->findings, check->self->place);
        return 1;
    }
    printf("neutral-core: %s, %zu files against %zu names: nothing new, %zu known places left\n", check->self->place,
           check->files.count, check->names.count, known_names(check));
    return 0;
}

static int run(const char *repository, const char *directory, int records) {
    core_check check = {0};
    check.repository = repository;
    int code = 2;
    if (read_data(directory, &check) && prepare(&check)) {
        judge(&check);
        code = records ? write_record(&check) : answer(&check);
    }
    list_release(&check.files);
    record_release(&check.held);
    record_release(&check.found);
    names_release(&check.names);
    layers_release(&check.layers);
    return code;
}

static int print_core_repos(const char *directory) {
    core_check check = {0};
    int is_read = read_data(directory, &check);
    for (size_t at = 0; is_read && at < check.layers.repo_count; at++) {
        if (check.layers.repos[at].is_core) {
            puts(check.layers.repos[at].place);
        }
    }
    names_release(&check.names);
    layers_release(&check.layers);
    return is_read ? 0 : 2;
}

int main(int argument_count, char **arguments) {
    if (argument_count == 3 && strcmp(arguments[1], "--core-repos") == 0) {
        return print_core_repos(arguments[2]);
    }
    int records = argument_count == 4 && strcmp(arguments[3], "--record") == 0;
    if (argument_count != 3 && !records) {
        fputs(USAGE, stderr);
        return 2;
    }
    return run(arguments[1], arguments[2], records);
}
