#ifndef NEUTRAL_CORE_GIT_H
#define NEUTRAL_CORE_GIT_H

#include "text.h"

/** Runs git in the repository and takes what it prints; 0 when git could not run or refused. */
int git_answer(const char *repository, const char *arguments, text *into);

/** Every file git tracks and every new one it does not ignore, so a file is judged before it is committed. */
int git_files(const char *repository, text_list *into);

/** The ids of the repository's first commits, which no rename, move or fork changes, each as `git:<id>`. */
int git_identities(const char *repository, text_list *into);

/** Whether a tracked file is one the ignore rules leave out, as a generated README is. */
int git_ignores(const char *repository, const char *path);

int git_is_shallow(const char *repository);

/** The commits reachable from HEAD that changed the file, those of merged branches included. */
int git_commits_of(const char *repository, const char *path, text_list *into);

/** The file as the commit holds it; 0 when the commit holds none. */
int git_file_at(const char *repository, const char *commit, const char *path, text *into);

#endif
