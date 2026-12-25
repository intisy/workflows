#include "release.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "changes.h"
#include "git.h"
#include "judge.h"

/** Begins the line that says which commit of which checkout a release is built from. */
#define FROM "from"

#define OTHER_FILES "status --porcelain -z --untracked-files=normal --ignore-submodules=none"

/** A checkout with what its last commit says; `numbers` and `verdicts` stand beside the programs of the record. */
typedef struct {
    const char *repository;
    char *head;
    text held;
    released_record record;
    char **numbers;
    program_verdict *verdicts;
} checkout;

typedef struct {
    checkout *items;
    size_t count;
} checkout_set;

static int checkout_read(const char *repository, checkout *into) {
    into->repository = repository;
    into->head = git_line(repository, "rev-parse HEAD");
    if (into->head == NULL || file_at(repository, into->head, RECORD_FILE, &into->held) != FILE_READ) {
        fprintf(stderr, "released-numbers: %s holds no commit with a %s\n", repository, RECORD_FILE);
        return 0;
    }
    return record_read(into->held.bytes, &into->record);
}

static void print_verdict(const released_program *program, const char *number, program_verdict verdict) {
    printf("%s %s %s", program->id, number, verdict == PROGRAM_KEPT ? "kept" : "raised");
    for (size_t at = 0; at < program->without.count; at++) {
        printf("%s%s", at == 0 ? " without " : " ", program->without.items[at]);
    }
    printf("\n");
}

static int checkout_judged(checkout *judged) {
    int is_accepted = 1;
    size_t count = judged->record.count;
    judged->numbers = memory_grown(NULL, count, sizeof *judged->numbers);
    judged->verdicts = memory_grown(NULL, count, sizeof *judged->verdicts);
    for (size_t at = 0; at < count; at++) {
        const released_program *program = &judged->record.programs[at];
        judged->verdicts[at] =
            program_judged(judged->repository, &judged->record, program, judged->head, &judged->numbers[at]);
        if (judged->verdicts[at] == PROGRAM_REFUSED) {
            is_accepted = 0;
        } else {
            print_verdict(program, judged->numbers[at], judged->verdicts[at]);
        }
    }
    return is_accepted;
}

/** The number a program has at the commit of a judged checkout, NULL when its record does not hold it. */
static const char *number_now(const checkout *judged, const char *id) {
    for (size_t at = 0; at < judged->record.count; at++) {
        if (strcmp(judged->record.programs[at].id, id) == 0) {
            return judged->numbers[at];
        }
    }
    return NULL;
}

static void checkout_release(checkout *released) {
    for (size_t at = 0; released->numbers != NULL && at < released->record.count; at++) {
        free(released->numbers[at]);
    }
    free(released->numbers);
    free(released->verdicts);
    record_release(&released->record);
    free(released->head);
    text_release(&released->held);
}

/** Whether no program of the set has a number that one of its id had when it was retired, or a lower one. */
static int is_no_number_used_again(const checkout_set *set, const checkout *retiring) {
    const number_list *retired = &retiring->record.retired;
    int is_new = 1;
    for (size_t at = 0; at < retired->ids.count; at++) {
        version last;
        version_read(retired->numbers.items[at], &last);
        for (size_t place = 0; place < set->count; place++) {
            const char *number = number_now(&set->items[place], retired->ids.items[at]);
            version now;
            if (number != NULL && version_read(number, &now) && version_compared(&now, &last) <= 0) {
                fprintf(stderr, "released-numbers: %s was retired with %s and comes back with %s\n",
                        retired->ids.items[at], retired->numbers.items[at], number);
                is_new = 0;
            }
        }
    }
    return is_new;
}

/** Reads and judges every checkout, each one's refusals said before the answer. */
static int set_judged(char **repositories, size_t count, checkout_set *into) {
    int is_accepted = 1;
    into->items = memory_grown(NULL, count, sizeof *into->items);
    into->count = count;
    memset(into->items, 0, count * sizeof *into->items);
    for (size_t at = 0; at < count; at++) {
        int is_judged = checkout_read(repositories[at], &into->items[at]) && checkout_judged(&into->items[at]);
        is_accepted = is_judged && is_accepted;
    }
    for (size_t at = 0; is_accepted && at < count; at++) {
        is_accepted = is_no_number_used_again(into, &into->items[at]);
    }
    return is_accepted;
}

static void set_release(checkout_set *released) {
    for (size_t at = 0; at < released->count; at++) {
        checkout_release(&released->items[at]);
    }
    free(released->items);
}

