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

int git_answer(const char *repository, const char *arguments, text *into) {
    char block[65536];
    size_t taken;
    text command = {0};
    if (!is_safe_in_quotes(repository)) {
        return 0;
    }
    text_append(&command, "git -C \"", 8);
    text_append(&command, repository, strlen(repository));
    text_append(&command, "\" ", 2);
    text_append(&command, arguments, strlen(arguments));
    text_append(&command, NO_ERRORS, strlen(NO_ERRORS));
    FILE *output = open_program(command.bytes);
    text_release(&command);
    text_append(into, "", 0);
    if (output == NULL) {
        return 0;
    }
    while ((taken = fread(block, 1, sizeof block, output)) > 0) {
        text_append(into, block, taken);
    }
    return close_program(output) == 0;
}

int git_files(const char *repository, text_list *into) {
    text answer = {0};
    int answered = git_answer(repository, "ls-files -z --cached --others --exclude-standard", &answer);
    for (size_t at = 0; answered && at < answer.length;) {
        size_t length = strlen(answer.bytes + at);
        if (into->count == 0 || strcmp(into->items[into->count - 1], answer.bytes + at) != 0) {
            list_append(into, answer.bytes + at, length);
        }
        at += length + 1;
    }
    text_release(&answer);
    return answered;
}

static int answer_lines(const char *repository, const char *arguments, text_list *into) {
    text answer = {0};
    int answered = git_answer(repository, arguments, &answer);
    if (answered) {
        *into = text_lines(answer.bytes);
    }
    text_release(&answer);
    return answered;
}

int git_identities(const char *repository, text_list *into) {
    text_list roots = {0};
    int answered = answer_lines(repository, "rev-list --max-parents=0 HEAD", &roots);
    for (size_t at = 0; at < roots.count; at++) {
        char *identity = text_joined("git", ":", roots.items[at]);
        list_append(into, identity, strlen(identity));
        free(identity);
    }
    list_release(&roots);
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
    text answer = {0};
    int answered = git_answer(repository, "rev-parse --is-shallow-repository", &answer);
    int shallow = !answered || !starts_with(answer.bytes, "false");
    text_release(&answer);
    return shallow;
}

int git_commits_of(const char *repository, const char *path, text_list *into) {
    char *arguments = text_joined("log --full-history --format=%H HEAD --", " ", path);
    int answered = answer_lines(repository, arguments, into);
    free(arguments);
    return answered;
}

int git_file_at(const char *repository, const char *commit, const char *path, text *into) {
    char *object = text_joined(commit, ":", path);
    char *arguments = text_joined("cat-file blob", " ", object);
    int answered = git_answer(repository, arguments, into);
    free(object);
    free(arguments);
    return answered;
}
