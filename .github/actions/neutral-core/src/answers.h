#ifndef NEUTRAL_CORE_ANSWERS_H
#define NEUTRAL_CORE_ANSWERS_H

#include "names.h"
#include "text.h"

/** One of the two users an offer needs: a file of another repo, at a ref while it has not landed there. */
typedef struct {
    char *repo;
    char *ref;
    char *path;
} user_place;

typedef struct {
    char *place;
    char *offered;
    user_place users[2];
} used_answer;

/** How often a name may stand after all, such as to take back a cleanup. A bound is used up once it is reached. */
typedef struct {
    char *place;
    char *name;
    long times;
    char *reason;
} allowed_bound;

typedef struct {
    used_answer *used;
    size_t used_count;
    allowed_bound *allowed;
    size_t allowed_count;
} answer_list;

/** Reads the answers; prints what is wrong with them, two users that serve the same name included, and answers 0. */
int answers_read(const char *path, const name_list *names, answer_list *into);
void answers_release(answer_list *released);

int answers_name_users(const answer_list *answers, const char *place, const char *offered);
const allowed_bound *answers_allow(const answer_list *answers, const char *place, const char *name);

#endif
