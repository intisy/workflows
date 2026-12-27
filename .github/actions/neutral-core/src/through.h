#ifndef NEUTRAL_CORE_THROUGH_H
#define NEUTRAL_CORE_THROUGH_H

#include "answers.h"
#include "names.h"
#include "text.h"

/** A header whose functions are for those who link the repo, though layers.txt asks for no users of them. */
typedef struct {
    char *place;
    char *header;
} given_header;

/** An offer only a file of the core repo calls, which gives a function that two users in other repos call. */
typedef struct {
    char *place;
    char *offered;
    char *file;
    char *function;
    user_place users[2];
} through_answer;

typedef struct {
    given_header *given;
    size_t given_count;
    through_answer *answers;
    size_t count;
} through_list;

/** Reads through.txt; prints what is wrong with it, and answers 0. */
int through_read(const char *path, const name_list *names, through_list *into);
void through_release(through_list *released);

typedef enum { THROUGH_UNTOLD, THROUGH_PROVEN, THROUGH_UNTRUE } through_outcome;

/**
 * Looks in the checkout whether what an answer says of the offer is true: that the file is one of the repo's own
 * sources, holds the body of the function and names the offer in its code, and that a given header declares the
 * function. Prints what is not.
 *
 * @implNote One step only: a user in the core repo is refused as the list is read, so no answer leads to another.
 */
through_outcome through_judge(const through_list *list, const char *repository, const char *place, const char *offered);

#endif
