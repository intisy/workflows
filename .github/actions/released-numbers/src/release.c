#include "release.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "changes.h"
#include "git.h"
#include "judge.h"

/** A checkout with what its last commit says; `numbers` and `verdicts` stand beside the programs of the record. */
typedef struct {
    const char *repository;
    char *head;
    char *bytes;
    released_record record;
    char **numbers;
    program_verdict *verdicts;
} checkout;

typedef struct {
    checkout *items;
    size_t count;
} checkout_set;

/** The programs of a release: ids and numbers side by side. */
typedef struct {
    text_list ids;
    text_list numbers;
} program_list;

static int checkout_read(const char *repository, checkout *into) {
    into->repository = repository;
    into->head = git_line(repository, "rev-parse HEAD");
    into->bytes = into->head == NULL ? NULL : file_at(repository, into->head, RECORD_FILE);
    if (into->bytes == NULL) {
        fprintf(stderr, "released-numbers: %s holds no commit with a %s\n", repository, RECORD_FILE);
        return 0;
    }
    return record_read(into->bytes, &into->record);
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

static void checkout_release(checkout *released) {
    for (size_t at = 0; released->numbers != NULL && at < released->record.count; at++) {
        free(released->numbers[at]);
    }
    free(released->numbers);
    free(released->verdicts);
    record_release(&released->record);
    free(released->head);
    free(released->bytes);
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
    return is_accepted;
}

static void set_release(checkout_set *released) {
    for (size_t at = 0; at < released->count; at++) {
        checkout_release(&released->items[at]);
    }
    free(released->items);
}

static int take_program(const char *line, program_list *into) {
    text_list words = line_words(line);
    int is_taken = words.count == 0 || (words.count == 2 && !list_holds(&into->ids, words.items[0]));
    if (!is_taken) {
        fprintf(stderr, "released-numbers: a release is told as one line `<id> <number>` for each program, not `%s`\n",
                line);
    } else if (words.count == 2) {
        list_append(&into->ids, words.items[0], strlen(words.items[0]));
        list_append(&into->numbers, words.items[1], strlen(words.items[1]));
    }
    list_release(&words);
    return is_taken;
}

static int programs_read(const char *path, program_list *into) {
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

static void programs_release(program_list *released) {
    list_release(&released->ids);
    list_release(&released->numbers);
}

static const char *number_in(const program_list *programs, const char *id) {
    for (size_t at = 0; at < programs->ids.count; at++) {
        if (strcmp(programs->ids.items[at], id) == 0) {
            return programs->numbers.items[at];
        }
    }
    return NULL;
}

static size_t recorded_times(const checkout_set *set, const char *id) {
    size_t times = 0;
    for (size_t at = 0; at < set->count; at++) {
        times += record_program(&set->items[at].record, id) != NULL;
    }
    return times;
}

static int is_each_recorded_once(const checkout_set *set, const program_list *programs) {
    int is_once = 1;
    for (size_t at = 0; at < programs->ids.count; at++) {
        size_t times = recorded_times(set, programs->ids.items[at]);
        if (times != 1) {
            fprintf(stderr, "released-numbers: %s stands in the %s of %s of these checkouts\n", programs->ids.items[at],
                    RECORD_FILE, times == 0 ? "none" : "more than one");
            is_once = 0;
        }
    }
    return is_once;
}

/** Whether a release holds a program under the number expected, NULL for one it must not hold. */
static int is_told(const program_list *programs, const char *release, const char *id, const char *expected) {
    const char *told = number_in(programs, id);
    if (told == expected || (told != NULL && expected != NULL && strcmp(told, expected) == 0)) {
        return 1;
    }
    fprintf(stderr, "released-numbers: %s: %s holds %s, and its checkout says %s\n", id, release,
            told == NULL ? "none" : told, expected == NULL ? "it was never released" : expected);
    return 0;
}

static int is_last_release(const checkout_set *set, const program_list *last) {
    int is_same = is_each_recorded_once(set, last);
    for (size_t at = 0; at < set->count; at++) {
        const released_record *record = &set->items[at].record;
        for (size_t place = 0; place < record->count; place++) {
            const released_program *program = &record->programs[place];
            const char *number = is_released(program) ? program->number : NULL;
            is_same = is_told(last, "the last release", program->id, number) && is_same;
        }
    }
    return is_same;
}

static int is_made_of(const checkout_set *set, const program_list *made) {
    int is_same = is_each_recorded_once(set, made);
    for (size_t at = 0; at < set->count; at++) {
        const checkout *held = &set->items[at];
        for (size_t place = 0; place < held->record.count; place++) {
            is_same = is_told(made, "the release", held->record.programs[place].id, held->numbers[place]) && is_same;
        }
    }
    return is_same;
}

static char *record_of_release(const checkout *held) {
    char *written = text_joined(held->bytes, "", "");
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

static int record_written(const checkout *held) {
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

int release_checked(const char *repository) {
    char *alone = text_joined(repository, "", "");
    checkout_set set = {0};
    int is_accepted = set_judged(&alone, 1, &set);
    set_release(&set);
    free(alone);
    return is_accepted;
}

int release_begun(const char *last, char **repositories, size_t count) {
    program_list programs = {0};
    checkout_set set = {0};
    int is_accepted = programs_read(last, &programs) && set_judged(repositories, count, &set) &&
                      is_last_release(&set, &programs);
    set_release(&set);
    programs_release(&programs);
    return is_accepted;
}

int release_recorded(const char *made, char **repositories, size_t count) {
    program_list programs = {0};
    checkout_set set = {0};
    int is_accepted =
        programs_read(made, &programs) && set_judged(repositories, count, &set) && is_made_of(&set, &programs);
    for (size_t at = 0; is_accepted && at < set.count; at++) {
        is_accepted = record_written(&set.items[at]);
    }
    set_release(&set);
    programs_release(&programs);
    return is_accepted;
}
