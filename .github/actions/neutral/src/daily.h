#ifndef NEUTRAL_DAILY_H
#define NEUTRAL_DAILY_H

#include "users.h"

/** @file What a run of each day looks at, since a repo can lose the job that judges it, and a user can go. */

/**
 * Judges development and main of each core repo as a push to them is judged.
 *
 * @return 0 for nothing refused, 1 with every finding printed
 */
int daily_cores(user_list *users, char *const *places, size_t count);

/**
 * Judges the uses.txt of every repo that has one: that it can be read, that each file still uses the part its line names and a core
 * repo still offers that, and that a branch it names is there and has not landed.
 *
 * @return 0 for nothing refused, 1 with every finding printed, 2 when nobody can tell
 */
int daily_users(user_list *users);

#endif
