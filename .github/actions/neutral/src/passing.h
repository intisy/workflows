#ifndef NEUTRAL_PASSING_H
#define NEUTRAL_PASSING_H

#include "offers.h"
#include "users.h"

/** A header outside of what the core repo offers that two repos include which serve different things. */
typedef struct {
    char *path;
    text held;
    const using_repo *users[2];
} given_header;

/** What is known of one part: why it passes by users of its own or of a function of the core repo, and the lines that fell short. */
typedef struct {
    char *key;
    char *why;
    size_t found;
    const using_repo *user;
    text_list short_of;
} known_part;

/** Decides which new part of a core repo passes. What it finds is kept, since one part can be what several others belong to. */
typedef struct {
    const char *repository;
    const decision_lists *lists;
    const layered_repo *self;
    const offer_set *offered;
    user_list *users;
    known_part *parts;
    size_t part_count;
    given_header *headers;
    size_t header_count;
    /** The C files of the core repo, read when a part without users of its own first asks for them. */
    int is_read;
    text_list files;
    text *sources;
} passing;

/** What a part is by everything that offers it. */
unsigned passing_kinds(const offer_set *offered, const char *key);

/**
 * Why a new part passes, which the caller frees; NULL for one that does not:
 * - two repos use it that serve different things, or a function of the core repo does which a header declares that two such repos
 *   include;
 * - or such a part passes so and it belongs to that: as the function that answers a contract's table, as the one release of what an
 *   operation or a member hands out, or as the count of a list.
 */
char *passing_reason(passing *held, const char *key);

/** Says what is missing for a part that does not pass, with the lines its users have to write. */
void passing_say_missing(passing *held, const char *place, const char *key);

void passing_release(passing *released);

#endif
