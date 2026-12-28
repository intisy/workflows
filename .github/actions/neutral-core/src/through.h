#ifndef NEUTRAL_CORE_THROUGH_H
#define NEUTRAL_CORE_THROUGH_H

#include "answers.h"
#include "offers.h"
#include "text.h"
#include "tree.h"
#include "users.h"

/**
 * A header the repo hands out though layers.txt asks for no users of its functions, with two files of other repos that
 * include it by that path, which is how anybody knows that it does.
 */
typedef struct {
    char *place;
    char *header;
    user_place users[2];
} given_header;

/** An offer only a file of the core repo calls, which gives a function that two users in other repos call. */
typedef struct {
    char *place;
    char *offered;
    char *file;
    char *function;
    user_place users[2];
} through_answer;

/** A branch of a core repo that has not landed, so what it brings is looked for there as well. */
typedef struct {
    char *place;
    char *branch;
} awaited_branch;

typedef struct {
    given_header *given;
    size_t given_count;
    through_answer *answers;
    size_t count;
    awaited_branch *awaited;
    size_t awaited_count;
} through_list;

/** Reads through.txt; prints what is wrong with it, and answers 0. */
int through_read(const char *path, const user_map *known, through_list *into);
void through_release(through_list *released);

/**
 * What an answer says of the offer that is not so in that state of the repo, which offers `offered`: that the file is
 * one of its own sources and holds the function's body, that this or a function of the file it comes to names the
 * offer, and that a given header declares the function. NULL when all of it is so. A contract is named by a literal that is its id.
 *
 * @implNote One step only: a user in the core repo is refused as the list is read, so no answer leads to another.
 */
const char *through_what_is_untrue(const through_list *list, const source_tree *tree, const offer_set *offered,
                                   const through_answer *answer);

/** Whether the header stands in that state of the repo and declares the function for others. */
int through_declares(const source_tree *tree, const char *header, const char *function);

/** Whether a true answer names two users for what is offered; prints what is not so of one that is untrue. */
int through_names_users(const through_list *list, const source_tree *tree, const offer_set *offered, const char *place,
                        const char *key);

#endif
