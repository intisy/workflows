#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "git.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "say.h"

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

#define AT_ONCE 8

static FILE *git_begun(const char *repository, const char *arguments) {
    if (!is_safe_in_quotes(repository)) {
        return NULL;
    }
    char *command = text_formatted("git -C \"%s\" %s" NO_ERRORS, repository, arguments);
    FILE *output = open_program(command);
    free(command);
    return output;
}

/** Appends what git prints, up to `longest` bytes, and returns its exit code, or -1 when it did not run to its end. */
static int git_ended(FILE *output, size_t longest, text *into) {
    char block[65536];
    size_t taken;
    text_append(into, "", 0);
    if (output == NULL) {
        return -1;
    }
    while (into->length < longest && (taken = fread(block, 1, sizeof block, output)) > 0) {
        text_append(into, block, taken);
    }
    int status = close_program(output);
    return status == -1 ? -1 : exit_code(status);
}

static int git_ran(const char *repository, const char *arguments, text *into) {
    return git_ended(git_begun(repository, arguments), SIZE_MAX, into);
}

int git_code(const char *repository, const char *arguments) {
    text answer = {0};
    int code = git_ran(repository, arguments, &answer);
    text_release(&answer);
    return code;
}

void git_run(git_task *tasks, size_t count) {
    FILE *running[AT_ONCE] = {0};
    for (size_t at = 0; at < count + AT_ONCE; at++) {
        if (at >= AT_ONCE && at - AT_ONCE < count) {
            text answer = {0};
            tasks[at - AT_ONCE].code = git_ended(running[at % AT_ONCE], SIZE_MAX, &answer);
            text_release(&answer);
        }
        running[at % AT_ONCE] = at < count ? git_begun(tasks[at].repository, tasks[at].arguments) : NULL;
    }
}

void git_never_ask(void) {
#if defined(_WIN32)
    _putenv("GIT_TERMINAL_PROMPT=0");
#else
    setenv("GIT_TERMINAL_PROMPT", "0", 1);
#endif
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

/** A new file for what git is to read, whose name is written to `name`. */
static FILE *input_begun(char *name, size_t capacity) {
#if defined(_WIN32)
    char *made = _tempnam(NULL, "neutral");
    snprintf(name, capacity, "%s", made == NULL ? "" : made);
    free(made);
    FILE *file = made == NULL ? NULL : fopen(name, "wb");
#else
    snprintf(name, capacity, "/tmp/neutral-XXXXXX");
    int descriptor = mkstemp(name);
    FILE *file = descriptor < 0 ? NULL : fdopen(descriptor, "wb");
#endif
    return file;
}

/** What git answers to the command that reads the file, which is removed; its exit code, or -1 where the file is not whole. */
static int input_answered(const char *repository, const char *arguments, FILE *file, const char *name, size_t longest, text *into) {
    if (file == NULL || fclose(file) != 0) {
        return -1;
    }
    char *input = text_formatted("%s < \"%s\"", arguments, name);
    int code = git_ended(git_begun(repository, input), longest, into);
    free(input);
    remove(name);
    return code;
}

int git_filtered(const char *repository, int is_checkout, const text_list *paths, text_list *into) {
    char name[1024];
    text answer = {0};
    text_list told = {0};
    FILE *file = input_begun(name, sizeof name);
    for (size_t at = 0; file != NULL && at < paths->count; at++) {
        fwrite(paths->items[at], 1, strlen(paths->items[at]) + 1, file);
    }
    const char *command = is_checkout ? "check-attr --stdin -z filter" : "check-attr --cached --stdin -z filter";
    int answered = input_answered(repository, command, file, name, SIZE_MAX, &answer) == 0;
    append_items(&answer, &told);
    for (size_t at = 0; at + 2 < told.count; at += 3) {
        const char *value = told.items[at + 2];
        if (strcmp(value, "unspecified") != 0 && strcmp(value, "unset") != 0) {
            list_append(into, told.items[at], strlen(told.items[at]));
        }
    }
    answered = answered && told.count == paths->count * 3;
    list_release(&told);
    text_release(&answer);
    return answered;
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

/** Asks git for the files, in the order of the paths, and appends what it answers, up to `longest` bytes; 0 when it refused. */
static int ask_objects(const char *repository, const char *commit, const text_list *paths, size_t longest, text *answer) {
    char name[1024];
    if (hold_a_line_end(paths)) {
        say("a path holds a line end, which nothing here can ask git for");
        return 0;
    }
    FILE *asked = input_begun(name, sizeof name);
    for (size_t at = 0; asked != NULL && at < paths->count; at++) {
        fprintf(asked, "%s:%s\n", commit, paths->items[at]);
    }
    int code = input_answered(repository, "cat-file --batch", asked, name, longest, answer);
    return code == 0 || answer->length >= longest;
}

int git_files_at(const char *repository, const char *commit, const text_list *paths, git_file *into) {
    text answer = {0};
    int answered = ask_objects(repository, commit, paths, SIZE_MAX, &answer);
    size_t at = 0;
    for (size_t path = 0; answered && path < paths->count; path++) {
        at = at < answer.length ? take_object(&answer, at, &into[path]) : 0;
        answered = at > 0;
    }
    text_release(&answer);
    return answered;
}

foreign_outcome git_foreign_file(const char *repository, const char *commit, const char *path, size_t longest, text *into) {
    static const size_t LONGEST_HEADING = 256;
    text answer = {0};
    text_list paths = {0};
    git_file held = {0};
    list_append(&paths, path, strlen(path));
    int answered = ask_objects(repository, commit, &paths, longest + LONGEST_HEADING, &answer);
    int is_whole = answered && answer.length < longest + LONGEST_HEADING;
    int is_taken = is_whole && take_object(&answer, 0, &held) > 0;
    list_release(&paths);
    text_release(&answer);
    text_append(&held.held, "", 0);
    *into = held.held;
    if (!answered || (is_whole && !is_taken)) {
        return FOREIGN_UNREADABLE;
    }
    return !is_whole || into->length > longest ? FOREIGN_TOO_LONG : held.is_there ? FOREIGN_READ : FOREIGN_MISSING;
}
