#ifndef NEUTRAL_GIT_H
#define NEUTRAL_GIT_H

#include "text.h"

/** The whole answer of a git command that names one thing, such as a commit, without its line end; NULL for none. */
char *git_line(const char *repository, const char *arguments);

/** The exit code of a git command, or -1 when it did not run to its end. */
int git_code(const char *repository, const char *arguments);

/** A git command in a repo of its own, and the exit code it ended with. */
typedef struct {
    char *repository;
    char *arguments;
    int code;
} git_task;

/** Runs them all, no more than eight at once. */
void git_run(git_task *tasks, size_t count);

/** Has git ask for no name and no password from here on, so that a repo nobody may read is refused and not waited for. */
void git_never_ask(void);

/** The items a git command told to end each with a NUL byte prints; 0 when git refused. */
int git_items(const char *repository, const char *arguments, text_list *into);

/** The same for a search, which ends with 1 where it finds nothing; 0 when git refused. */
int git_found(const char *repository, const char *arguments, text_list *into);

/** The ids of the repository's first commits, which no rename, move or fork changes, each as `git:<id>`. */
int git_identities(const char *repository, text_list *into);

/** Whether a tracked file is one the ignore rules leave out, as a generated README is. */
int git_ignores(const char *repository, const char *path);

/**
 * Those of the files that git hands to a filter, by the attributes in its index or, with `is_checkout`, those on the disk; 0 when it
 * refused.
 */
int git_filtered(const char *repository, int is_checkout, const text_list *paths, text_list *into);

int git_is_shallow(const char *repository);

typedef struct {
    int is_there;
    text held;
} git_file;

/**
 * The files as a commit holds them, one for each path; 0 when git refused.
 *
 * @implNote One git process answers for all of them, since starting one for each takes longer than the whole check.
 */
int git_files_at(const char *repository, const char *commit, const text_list *paths, git_file *into);

typedef enum { FOREIGN_READ, FOREIGN_MISSING, FOREIGN_TOO_LONG, FOREIGN_UNREADABLE } foreign_outcome;

/** One file of a repo somebody else writes, no more of it than `longest` bytes. */
foreign_outcome git_foreign_file(const char *repository, const char *commit, const char *path, size_t longest, text *into);

#endif
