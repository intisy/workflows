#include "judge.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "changes.h"
#include "git.h"

#define SHOWN_CHANGES 5

static number_outcome number_at(const char *repository, const char *commit, const released_program *program,
                                char **into) {
    number_place place = {0};
    text held = {0};
    int is_read = file_at(repository, commit, program->file, &held) == FILE_READ;
    number_outcome outcome = is_read ? number_find(held.bytes, program->before, &place) : NUMBER_MISSING;
    if (outcome == NUMBER_FOUND) {
        *into = text_copy(held.bytes + place.at, place.length);
    }
    text_release(&held);
    return outcome;
}

static program_verdict refused(const released_program *program, const char *what) {
    fprintf(stderr, "released-numbers: %s: %s\n", program->id, what);
    return PROGRAM_REFUSED;
}

static program_verdict changed(const released_program *program, const text_list *changes) {
    fprintf(stderr, "released-numbers: %s changed since %s was released and still has that number:\n", program->id,
            program->number);
    for (size_t at = 0; at < changes->count && at < SHOWN_CHANGES; at++) {
        fprintf(stderr, "    %s\n", changes->items[at]);
    }
    if (changes->count > SHOWN_CHANGES) {
        fprintf(stderr, "    and %u more\n", (unsigned)(changes->count - SHOWN_CHANGES));
    }
    fprintf(stderr, "  Fix: raise the number behind `%s` in %s\n", program->before, program->file);
    return PROGRAM_REFUSED;
}

static int is_commit_there(const char *repository, const char *commit) {
    char *arguments = text_joined("cat-file -t", " ", commit);
    char *type = git_line(repository, arguments);
    int is_there = type != NULL && strcmp(type, "commit") == 0;
    free(arguments);
    free(type);
    return is_there;
}

static program_verdict released_commit_missing(const char *repository, const released_program *program) {
    return refused(program, git_is_shallow(repository)
                                ? "this checkout has no whole history, so its released commit cannot be read"
                                : "the commit it was released from is not in this repository");
}

/** Whether the released commit says the released number; a place the number moved to since says nothing there. */
static int is_record_true(const char *repository, const released_program *program) {
    char *was = NULL;
    int is_true = number_at(repository, program->commit, program, &was) != NUMBER_FOUND ||
                  strcmp(was, program->number) == 0;
    free(was);
    return is_true;
}

static program_verdict compared(const char *repository, const released_record *record, const released_program *program,
                                const char *head) {
    text_list changes = {0};
    program_verdict verdict = PROGRAM_KEPT;
    if (!changes_since(repository, record, program, head, &changes)) {
        verdict = refused(program, "what changed since its release cannot be told");
    } else if (changes.count > 0) {
        verdict = changed(program, &changes);
    }
    list_release(&changes);
    return verdict;
}

program_verdict program_judged(const char *repository, const released_record *record, const released_program *program,
                               const char *head, char **number) {
    version now;
    version released;
    *number = NULL;
    number_outcome outcome = number_at(repository, head, program, number);
    if (outcome != NUMBER_FOUND || !version_read(*number, &now)) {
        fprintf(stderr, "released-numbers: %s: %s holds %s behind `%s`\n", program->id, program->file,
                outcome == NUMBER_TWICE ? "more than one number" : "no number MAJOR.MINOR.PATCH", program->before);
        return PROGRAM_REFUSED;
    }
    if (is_released(program) && !is_commit_there(repository, program->commit)) {
        return released_commit_missing(repository, program);
    }
    int is_raised = !is_released(program) ||
                    (version_read(program->number, &released) && version_compared(&now, &released) > 0);
    if (!are_exceptions_real(repository, program, head, is_raised ? NULL : program->commit)) {
        return PROGRAM_REFUSED;
    }
    if (!is_released(program)) {
        return PROGRAM_RAISED;
    }
    if (!is_record_true(repository, program)) {
        return refused(program, "the commit it was released from says another number than " RECORD_FILE);
    }
    if (is_raised) {
        return PROGRAM_RAISED;
    }
    if (version_compared(&now, &released) < 0) {
        return refused(program, "its number is below the released one");
    }
    return compared(repository, record, program, head);
}
