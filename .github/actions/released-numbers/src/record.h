#ifndef RELEASED_NUMBERS_RECORD_H
#define RELEASED_NUMBERS_RECORD_H

#include "text.h"
#include "version.h"

#define RECORD_FILE "released.txt"

/** Stands for the number and the commit of a program that no release holds yet. */
#define NEVER_RELEASED "-"

/** A program as it was last released, and where its number stands. */
typedef struct {
    char *id;
    char *number;
    char *commit;
    char *file;
    /** What stands before the number in its line. */
    char *before;
    /** The paths and pinned siblings the program is built without. */
    text_list without;
} released_program;

typedef struct {
    released_program *programs;
    size_t count;
} released_record;

/** Reads the text of a released.txt; 0, saying the line, for one that cannot be. */
int record_read(const char *bytes, released_record *into);
void record_release(released_record *released);

int is_released(const released_program *program);

const released_program *record_program(const released_record *record, const char *id);

/** The text with the number and the commit of a program replaced, every other byte kept; the caller frees it. */
char *record_rewritten(const char *bytes, const released_program *program, const char *number, const char *commit);

#endif
