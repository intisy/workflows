#ifndef NEUTRAL_HARNESS_H
#define NEUTRAL_HARNESS_H

#include "text.h"

/** @file What the tests share: checkouts judged by the program itself, with lists and a server of their own, all with invented names. */

typedef struct {
    char *folder;
    char *repository;
    char *lists;
    char *server;
    /** What GitHub would list, a line for each repo. */
    char *listing;
} world;

/** Counts a failure and prints what was expected, where it does not hold. */
void expect(int holds, const char *what);
int failures_counted(void);

/** Names the program and the folder all worlds are made in. */
void harness_begin(const char *program, const char *work_folder);

char *formatted(const char *format, ...);
void write_to(const char *folder, const char *name, const char *bytes);
void make_folder_for(const char *folder, const char *name);

/** A checkout of `acme/core` whose main holds two names in one file and offers one function. */
world world_begun(void);
void world_end(world *held);

/** Writes lists that name `acmebot` and `rival`, with lines more for each of the two files. */
void write_lists(const world *held, const char *more_names, const char *more_layers);

void git(const world *held, const char *arguments);
void put(const world *held, const char *name, const char *bytes);
void taken_out(const world *held, const char *name);
void commit(const world *held);

/** Makes the checkout's commit the repo's main, as a promotion does. */
void promote(const world *held);

/** Has the repo of that name, listed from then on, hold the file on the branch it stands on, `development` when it is new. */
void user_put(world *held, const char *place, const char *name, const char *bytes);
void user_git(const world *held, const char *place, const char *arguments);

/** The same for its uses.txt. */
void user_says(world *held, const char *place, const char *lines);

/** Two users that serve different things and each say in one line that their `use.c`, with those bytes, uses the part. */
void two_users_of(world *held, const char *used, const char *bytes);

/** Puts the checkout on the server as the repo `acme/core`, with what it holds as both long-lived branches. */
void core_served(const world *held);

/** Runs the program and expects its exit code to be 0 exactly when `wanted` is NULL, and else its words among what it says. */
void ran(const world *held, const char *arguments, const char *wanted, const char *what);

/** The same for one that passes and says these words, or does not say them. */
void ran_saying(const world *held, const char *arguments, const char *said, int is_said, const char *what);

/** Judges the checkout. */
void judged(const world *held, const char *wanted, const char *what);
void judged_strictly(const world *held, const char *wanted, const char *what);
void judged_saying(const world *held, const char *said, const char *what);

/** The words of a run over the lists, the listing and the server: `cores` or `users`. */
char *daily(const world *held, const char *command, const char *more);

#endif
