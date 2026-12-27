#ifndef NEUTRAL_CORE_USERS_H
#define NEUTRAL_CORE_USERS_H

#include "names.h"
#include "text.h"

/** One of the two users an offer needs, `<owner>/<repo>[@<ref>]:<path>`: a file, at a ref while it has not landed. */
typedef struct {
    char *repo;
    char *ref;
    char *path;
} user_place;

int user_read(const char *written, user_place *into);
void user_release(user_place *released);

/** An application with the names of names.txt that mean it, so that its vendor's name in a repo tells it as well. */
typedef struct {
    char *id;
    text_list names;
} application;

/** A repo with the ids of the applications it serves, none for one that serves whatever comes. */
typedef struct {
    char *repo;
    text_list served;
} serving_repo;

typedef struct {
    const name_list *names;
    application *applications;
    size_t application_count;
    serving_repo *repos;
    size_t repo_count;
} user_map;

/** Reads users.txt; prints what is wrong with it, and answers 0. `names` is borrowed. */
int users_read(const char *path, const name_list *names, user_map *into);
void users_release(user_map *released);

/**
 * Whether two users stand in two repos that serve different things, by what users.txt says of each repo and by the
 * names in its own name and in the path. Prints which repo users.txt says nothing of, since nobody knows then whether it
 * serves the same as the other.
 */
int users_serve_different_things(const user_map *known, const user_place users[2]);

#endif
