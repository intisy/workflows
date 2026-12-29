#ifndef NEUTRAL_TEXT_H
#define NEUTRAL_TEXT_H

#include <stddef.h>

/** Bytes with a NUL after them; a program that runs out of memory ends, so no call here answers a failure of its own. */
typedef struct {
    char *bytes;
    size_t length;
    size_t capacity;
} text;

typedef struct {
    char **items;
    size_t count;
    size_t capacity;
} text_list;

typedef enum { FILE_READ, FILE_MISSING, FILE_UNREADABLE } file_outcome;

void *memory_grown(void *memory, size_t count, size_t size);

void text_append(text *into, const char *bytes, size_t length);
void text_release(text *released);

char *text_copy(const char *bytes, size_t length);
char *text_joined(const char *first, const char *between, const char *second);

void list_append(text_list *into, const char *bytes, size_t length);
int list_holds(const text_list *list, const char *item);
void list_release(text_list *released);

/** The words of a line, split at blanks; a line that is empty or begins with `#` has none. */
text_list line_words(const char *line);

/** The words from `first` on, each pair joined by `between`; the caller frees it. */
char *words_joined(const text_list *words, size_t first, size_t end, const char *between);

/** The lines of a text without their line ends. */
text_list text_lines(const char *bytes);

/** Reads the file of a UTF-8 path, one longer than Windows usually takes included. */
file_outcome file_read(const char *path, text *into);

/** Whether two names are one to GitHub, which passes over capitals. */
int is_same_name(const char *one, const char *other);

/**
 * Whether the name of a repo or a branch holds letters, digits and `. _ / -` alone, no `..`, and begins with neither `-`
 * nor `/`, so that no command and no address reads anything else out of it.
 */
int is_plain_name(const char *name);

/** Whether that is `<owner>/<repo>`. */
int is_repo_name(const char *name);

/** Whether a path is one inside of a repo that can be printed and asked git for: no blank, no quote, no `..`, nothing below a blank. */
int is_plain_path(const char *path);

/** Whether a byte of it is NUL, which would end it early for whoever reads it as a text. */
int text_holds_nul(const text *held);

int starts_with(const char *whole, const char *start);
int ends_with(const char *whole, const char *end);

/** Whether a path ends as a text does that people write, in which no NUL byte belongs. */
int is_source_path(const char *path);

#endif