static int take_program(const char *line, number_list *into) {
    text_list words = line_words(line);
    int is_taken = words.count == 0 || (words.count == 2 && !list_holds(&into->ids, words.items[0]));
    if (!is_taken) {
        fprintf(stderr, "released-numbers: a release is told as one line `<id> <number>` for each program, not `%s`\n",
                line);
    } else if (words.count == 2) {
        numbers_append(into, words.items[0], words.items[1]);
    }
    list_release(&words);
    return is_taken;
}

static int programs_read(const char *path, number_list *into) {
    text held = {0};
    int is_read = file_read(path, &held) == FILE_READ;
    if (!is_read) {
        fprintf(stderr, "released-numbers: %s cannot be read\n", path);
    }
    text_list lines = text_lines(held.bytes);
    for (size_t at = 0; is_read && at < lines.count; at++) {
        is_read = take_program(lines.items[at], into);
    }
    if (is_read && into->ids.count == 0) {
        fprintf(stderr, "released-numbers: %s names no program\n", path);
        is_read = 0;
    }
    list_release(&lines);
    text_release(&held);
    return is_read;
}

/** The number a program was retired with in one of the checkouts, NULL for one that was not. */
static const char *retired_number(const checkout_set *set, const char *id) {
    const char *number = NULL;
    for (size_t at = 0; number == NULL && at < set->count; at++) {
        number = numbers_find(&set->items[at].record.retired, id);
    }
    return number;
}

static size_t recorded_times(const checkout_set *set, const char *id) {
    size_t times = 0;
    for (size_t at = 0; at < set->count; at++) {
        times += record_program(&set->items[at].record, id) != NULL;
    }
    return times;
}

/** Whether a release holds a program under the number expected, NULL for one it must not hold. */
static int is_told(const number_list *programs, const char *release, const char *id, const char *expected) {
    const char *told = numbers_find(programs, id);
    if (told == expected || (told != NULL && expected != NULL && strcmp(told, expected) == 0)) {
        return 1;
    }
    fprintf(stderr, "released-numbers: %s: %s holds %s, and its checkout says %s\n", id, release,
            told == NULL ? "none" : told, expected == NULL ? "it was never released" : expected);
    return 0;
}

/** Whether each program stands in one record; `is_last` lets one be retired instead, with the number it has there. */
static int is_each_recorded_once(const checkout_set *set, const number_list *programs, int is_last) {
    int is_once = 1;
    for (size_t at = 0; at < programs->ids.count; at++) {
        size_t times = recorded_times(set, programs->ids.items[at]);
        const char *retired = is_last && times == 0 ? retired_number(set, programs->ids.items[at]) : NULL;
        if (retired != NULL) {
            is_once = is_told(programs, "the last release", programs->ids.items[at], retired) && is_once;
        } else if (times != 1) {
            fprintf(stderr, "released-numbers: %s stands in the %s of %s of these checkouts\n", programs->ids.items[at],
                    RECORD_FILE, times == 0 ? "none" : "more than one");
            is_once = 0;
        }
    }
    return is_once;
}

/** What the last release may hold of a program no release holds by its own record: one retired in another checkout. */
static const char *moved_number(const checkout_set *set, const number_list *last, const char *id) {
    return numbers_find(last, id) == NULL ? NULL : retired_number(set, id);
}

static int is_last_release(const checkout_set *set, const number_list *last) {
    int is_same = is_each_recorded_once(set, last, 1);
    for (size_t at = 0; at < set->count; at++) {
        const released_record *record = &set->items[at].record;
        for (size_t place = 0; place < record->count; place++) {
            const released_program *program = &record->programs[place];
            const char *number = is_released(program) ? program->number : moved_number(set, last, program->id);
            is_same = is_told(last, "the last release", program->id, number) && is_same;
        }
    }
    return is_same;
}

static int is_made_of(const checkout_set *set, const number_list *made) {
    int is_same = is_each_recorded_once(set, made, 0);
    for (size_t at = 0; at < set->count; at++) {
        const checkout *held = &set->items[at];
        for (size_t place = 0; place < held->record.count; place++) {
            is_same = is_told(made, "the release", held->record.programs[place].id, held->numbers[place]) && is_same;
        }
    }
    return is_same;
}

static char *record_of_release(const checkout *held) {
    char *written = text_joined(held->held.bytes, "", "");
    for (size_t at = 0; at < held->record.count; at++) {
        if (held->verdicts[at] == PROGRAM_RAISED) {
            char *rewritten =
                record_rewritten(written, &held->record.programs[at], held->numbers[at], held->head);
            free(written);
            written = rewritten;
        }
    }
    return written;
}

