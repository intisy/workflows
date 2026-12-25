#include "record.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EVERY_PROGRAM "*"
#define COMMIT_LENGTH 40
#define BLANKS " \t"

enum { WORD_KIND, WORD_ID, WORD_NUMBER, WORD_COMMIT, WORD_FILE, WORD_BEFORE };

static int said(const char *line, const char *what) {
    fprintf(stderr, "released-numbers: %s: %s\nin the line: %s\n", RECORD_FILE, what, line);
    return 0;
}

static int is_commit(const char *word) {
    return strlen(word) == COMMIT_LENGTH && strspn(word, "0123456789abcdef") == COMMIT_LENGTH;
}

void numbers_append(number_list *into, const char *id, const char *number) {
    list_append(&into->ids, id, strlen(id));
    list_append(&into->numbers, number, strlen(number));
}

const char *numbers_find(const number_list *numbers, const char *id) {
    for (size_t at = 0; at < numbers->ids.count; at++) {
        if (strcmp(numbers->ids.items[at], id) == 0) {
            return numbers->numbers.items[at];
        }
    }
    return NULL;
}

void numbers_release(number_list *released) {
    list_release(&released->ids);
    list_release(&released->numbers);
}

/** Both words are there, or neither for a program that no release holds yet. */
static int is_release(const char *number, const char *commit) {
    version read;
    if (strcmp(number, NEVER_RELEASED) == 0) {
        return strcmp(commit, NEVER_RELEASED) == 0;
    }
    return version_read(number, &read) && is_commit(commit);
}

