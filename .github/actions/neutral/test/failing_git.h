#ifndef NEUTRAL_FAILING_GIT_H
#define NEUTRAL_FAILING_GIT_H

/** @file A git that fails where a test wants it to: this very program under the name `git`, first on the path, which hands on the rest. */

typedef enum { FAILS_NOWHERE, FAILS_AT_HISTORIES, FAILS_AT_PINS_BEFORE } git_failure;

/** Names this program and the folder its copy goes to. */
void failing_git_begin(const char *program, const char *work_folder);

/** Has every git from now on fail there. */
void git_fails_at(git_failure failure);

/** Whether this process was started as that git, and what it then does; the exit code is git's. */
int is_failing_git(void);
int failing_git(int argument_count, char **arguments);

#endif
