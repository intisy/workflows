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
#define exit_code(status) (status)
#else
#include <sys/wait.h>
#define open_program(command) popen(command, "r")
#define close_program pclose
#define NO_ERRORS " 2>/dev/null"
#define exit_code(status) (WIFEXITED(status) ? WEXITSTATUS(status) : -1)
#endif

static int is_safe_in_quotes(const char *path) {
    return strpbrk(path, "\"$`%\n") == NULL && !ends_with(path, "\\");
}

/** Appends what git prints and returns its exit code, or -1 when it did not run to its end. */
static int git_ran(const char *repository, const char *arguments, text *into) {
    char block[65536];
    size_t taken;
    text command = {0};
    text_append(into, "", 0);
    if (!is_safe_in_quotes(repository)) {
        return -1;
    }
    const char *parts[] = {"git -C \"", repository, "\" ", arguments, NO_ERRORS};
    for (size_t at = 0; at < sizeof parts / sizeof parts[0]; at++) {
        text_append(&command, parts[at], strlen(parts[at]));
    }
    FILE *output = open_program(command.bytes);
    text_release(&command);
    if (output == NULL) {
        return -1;
    }
    while ((taken = fread(block, 1, sizeof block, output)) > 0) {
        text_append(into, block, taken);
    }
    int status = close_program(output);
    return status == -1 ? -1 : exit_code(status);
}

static int git_answer(const char *repository, const char *arguments, text *into) {
    return git_ran(repository, arguments, into) == 0;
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

static void append_items(const text *answer, text_list *into) {
    for (size_t at = 0; at < answer->length;) {
        size_t length = strlen(answer->bytes + at);
        list_append(into, answer->bytes + at, length);
        at += length + 1;
    }
}

int git_items(const char *repository, const char *arguments, text_list *into) {
    text answer = {0};
    int answered = git_answer(repository, arguments, &answer);
    if (answered) {
        append_items(&answer, into);
    }
    text_release(&answer);
    return answered;
}

int git_found(const char *repository, const char *arguments, text_list *into) {
    text answer = {0};
    int code = git_ran(repository, arguments, &answer);
    if (code == 0) {
        append_items(&answer, into);
    }
    text_release(&answer);
    return code == 0 || code == 1;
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

/** Reads `<id> <type> <size>`, the heading of an object; any other line, which repeats what was asked, names none. */
static int read_heading(const char *heading, char *type, size_t *length) {
    size_t id = strspn(heading, "0123456789abcdef");
    size_t type_length = heading[id] == ' ' ? strcspn(heading + id + 1, " ") : 0;
    const char *size = heading + id + 1 + type_length;
    if (id < 40 || type_length == 0 || type_length > 8 || *size != ' ' || size[1] == '\0' ||
        strspn(size + 1, "0123456789") != strlen(size + 1)) {
        return 0;
    }
    memcpy(type, heading + id + 1, type_length);
    type[type_length] = '\0';
    *length = strtoul(size + 1, NULL, 10);
    return 1;
}

/**
 * Takes the next object of `cat-file --batch`, a heading, its bytes and a line end, and answers where the one after it
 * begins, or 0 for an answer cut short. Only a file is kept; a folder of that name has bytes too, which are passed.
 */
static size_t take_object(const text *answer, size_t at, git_file *into) {
    char type[16] = "";
    size_t length = 0;
    size_t line = strcspn(answer->bytes + at, "\n");
    size_t start = at + line + 1;
    char *heading = text_copy(answer->bytes + at, line);
    int is_object = read_heading(heading, type, &length);
    free(heading);
    text_append(&into->held, "", 0);
    if (start > answer->length || (is_object && length >= answer->length - start)) {
        return 0;
    }
    into->is_there = is_object && strcmp(type, "blob") == 0;
    if (into->is_there) {
        text_append(&into->held, answer->bytes + start, length);
    }
    return is_object ? start + length + 1 : start;
}

static int hold_a_line_end(const text_list *paths) {
    for (size_t at = 0; at < paths->count; at++) {
        if (strchr(paths->items[at], '\n') != NULL) {
            return 1;
        }
    }
    return 0;
}

int git_files_at(const char *repository, const char *commit, const text_list *paths, git_file *into) {
    char name[1024];
    text answer = {0};
    if (hold_a_line_end(paths)) {
        fprintf(stderr, "neutral-core: a path holds a line end, which nothing here can ask git for\n");
        return 0;
    }
    FILE *asked = asked_objects(commit, paths, name, sizeof name);
    if (asked == NULL || fclose(asked) != 0) {
        return 0;
    }
    char *input = text_joined("cat-file --batch < \"", name, "\"");
    int answered = git_answer(repository, input, &answer);
    size_t at = 0;
    for (size_t path = 0; answered && path < paths->count; path++) {
        at = at < answer.length ? take_object(&answer, at, &into[path]) : 0;
        answered = at > 0;
    }
    free(input);
    remove(name);
    text_release(&answer);
    return answered;
}