/** A path as it may stand in a command: from the top of the repo, of letters, digits and what names files. */
static int is_plain_path(const char *word) {
    static const char ALLOWED[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-+/";
    return word[0] != '/' && word[0] != '-' && word[strspn(word, ALLOWED)] == '\0' && strstr(word, "..") == NULL &&
           !ends_with(word, "/");
}

static int read_program(const char *line, const text_list *words, released_record *into) {
    if (words->count <= WORD_BEFORE) {
        return said(line, "a program needs an id, a number, a commit, a file and what stands before its number");
    }
    if (record_program(into, words->items[WORD_ID]) != NULL) {
        return said(line, "the program is there already");
    }
    if (!is_release(words->items[WORD_NUMBER], words->items[WORD_COMMIT]) || !is_plain_path(words->items[WORD_FILE])) {
        return said(line, "a release is MAJOR.MINOR.PATCH and the 40 digits of its commit, or - and -, "
                          "and a file is a path from the repo's top");
    }
    into->programs = memory_grown(into->programs, into->count + 1, sizeof *into->programs);
    released_program *program = &into->programs[into->count++];
    memset(program, 0, sizeof *program);
    program->id = text_joined(words->items[WORD_ID], "", "");
    program->number = text_joined(words->items[WORD_NUMBER], "", "");
    program->commit = text_joined(words->items[WORD_COMMIT], "", "");
    program->file = text_joined(words->items[WORD_FILE], "", "");
    program->before = words_joined(words, WORD_BEFORE, words->count, " ");
    return 1;
}

static int read_exception(const char *line, const text_list *words, released_record *into) {
    size_t taken = 0;
    if (words->count != 3 || !is_plain_path(words->items[2])) {
        return said(line, "without needs a program, or * for each, and one path from the repo's top");
    }
    for (size_t at = 0; at < into->count; at++) {
        released_program *program = &into->programs[at];
        if (strcmp(words->items[1], EVERY_PROGRAM) == 0 || strcmp(words->items[1], program->id) == 0) {
            list_append(&program->without, words->items[2], strlen(words->items[2]));
            taken++;
        }
    }
    return taken > 0 || said(line, "no program above it has that id");
}

static int read_retired(const char *line, const text_list *words, released_record *into) {
    version number;
    if (words->count != 3 || !version_read(words->items[WORD_NUMBER], &number)) {
        return said(line, "retired needs an id and the last number, MAJOR.MINOR.PATCH");
    }
    if (numbers_find(&into->retired, words->items[WORD_ID]) != NULL) {
        return said(line, "the program is retired already");
    }
    numbers_append(&into->retired, words->items[WORD_ID], words->items[WORD_NUMBER]);
    return 1;
}

static int read_line(const char *line, released_record *into) {
    text_list words = line_words(line);
    int is_read = 1;
    if (words.count > 0 && strcmp(words.items[WORD_KIND], "program") == 0) {
        is_read = read_program(line, &words, into);
    } else if (words.count > 0 && strcmp(words.items[WORD_KIND], "without") == 0) {
        is_read = read_exception(line, &words, into);
    } else if (words.count > 0 && strcmp(words.items[WORD_KIND], "retired") == 0) {
        is_read = read_retired(line, &words, into);
    } else if (words.count > 0) {
        is_read = said(line, "a line begins with program, without, retired or #");
    }
    list_release(&words);
    return is_read;
}

int is_released(const released_program *program) {
    return strcmp(program->number, NEVER_RELEASED) != 0;
}

int record_read(const char *bytes, released_record *into) {
    text_list lines = text_lines(bytes);
    int is_read = 1;
    for (size_t at = 0; is_read && at < lines.count; at++) {
        is_read = read_line(lines.items[at], into);
    }
    list_release(&lines);
    if (is_read && into->count == 0 && into->retired.ids.count == 0) {
        fprintf(stderr, "released-numbers: %s names no program\n", RECORD_FILE);
        return 0;
    }
    return is_read;
}

void record_release(released_record *released) {
    for (size_t at = 0; at < released->count; at++) {
        released_program *program = &released->programs[at];
        free(program->id);
        free(program->number);
        free(program->commit);
        free(program->file);
        free(program->before);
        list_release(&program->without);
    }
    free(released->programs);
    numbers_release(&released->retired);
    memset(released, 0, sizeof *released);
}

const released_program *record_program(const released_record *record, const char *id) {
    for (size_t at = 0; at < record->count; at++) {
        if (strcmp(record->programs[at].id, id) == 0) {
            return &record->programs[at];
        }
    }
    return NULL;
}

/** Whether the line is the program's own. */
static int is_line_of(const char *line, const released_program *program) {
    text_list words = line_words(line);
    int is_own = words.count > WORD_ID && strcmp(words.items[WORD_KIND], "program") == 0 &&
                 strcmp(words.items[WORD_ID], program->id) == 0;
    list_release(&words);
    return is_own;
}

/** Where a word of a line begins, counted from 0. */
static size_t word_start(const char *line, size_t word) {
    size_t at = strspn(line, BLANKS);
    for (; word > 0; word--) {
        at += strcspn(line + at, BLANKS);
        at += strspn(line + at, BLANKS);
    }
    return at;
}

static void append_renewed(text *into, const char *line, const released_program *program, const char *number,
                           const char *commit) {
    size_t number_at = word_start(line, WORD_NUMBER);
    size_t commit_at = word_start(line, WORD_COMMIT);
    size_t number_end = number_at + strlen(program->number);
    size_t commit_end = commit_at + strlen(program->commit);
    text_append(into, line, number_at);
    text_append(into, number, strlen(number));
    text_append(into, line + number_end, commit_at - number_end);
    text_append(into, commit, strlen(commit));
    text_append(into, line + commit_end, strlen(line + commit_end));
}

char *record_rewritten(const char *bytes, const released_program *program, const char *number, const char *commit) {
    text rewritten = {0};
    text_append(&rewritten, "", 0);
    while (*bytes != '\0') {
        size_t length = strcspn(bytes, "\n");
        length += bytes[length] == '\n';
        char *line = text_copy(bytes, length);
        if (is_line_of(line, program)) {
            append_renewed(&rewritten, line, program, number, commit);
        } else {
            text_append(&rewritten, line, length);
        }
        free(line);
        bytes += length;
    }
    return rewritten.bytes;
}