static int is_any_raised(const checkout *held) {
    int is_raised = 0;
    for (size_t at = 0; at < held->record.count; at++) {
        is_raised = is_raised || held->verdicts[at] == PROGRAM_RAISED;
    }
    return is_raised;
}

/** Writes the record of a checkout with a raised program; any other keeps the file it has, its line ends included. */
static int record_written(const checkout *held) {
    if (!is_any_raised(held)) {
        return 1;
    }
    char *bytes = record_of_release(held);
    char *path = text_joined(held->repository, "/", RECORD_FILE);
    FILE *file = fopen(path, "wb");
    int is_written = file != NULL && fwrite(bytes, 1, strlen(bytes), file) == strlen(bytes);
    is_written = file != NULL && fclose(file) == 0 && is_written;
    if (!is_written) {
        fprintf(stderr, "released-numbers: %s cannot be written\n", path);
    }
    free(path);
    free(bytes);
    return is_written;
}

/** Whether a checkout holds what its commit does: a file changed, added or lost since would be in the build alone. */
static int is_clean(const char *repository) {
    text_list left = {0};
    int is_told = git_items(repository, OTHER_FILES, &left);
    if (!is_told || left.count > 0) {
        fprintf(stderr, "released-numbers: %s holds other files than its last commit: %s\n"
                        "  Fix: commit or restore them, a released.txt that `after` wrote before it failed too\n",
                repository, is_told ? left.items[0] : "git cannot tell which");
    }
    int is_clean = is_told && left.count == 0;
    list_release(&left);
    return is_clean;
}

static int are_clean(char **repositories, size_t count) {
    int are_all = 1;
    for (size_t at = 0; at < count; at++) {
        are_all = is_clean(repositories[at]) && are_all;
    }
    return are_all;
}

int release_checked(const char *repository) {
    char *alone = text_joined(repository, "", "");
    checkout_set set = {0};
    int is_accepted = set_judged(&alone, 1, &set);
    set_release(&set);
    free(alone);
    return is_accepted;
}

int release_begun(const char *last, char **repositories, size_t count) {
    number_list programs = {0};
    checkout_set set = {0};
    int is_accepted = programs_read(last, &programs) && are_clean(repositories, count) &&
                      set_judged(repositories, count, &set) && is_last_release(&set, &programs);
    for (size_t at = 0; is_accepted && at < set.count; at++) {
        printf("%s %s %s\n", FROM, set.items[at].head, set.items[at].repository);
    }
    set_release(&set);
    numbers_release(&programs);
    return is_accepted;
}

/** Takes the commit and the path of each checkout out of what `release_begun` printed. */
static int begin_read(const char *path, text_list *commits, text_list *repositories) {
    text held = {0};
    int is_read = file_read(path, &held) == FILE_READ;
    text_list lines = text_lines(held.bytes);
    for (size_t at = 0; at < lines.count; at++) {
        text_list words = line_words(lines.items[at]);
        if (words.count > 2 && strcmp(words.items[0], FROM) == 0) {
            const char *place = strstr(lines.items[at], words.items[1]) + strlen(words.items[1]) + 1;
            list_append(commits, words.items[1], strlen(words.items[1]));
            list_append(repositories, place, strlen(place));
        }
        list_release(&words);
    }
    list_release(&lines);
    text_release(&held);
    if (!is_read || commits->count == 0) {
        fprintf(stderr, "released-numbers: %s is not what `before` printed when it passed\n", path);
        return 0;
    }
    return 1;
}

static int is_built_from(const checkout_set *set, const text_list *commits) {
    int is_same = 1;
    for (size_t at = 0; at < set->count; at++) {
        if (strcmp(set->items[at].head, commits->items[at]) != 0) {
            fprintf(stderr, "released-numbers: %s was at %s when the release began and is at %s now\n",
                    set->items[at].repository, commits->items[at], set->items[at].head);
            is_same = 0;
        }
    }
    return is_same;
}

int release_recorded(const char *made, const char *begun) {
    number_list programs = {0};
    text_list commits = {0};
    text_list repositories = {0};
    checkout_set set = {0};
    int is_accepted = programs_read(made, &programs) && begin_read(begun, &commits, &repositories) &&
                      are_clean(repositories.items, repositories.count) &&
                      set_judged(repositories.items, repositories.count, &set) && is_built_from(&set, &commits) &&
                      is_made_of(&set, &programs);
    for (size_t at = 0; is_accepted && at < set.count; at++) {
        is_accepted = record_written(&set.items[at]);
    }
    set_release(&set);
    list_release(&commits);
    list_release(&repositories);
    numbers_release(&programs);
    return is_accepted;
}
