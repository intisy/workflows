#ifndef RELEASED_NUMBERS_JUDGE_H
#define RELEASED_NUMBERS_JUDGE_H

#include "record.h"

typedef enum {
    /** The number of the last release and none of the program's files or pins changed. */
    PROGRAM_KEPT,
    /** A number above the last release's. */
    PROGRAM_RAISED,
    PROGRAM_REFUSED
} program_verdict;

/**
 * Judges a program at a commit and says each refusal. `number` gets what its file says, which the caller frees, or NULL.
 */
program_verdict program_judged(const char *repository, const released_record *record, const released_program *program,
                               const char *head, char **number);

#endif
