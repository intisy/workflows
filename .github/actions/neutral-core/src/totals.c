#include "totals.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "git.h"

typedef struct {
    const char *repository;
    const decision_lists *lists;
    const layered_repo *self;
    size_t *times;
} name_count;

static void count_in(const name_count *count, const char *path, const char *bytes, size_t length) {
    hit_list hits = {0};
    names_find(&count->lists->names, count->self->layer, path, bytes, length, &hits);
    for (size_t at = 0; at < hits.count; at++) {
        count->times[hits.items[at].name]++;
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

static int is_rise(const name_count *count, size_t name, const text_list *earlier) {
    const char *shown = count->lists->names.items[name].shown;
    const allowed_bound *allowed = answers_allow(&count->lists->answers, count->self->place, shown);
    long now = (long)count->times[name];
    long before = earlier_times(earlier, count->self->place, shown);
    if (before < 0 || now <= before || (allowed != NULL && now <= allowed->times)) {
        return 0;
    }
    fprintf(stderr, "neutral-core: %s holds '%s' %ld times and held it %ld times\n", count->self->place, shown, now,
            before);
    return 1;
}

static int print_totals(const name_count *count, const text_list *earlier) {
    int code = 0;
    for (size_t name = 0; name < count->lists->names.count; name++) {
        code = is_rise(count, name, earlier) ? 1 : code;
        printf("total %s %zu %s\n", count->self->place, count->times[name], count->lists->names.items[name].shown);
    }
    return code;
}

size_t *totals_count(const char *repository, const decision_lists *lists, const layered_repo *self) {
    name_count count = {repository, lists, self, memory_grown(NULL, lists->names.count, sizeof(size_t))};
    text_list files = {0};
    memset(count.times, 0, lists->names.count * sizeof *count.times);
    int is_whole = git_items(repository, "ls-files -z --cached --others --exclude-standard", &files) && files.count > 0;
    for (size_t at = 0; at < files.count; at++) {
        is_whole = count_file(&count, files.items[at]) && is_whole;
    }
    list_release(&files);
    if (!is_whole) {
        free(count.times);
        return NULL;
    }
    return count.times;
}

int totals_run(const char *repository, const decision_lists *lists, const char *earlier) {
    name_count count = {repository, lists, lists_self(lists, repository), NULL};
    text held = {0};
    int code = 2;
    if (count.self == NULL) {
        return code;
    }
    count.times = totals_count(repository, lists, count.self);
    if (count.times != NULL && file_read(earlier, &held) == FILE_READ) {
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
