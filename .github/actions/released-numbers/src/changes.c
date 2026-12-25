#include "changes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "git.h"
#include "pins.h"

#define RAW_CHANGES "diff --raw -z --no-renames --no-abbrev --no-ext-diff --ignore-submodules=none"

file_outcome file_at(const char *repository, const char *commit, const char *path, text *into) {
    text_list paths = {0};
    git_file file = {0};
    list_append(&paths, path, strlen(path));
    int is_told = git_files_at(repository, commit, &paths, &file);
    list_release(&paths);
    *into = file.held;
    if (!is_told || (file.is_there && strlen(into->bytes) != into->length)) {
        return FILE_UNREADABLE;
    }
    return file.is_there ? FILE_READ : FILE_MISSING;
}

static int is_within(const char *path, const char *folder) {
    size_t length = strlen(folder);
    return strncmp(path, folder, length) == 0 && (path[length] == '\0' || path[length] == '/');
}

static int is_left_out(const released_program *program, const char *path) {
    for (size_t at = 0; at < program->without.count; at++) {
        if (is_within(path, program->without.items[at])) {
            return 1;
        }
    }
    return 0;
}

/** Takes the number of each program that stands in `path` out of the text. */
static void take_numbers_out(const released_record *record, const char *path, char *bytes) {
    for (size_t at = 0; at < record->count; at++) {
        number_place place;
        const released_program *program = &record->programs[at];
        if (strcmp(program->file, path) == 0 && number_find(bytes, program->before, &place) == NUMBER_FOUND) {
            memmove(bytes + place.at, bytes + place.at + place.length, strlen(bytes + place.at + place.length) + 1);
        }
    }
}

static int holds_a_number(const released_record *record, const char *path) {
    for (size_t at = 0; at < record->count; at++) {
        if (strcmp(record->programs[at].file, path) == 0) {
            return 1;
        }
    }
    return 0;
}

static int is_same_but_for_numbers(const char *repository, const released_record *record, const char *first,
                                   const char *second, const char *path) {
    text before = {0};
    text after = {0};
    int is_same = file_at(repository, first, path, &before) == FILE_READ &&
                  file_at(repository, second, path, &after) == FILE_READ;
    if (is_same) {
        take_numbers_out(record, path, before.bytes);
        take_numbers_out(record, path, after.bytes);
        is_same = strcmp(before.bytes, after.bytes) == 0;
    }
    text_release(&before);
    text_release(&after);
    return is_same;
}

/** `:<mode> <mode> <id> <id> <kind>` of `git diff --raw`: whether the modes are the same. */
static int is_mode_kept(const char *raw) {
    return strlen(raw) > 14 && strncmp(raw + 1, raw + 8, 6) == 0;
}

static int changed_files(const char *repository, const released_record *record, const released_program *program,
                         const char *head, text_list *into) {
    text_list answers = {0};
    char *range = text_joined(program->commit, " ", head);
    char *arguments = text_joined(RAW_CHANGES, " ", range);
    int answered = git_items(repository, arguments, &answers);
    for (size_t at = 0; at + 1 < answers.count; at += 2) {
        const char *path = answers.items[at + 1];
        int is_counted = strcmp(path, RECORD_FILE) != 0 && strcmp(path, PINS_FILE) != 0 && !is_left_out(program, path);
        if (is_counted && !(holds_a_number(record, path) && is_mode_kept(answers.items[at]) &&
                            is_same_but_for_numbers(repository, record, program->commit, head, path))) {
            list_append(into, path, strlen(path));
        }
    }
    free(range);
    free(arguments);
    list_release(&answers);
    return answered;
}

static int pins_of(const char *repository, const char *commit, pin_list *into) {
    text held = {0};
    file_outcome outcome = file_at(repository, commit, PINS_FILE, &held);
    int is_read = outcome == FILE_MISSING || (outcome == FILE_READ && pins_read(held.bytes, into));
    if (outcome == FILE_UNREADABLE) {
        fprintf(stderr, "released-numbers: %s at %s cannot be read as text\n", PINS_FILE, commit);
    }
    text_release(&held);
    return is_read;
}

static void append_pin(const char *place, const char *what, text_list *into) {
    char *told = text_joined(place, ", ", what);
    list_append(into, told, strlen(told));
    free(told);
}

static void compare_pins(const released_program *program, const pin_list *before, const pin_list *after,
                         text_list *into) {
    for (size_t at = 0; at < after->places.count; at++) {
        const char *place = after->places.items[at];
        const char *was = pins_at(before, place);
        if (!is_left_out(program, place) && (was == NULL || strcmp(was, after->pinned.items[at]) != 0)) {
            append_pin(place, was == NULL ? "pinned since" : "pinned to something else", into);
        }
    }
    for (size_t at = 0; at < before->places.count; at++) {
        const char *place = before->places.items[at];
        if (!is_left_out(program, place) && pins_at(after, place) == NULL) {
            append_pin(place, "pinned no longer", into);
        }
    }
}

static int is_file_or_folder(const char *repository, const char *commit, const char *path) {
    text_list found = {0};
    char *asked = text_joined(commit, " -- ", path);
    char *arguments = text_joined("ls-tree --name-only -z", " ", asked);
    int is_there = git_items(repository, arguments, &found) && found.count > 0;
    free(asked);
    free(arguments);
    list_release(&found);
    return is_there;
}

/** Marks what a commit holds of the paths a program is built without, as a file, a folder or a pin. */
static int mark_exceptions_at(const char *repository, const released_program *program, const char *commit,
                              text_list *into) {
    pin_list pins = {0};
    int is_told = pins_of(repository, commit, &pins);
    for (size_t at = 0; is_told && at < program->without.count; at++) {
        const char *path = program->without.items[at];
        if (pins_at(&pins, path) != NULL || is_file_or_folder(repository, commit, path)) {
            list_append(into, path, strlen(path));
        }
    }
    pins_release(&pins);
    return is_told;
}

int are_exceptions_real(const char *repository, const released_program *program, const char *head, const char *before) {
    text_list real = {0};
    int are_real = mark_exceptions_at(repository, program, head, &real) &&
                   (before == NULL || mark_exceptions_at(repository, program, before, &real));
    for (size_t at = 0; are_real && at < program->without.count; at++) {
        if (!list_holds(&real, program->without.items[at])) {
            fprintf(stderr, "released-numbers: %s is built without %s, which is neither a path nor a pin\n",
                    program->id, program->without.items[at]);
            are_real = 0;
        }
    }
    list_release(&real);
    return are_real;
}

int changes_since(const char *repository, const released_record *record, const released_program *program,
                  const char *head, text_list *into) {
    pin_list before = {0};
    pin_list after = {0};
    int is_told = pins_of(repository, program->commit, &before) && pins_of(repository, head, &after);
    if (is_told) {
        compare_pins(program, &before, &after, into);
        is_told = changed_files(repository, record, program, head, into);
    }
    pins_release(&before);
    pins_release(&after);
    return is_told;
}
