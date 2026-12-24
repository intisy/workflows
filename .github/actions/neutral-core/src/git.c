#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "git.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define open_program(command) _popen(command, "rb")
#define close_program _pclose
#define NO_ERRORS " 2>nul"
#else
#define open_program(command) popen(command, "r")
#define close_program pclose
#define NO_ERRORS " 2>/dev/null"
#endif

static int is_safe_in_quotes(const char *path) {
    return strpbrk(path, "\"$`%\n") == NULL && !ends_with(path, "\\");
}

static int git_answer(const char *repository, const char *arguments, text *into) {
    char block[65536];
    size_t taken;
    text command = {0};
    text_append(into, "", 0);
    if (!is_safe_in_quotes(repository)) {
        return 0;
    }
    const char *parts[] = {"git -C \"", repository, "\" ", arguments, NO_ERRORS};
    for (size_t at = 0; at < sizeof parts / sizeof parts[0]; at++) {
        text_append(&command, parts[at], strlen(parts[at]));
    }
    FILE *output = open_program(command.bytes);
    text_release(&command);
    if (output == NULL) {
        return 0;
    }
    while ((taken = fread(block, 1, sizeof block, output)) > 0) {
        text_append(into, block, taken);
    }
    return close_program(output) == 0;
}

char *git_line(const char *repository, const char *arguments) {
    text answer = {0};
    char *line = NULL;
    if (git_answer(repository, arguments, &answer) && answer.length > 0) {
        line = text_copy(answer.bytes, strcspn(answer.bytes, "\r\n"));
    }
    text_release(&answer);
    return line;
}

int git_items(const char *repository, const char *arguments, text_list *into) {
    text answer = {0};
    int answered = git_answer(repository, arguments, &answer);
    for (size_t at = 0; answered && at < answer.length;) {
        size_t length = strlen(answer.bytes + at);
        list_append(into, answer.bytes + at, length);
        at += length + 1;
    }
    text_release(&answer);
    return answered;
}

int git_identities(const char *repository, text_list *into) {
    text answer = {0};
    int answered = git_answer(repository, "rev-list --max-parents=0 HEAD", &answer);
    text_list roots = text_lines(answer.bytes);
    for (size_t at = 0; at < roots.count; at++) {
        char *identity = text_joined("git", ":", roots.items[at]);
        list_append(into, identity, strlen(identity));
        free(identity);
    }
    list_release(&roots);
    text_release(&answer);
    return answered;
}

int git_ignores(const char *repository, const char *path) {
    text answer = {0};
    char *arguments = text_joined("check-ignore --no-index -q --", " ", path);
    int ignored = git_answer(repository, arguments, &answer);
    free(arguments);
    text_release(&answer);
    return ignored;
}

int git_is_shallow(const char *repository) {
    char *answer = git_line(repository, "rev-parse --is-shallow-repository");
    int shallow = answer == NULL || strcmp(answer, "false") != 0;
    free(answer);
    return shallow;
}

static FILE *asked_objects(const char *commit, const text_list *paths, char *name, size_t capacity) {
#if defined(_WIN32)
    char *made = _tempnam(NULL, "neutral-core");
    snprintf(name, capacity, "%s", made == NULL ? "" : made);
    free(made);
    FILE *file = made == NULL ? NULL : fopen(name, "wb");
#else
    snprintf(name, capacity, "/tmp/neutral-core-XXXXXX");
    int descriptor = mkstemp(name);
    FILE *file = descriptor < 0 ? NULL : fdopen(descriptor, "wb");
#endif
    for (size_t at = 0; file != NULL && at < paths->count; at++) {
        fprintf(file, "%s:%s\n", commit, paths->items[at]);
    }
    return file;
}

/** Takes the next object of `cat-file --batch`, `<id> blob <size>`, its bytes and a line end; else a line of refusal. */
static size_t take_object(const text *answer, size_t at, git_file *into) {
    size_t line = strcspn(answer->bytes + at, "\n");
    char *heading = text_copy(answer->bytes + at, line);
    const char *size = strstr(heading, " blob ");
    size_t length = size == NULL ? 0 : strtoul(size + 6, NULL, 10);
    size_t start = at + line + 1;
    into->is_there = size != NULL;
    text_append(&into->held, size == NULL ? "" : answer->bytes + start, length);
    free(heading);
    return size == NULL ? start : start + length + 1;
}

int git_files_at(const char *repository, const char *commit, const text_list *paths, git_file *into) {
    char name[1024];
    text answer = {0};
    FILE *asked = asked_objects(commit, paths, name, sizeof name);
    if (asked == NULL || fclose(asked) != 0) {
        return 0;
    }
    char *input = text_joined("cat-file --batch < \"", name, "\"");
    int answered = git_answer(repository, input, &answer);
    size_t at = 0;
    for (size_t path = 0; answered && path < paths->count; path++) {
        answered = at < answer.length;
        at = answered ? take_object(&answer, at, &into[path]) : at;
    }
    free(input);
    remove(name);
    text_release(&answer);
    return answered;
}
