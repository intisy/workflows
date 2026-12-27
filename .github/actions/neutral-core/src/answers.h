#ifndef NEUTRAL_CORE_ANSWERS_H
#define NEUTRAL_CORE_ANSWERS_H

#include "names.h"
#include "text.h"

/** One of the two users an offer needs, `<owner>/<repo>[@<ref>]:<path>`: a file, at a ref while it has not landed. */
typedef struct {
    char *repo;
    char *ref;
    char *path;
} user_place;

typedef struct {
    char *place;
    char *offered;
    user_place users[2];
    /** The contract the offer stands in, by whose id a user may name it; empty where the answer tells none. */
    char *contract;
} used_answer;

/**
 * How often a name may stand after all, such as to take back a cleanup, in the files whose path begins with `path`, or
 * in the whole repo where that is empty. A bound is used up once it is reached.
 */
typedef struct {
    char *place;
    char *name;
    char *path;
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

int user_read(const char *written, user_place *into);
void user_release(user_place *released);
/** Whether both users stand in one repo, or in places that serve one name, as a vendor's loader and proxy do. */
int users_serve_the_same(const name_list *names, const user_place users[2]);

/** Where the name of a part begins in what is offered; NULL for any other offer. */
const char *answers_part_of(const char *offered);

int answers_name_users(const answer_list *answers, const char *place, const char *offered);
/** The next bound of the name at or after `from`, which is moved behind it; NULL for no other. */
const allowed_bound *answers_allow(const answer_list *answers, const char *place, const char *name, size_t *from);

/** Whether a bound of the name covers the file. */
int answers_cover(const answer_list *answers, const char *place, const char *name, const char *path);

/** The same for the bounds that are for some files alone. */
int answers_cover_part(const answer_list *answers, const char *place, const char *name, const char *path);

#endif
