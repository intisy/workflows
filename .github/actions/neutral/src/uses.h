#ifndef NEUTRAL_USES_H
#define NEUTRAL_USES_H

#include "names.h"
#include "text.h"

#define USES_FILE ".github/uses.txt"

/**
 * A line `used <part> <file>[+<file>] [of <contract>] [at <branch>]`, or `used <header>:<function> <file>[+<file>] [at <branch>]`.
 * A text the line does not tell is empty.
 */
typedef struct {
    size_t line;
    /** The part, or the header. */
    char *part;
    /** The function of the header it is there for, told for every header and for nothing else. */
    char *function;
    text_list files;
    char *contract;
    char *branch;
} used_part;

/** What a repo says of itself: what it serves, and the parts of core repos it uses. */
typedef struct {
    /** The places of the names it serves; none for `serves nothing`. */
    size_t *served;
    size_t served_count;
    int says_whom;
    int serves_nothing;
    used_part *parts;
    size_t count;
} uses_told;

/**
 * Reads the text of a uses.txt, which a stranger may have written.
 *
 * @return NULL, or why it cannot be read, which the caller frees. One bad line makes the whole of it unreadable.
 */
char *uses_read(const char *bytes, size_t length, const name_list *names, uses_told *into);
void uses_release(uses_told *released);

#endif
