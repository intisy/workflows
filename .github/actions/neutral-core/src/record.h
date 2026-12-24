#ifndef NEUTRAL_CORE_RECORD_H
#define NEUTRAL_CORE_RECORD_H

#include "text.h"

#define RECORD_PATH "neutral-core.txt"

typedef enum {
    /** A file that names something it may not, and how often. */
    ENTRY_KNOWN,
    /** A function or member offered before the check stood, for which nobody has said who uses it. */
    ENTRY_OPEN,
    /** One offered since, with its two users that share nothing. */
    ENTRY_USED
} entry_kind;

typedef struct {
    entry_kind kind;
    char *path;
    char *item;
    char *answers;
    size_t times;
} record_entry;

typedef struct {
    int names_version;
    record_entry *entries;
    size_t count;
} record;

/** Reads a record's text; prints what is wrong with it and answers 0 otherwise. */
int record_read(const char *bytes, record *into);
void record_release(record *released);

void record_append(record *into, entry_kind kind, const char *path, const char *item, const char *answers,
                   size_t times);

/** How often the record holds it: a file's count, 1 for an offered item, 0 for what it does not list. */
size_t record_times(const record *held, entry_kind kind, const char *path, const char *item);

char *record_written(const record *held);

/** The record's text without the lines whose paths may themselves hold a name. */
char *record_without_places(const char *bytes);

#endif
