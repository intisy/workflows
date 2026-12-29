#include "uses.h"

#include <stdlib.h>
#include <string.h>

#include "say.h"

#define MOST_LINES 1000
#define MOST_FILES 2
#define NAME_CHARACTERS "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_"

static char *copied(const char *word) {
    return text_copy(word, strlen(word));
}

/** Reads `<file>[+<file>]`. */
static int read_files(const char *written, text_list *into) {
    int is_sound = 1;
    for (const char *at = written; is_sound; at++) {
        size_t length = strcspn(at, "+");
        char *file = text_copy(at, length);
        is_sound = is_plain_path(file) && into->count < MOST_FILES;
        list_append(into, file, length);
        free(file);
        at += length;
        if (*at == '\0') {
            break;
        }
    }
    return is_sound;
}

/** The word behind `keyword` where that stands at `at`, which is moved on; else an empty text. */
static char *option_read(const text_list *line, size_t *at, const char *keyword) {
    if (*at + 1 >= line->count || strcmp(line->items[*at], keyword) != 0) {
        return text_copy("", 0);
    }
    *at += 2;
    return copied(line->items[*at - 1]);
}

/** Whether the line tells a function exactly where it names a header, which is of no contract. */
static int tells_its_function(const used_part *part) {
    if (part->function[0] == '\0') {
        return !ends_with(part->part, ".h") && is_plain_name(part->part);
    }
    return ends_with(part->part, ".h") && is_plain_name(part->part) && part->contract[0] == '\0' &&
           part->function[strspn(part->function, NAME_CHARACTERS)] == '\0';
}

static int read_used(const text_list *line, size_t number, uses_told *into) {
    if (line->count < 3) {
        return 0;
    }
    into->parts = memory_grown(into->parts, into->count + 1, sizeof *into->parts);
    used_part *part = &into->parts[into->count++];
    size_t at = 3;
    size_t told = strcspn(line->items[1], ":");
    int is_function_missing = strcmp(line->items[1] + told, ":") == 0;
    *part = (used_part){.line = number,
                        .part = text_copy(line->items[1], told),
                        .function = copied(line->items[1] + told + (line->items[1][told] == ':'))};
    int has_files = read_files(line->items[2], &part->files);
    part->contract = option_read(line, &at, "of");
    part->branch = option_read(line, &at, "at");
    return has_files && at == line->count && !is_function_missing && tells_its_function(part) &&
           (part->contract[0] == '\0' || is_plain_name(part->contract)) &&
           (part->branch[0] == '\0' || is_plain_name(part->branch));
}

static int read_serves(const text_list *line, const name_list *names, uses_told *into) {
    if (into->says_whom || line->count < 2) {
        return 0;
    }
    into->says_whom = 1;
    into->serves_nothing = line->count == 2 && strcmp(line->items[1], "nothing") == 0;
    int is_sound = 1;
    for (size_t at = 1; at < line->count && !into->serves_nothing && is_sound; at++) {
        size_t place = names_application(names, line->items[at]);
        is_sound = place < names->count;
        into->served = memory_grown(into->served, into->served_count + 1, sizeof *into->served);
        into->served[into->served_count++] = place;
    }
    return is_sound;
}

static char *serves_refused(size_t number, const name_list *names) {
    char *applications = names_applications(names);
    char *refused = text_formatted("line %zu is no single `serves <application>...` or `serves nothing`; names.txt knows these "
                                   "applications: %s. A new one is one `same` line there",
                                   number, applications);
    free(applications);
    return refused;
}

static char *line_refused(const text_list *line, size_t number, const name_list *names, uses_told *into) {
    if (strcmp(line->items[0], "serves") == 0) {
        return read_serves(line, names, into)
                   ? NULL
                   : serves_refused(number, names);
    }
    return strcmp(line->items[0], "used") == 0 && read_used(line, number, into)
               ? NULL
               : text_formatted("line %zu is neither `serves <application>...` nor `used <part> <file>[+<file>] [of <contract>] "
                                "[at <branch>]` nor, for a header, `used <header>:<function> <file>[+<file>] [at <branch>]`",
                                number);
}

char *uses_read(const char *bytes, size_t length, const name_list *names, uses_told *into) {
    if (memchr(bytes, '\0', length) != NULL) {
        return text_formatted("it holds a NUL byte");
    }
    char *refused = NULL;
    text_list lines = text_lines(bytes);
    if (lines.count > MOST_LINES) {
        refused = text_formatted("it has more than %d lines", MOST_LINES);
    }
    for (size_t at = 0; at < lines.count && refused == NULL; at++) {
        text_list line = line_words(lines.items[at]);
        refused = line.count == 0 ? NULL : line_refused(&line, at + 1, names, into);
        list_release(&line);
    }
    list_release(&lines);
    return refused == NULL && !into->says_whom ? text_formatted("it has no line `serves <application>...`") : refused;
}

void uses_release(uses_told *released) {
    for (size_t at = 0; at < released->count; at++) {
        used_part *part = &released->parts[at];
        free(part->part);
        free(part->function);
        free(part->contract);
        free(part->branch);
        list_release(&part->files);
    }
    free(released->parts);
    free(released->served);
    memset(released, 0, sizeof *released);
}
