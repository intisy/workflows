#ifndef RELEASED_NUMBERS_CHANGES_H
#define RELEASED_NUMBERS_CHANGES_H

#include "record.h"

/** The text of one file at a commit; NULL when it is not there, is no text or git refused. The caller frees it. */
char *file_at(const char *repository, const char *commit, const char *path);

/**
 * Lists what differs between the commit a program was released from and `head` and belongs to it: files with their
 * bytes and modes, and pins. The record itself, a file's released numbers and what the program is built without are
 * left out. 0, saying why, when that cannot be told.
 */
int changes_since(const char *repository, const released_record *record, const released_program *program,
                  const char *head, text_list *into);

#endif
