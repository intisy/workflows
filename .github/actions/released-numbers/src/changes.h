#ifndef RELEASED_NUMBERS_CHANGES_H
#define RELEASED_NUMBERS_CHANGES_H

#include "record.h"

/** Reads one file at a commit; unreadable is what git refuses to tell and what is no text. The caller releases it. */
file_outcome file_at(const char *repository, const char *commit, const char *path, text *into);

/** Whether each path a program is built without is one at `head`, or at `before` when that is given; says each other. */
int are_exceptions_real(const char *repository, const released_program *program, const char *head, const char *before);

/**
 * Lists what differs between the commit a program was released from and `head` and belongs to it: files with their
 * bytes and modes, and pins. The record itself, a file's released numbers and what the program is built without are
 * left out. 0, saying why, when that cannot be told.
 */
int changes_since(const char *repository, const released_record *record, const released_program *program,
                  const char *head, text_list *into);

#endif
