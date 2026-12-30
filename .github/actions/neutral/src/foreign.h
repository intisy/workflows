#ifndef NEUTRAL_FOREIGN_H
#define NEUTRAL_FOREIGN_H

#include "git.h"
#include "text.h"

/** @file The tips of other repos, fetched one commit deep into folders of their own. Nothing of them is ever checked out or run. */

typedef struct {
    char *address;
    /** A bare repo with `refs/heads/development` and `refs/heads/main`, those of the two there are. */
    char *folder;
    int is_fetched;
    /** The branches fetched beside them, each in `refs/told`, and those that could not be. */
    text_list branches;
    text_list missing;
} foreign_repo;

/** Where the repo is fetched from and what folder of `work` it gets, by a number of its own. */
foreign_repo foreign_named(const char *server, const char *place, const char *work, size_t number);

/** Fetches them all, several at once; without `with_contents` a file is fetched only once it is read. */
void foreign_fetch(foreign_repo *repos, size_t count, int with_contents);

/** Clones the repo with its whole history and a checkout into its folder, in place of a fetch; 0 when that fails. */
int foreign_clone(const foreign_repo *repo);

/** The same for main alone, one commit deep. */
int foreign_clone_main(const foreign_repo *repo);

/** `refs/heads/development`, or `refs/heads/main` where there is no other; NULL for neither. */
const char *foreign_tip(const foreign_repo *repo);

int foreign_has(const foreign_repo *repo, const char *reference);

/** The ref of a branch, fetched when it is first asked for; NULL when it is gone or cannot be fetched. The caller frees it. */
char *foreign_branch(foreign_repo *repo, const char *branch);

typedef enum { LANDED, NOT_LANDED, NOBODY_KNOWS } landing;

/** Whether the branch the repo works on contains the other one, for which the commits of both are fetched, and nothing else. */
landing foreign_landing(const foreign_repo *repo, const char *branch);

/**
 * The ids of all commits of `development` and of `main`, each list empty where there is no such branch; 0 when they cannot be
 * fetched or git does not tell them.
 */
int foreign_histories(const foreign_repo *repo, text_list *development, text_list *main_branch);

typedef enum { COMMIT_FETCHED, COMMIT_IS_NO_ID, COMMIT_GONE, COMMIT_NOT_REACHED } commit_outcome;

/**
 * Fetches one commit with its files, by its whole id and nothing else, so that the repo's folder holds it whatever branches
 * the repo has. A commit is gone where the repo answers and does not hand it out.
 */
commit_outcome foreign_fetch_commit(const foreign_repo *repo, const char *commit);

void foreign_release(foreign_repo *released);

#endif
