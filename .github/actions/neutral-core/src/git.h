#ifndef NEUTRAL_CORE_GIT_H
#define NEUTRAL_CORE_GIT_H

#include "text.h"

/** The whole answer of a git command that names one thing, such as a commit, without its line end; NULL for none. */
char *git_line(const char *repository, const char *arguments);

/** The items a git command told to end each with a NUL byte prints; 0 when git refused. */
int git_items(const char *repository, const char *arguments, text_list *into);

/** The same for a search, which ends with 1 where it finds nothing; 0 when git refused. */
int git_found(const char *repository, const char *arguments, text_list *into);

/** The ids of the repository's first commits, which no rename, move or fork changes, each as `git:<id>`. */
int git_identities(const char *repository, text_list *into);

/** Whether a tracked file is one the ignore rules leave out, as a generated README is. */
int git_ignores(const char *repository, const char *path);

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

#endif
