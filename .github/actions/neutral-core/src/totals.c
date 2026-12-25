#include "totals.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "git.h"

typedef struct {
    const char *repository;
    const decision_lists *lists;
    const layered_repo *self;
    /** What the counted files' paths begin with, empty for all. */
    const char *path_start;
    /** Whether to pass over a name where an allowance for some files alone covers it, whose own bound is judged. */
    int is_uncovered_only;
    size_t *times;
} name_count;

static void count_in(const name_count *count, const char *path, const char *bytes, size_t length) {
    hit_list hits = {0};
    names_find(&count->lists->names, count->self->layer, path, bytes, length, &hits);
    for (size_t at = 0; at < hits.count; at++) {
        const char *shown = count->lists->names.items[hits.items[at].name].shown;
        if (!count->is_uncovered_only || !answers_cover_part(&count->lists->answers, count->self->place, shown, path)) {
            count->times[hits.items[at].name]++;
        }
    }
    hits_release(&hits);
}

static int count_file(const name_count *count, const char *path) {
    text held = {0};
    char *full = text_joined(count->repository, "/", path);
    int is_read = file_read(full, &held) == FILE_READ;
    if (is_read) {
        count_in(count, path, held.bytes, held.length);
        count_in(count, path, path, strlen(path));
    } else {
        fprintf(stderr, "%s: cannot be read\n", path);
    }
    free(full);
    text_release(&held);
    return is_read;
}

/** The earlier count of a name, or -1 where the file knows none. */
static long earlier_times(const text_list *earlier, const char *place, const char *shown) {
    long times = -1;
    for (size_t at = 0; at < earlier->count && times < 0; at++) {
        text_list line = line_words(earlier->items[at]);
        if (line.count > 3 && strcmp(line.items[1], place) == 0) {
            char *held = words_joined(&line, 3, line.count, " ");
            times = strcmp(held, shown) == 0 ? atol(line.items[2]) : -1;
            free(held);
        }
        list_release(&line);
    }
    return times;
}

static int count_checkout(name_count *count) {
    text_list files = {0};
    int is_whole = git_items(count->repository, "ls-files -z --cached --others --exclude-standard", &files) &&
                   files.count > 0;
    count->times = memory_grown(count->times, count->lists->names.count, sizeof *count->times);
    memset(count->times, 0, count->lists->names.count * sizeof *count->times);
    for (size_t at = 0; at < files.count; at++) {
        if (starts_with(files.items[at], count->path_start)) {
            is_whole = count_file(count, files.items[at]) && is_whole;
        }
    }
    list_release(&files);
    return is_whole;
}

static size_t times_of(const name_count *count, const char *shown) {
    for (size_t name = 0; name < count->lists->names.count; name++) {
        if (strcmp(count->lists->names.items[name].shown, shown) == 0) {
            return count->times[name];
        }
    }
    return 0;
}

static int is_kept(const char *repository, const decision_lists *lists, const layered_repo *self,
                   const allowed_bound *bound) {
    name_count count = {repository, lists, self, bound->path, 0, NULL};
    int is_within = count_checkout(&count) && times_of(&count, bound->name) <= (size_t)bound->times;
    free(count.times);
    return is_within;
}

int totals_are_allowed(const char *repository, const decision_lists *lists, const layered_repo *self,
                       const char *shown) {
    size_t from = 0;
    size_t bounds = 0;
    for (const allowed_bound *bound = answers_allow(&lists->answers, self->place, shown, &from); bound != NULL;
         bound = answers_allow(&lists->answers, self->place, shown, &from)) {
        if (!is_kept(repository, lists, self, bound)) {
            return 0;
        }
        bounds++;
    }
    return bounds > 0;
}

/** Whether a bound for the whole repo allows what stands outside of the bounds for some files. */
static int is_allowed_everywhere(const name_count *count, const char *shown) {
    size_t from = 0;
    for (const allowed_bound *bound = answers_allow(&count->lists->answers, count->self->place, shown, &from);
         bound != NULL; bound = answers_allow(&count->lists->answers, count->self->place, shown, &from)) {
        if (bound->path[0] == '\0') {
            return is_kept(count->repository, count->lists, count->self, bound);
        }
    }
    return 0;
}

static int is_rise(const name_count *count, size_t name, const text_list *earlier) {
    const char *shown = count->lists->names.items[name].shown;
    long now = (long)count->times[name];
    long before = earlier_times(earlier, count->self->place, shown);
    if (before < 0 || now <= before || is_allowed_everywhere(count, shown)) {
        return 0;
    }
    fprintf(stderr, "neutral-core: %s holds '%s' %ld times and held it %ld times\n", count->self->place, shown, now,
            before);
    return 1;
}

/** Whether each bound for some files alone is kept, since their names are not among the totals. */
static int are_parts_kept(const name_count *count) {
    int all_kept = 1;
    for (size_t at = 0; at < count->lists->answers.allowed_count; at++) {
        const allowed_bound *bound = &count->lists->answers.allowed[at];
        if (strcmp(bound->place, count->self->place) == 0 && bound->path[0] != '\0' &&
            !is_kept(count->repository, count->lists, count->self, bound)) {
            fprintf(stderr, "neutral-core: %s holds '%s' more than the %ld times allowed in %s\n", bound->place,
                    bound->name, bound->times, bound->path);
            all_kept = 0;
        }
    }
    return all_kept;
}

static int print_totals(const name_count *count, const text_list *earlier) {
    int code = are_parts_kept(count) ? 0 : 1;
    for (size_t name = 0; name < count->lists->names.count; name++) {
        code = is_rise(count, name, earlier) ? 1 : code;
        printf("total %s %zu %s\n", count->self->place, count->times[name], count->lists->names.items[name].shown);
    }
    return code;
}

int totals_run(const char *repository, const decision_lists *lists, const char *earlier) {
    name_count count = {repository, lists, lists_self(lists, repository), "", 1, NULL};
    text held = {0};
    int code = 2;
    if (count.self == NULL) {
        return code;
    }
    if (count_checkout(&count) && file_read(earlier, &held) == FILE_READ) {
        text_list lines = text_lines(held.bytes);
        code = print_totals(&count, &lines);
        list_release(&lines);
    } else {
        fprintf(stderr, "neutral-core: %s or %s could not be read whole\n", repository, earlier);
    }
    free(count.times);
    text_release(&held);
    return code;
}
