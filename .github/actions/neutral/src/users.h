#ifndef NEUTRAL_USERS_H
#define NEUTRAL_USERS_H

#include "foreign.h"
#include "lists.h"
#include "pinned.h"
#include "uses.h"

typedef enum {
    /** It has no uses.txt, so it uses nothing. */
    USER_SILENT,
    USER_READ,
    /** `why` tells what keeps anybody from knowing. */
    USER_UNREADABLE
} user_state;

/** A public repo of an organization that is looked in, neither archived nor a fork. */
typedef struct {
    char *place;
    int is_core;
    foreign_repo repo;
    user_state state;
    char *why;
    /** The ref its uses.txt was read from. */
    const char *tip;
    uses_told uses;
} using_repo;

/** Every repo that may use a part, and those a judged one pins. Each is asked once, when somebody first needs to know. */
typedef struct {
    const decision_lists *lists;
    const char *listing;
    const char *server;
    const char *work;
    using_repo *repos;
    size_t count;
    int is_asked;
    int is_known;
    pinned_list pinned;
} user_list;

/**
 * Reads the listing, a line `<owner>/<repo> <is archived> <is a fork>` for each public repo of the organizations looked in, and
 * from each repo its uses.txt. Answers 0, saying why, when the listing does not tell them all.
 */
int users_ask(user_list *users);
void users_release(user_list *released);

/** What a part is, which decides how a file shows that it uses it. A part can be several, or nobody knows, which is all of them. */
enum {
    PART_NAME = 1,
    /** A table, struct or enum, or what stands in one, which `of <contract>` may name in place of the whole. */
    PART_SHAPE = 2,
    PART_CONTRACT = 4,
    PART_HEADER = 8,
    PART_ANY = 15
};

/** Where the name of a part begins in what stands in something, as in `table.operation`; NULL for a part that stands alone. */
const char *part_within(const char *key);

/** What a line has to show of its part. */
typedef struct {
    unsigned kinds;
    /** The contracts that offer the part, one of which `of <contract>` has to tell; NULL where nobody can know them yet. */
    const text_list *contracts;
    /** For a header the one function its line has to be there for; NULL where any will do. */
    const char *function;
} asked_use;

/** Why the files of a line do not show, at the ref, that they use its part; NULL when they do. The caller frees it. */
char *users_why_not(const using_repo *user, const used_part *part, const char *reference, const asked_use *asked);

/** Whether any repo says it uses the part, true or not. */
int users_name(const user_list *users, const char *key);

/** Two repos that serve different things and use a part, with the reasons each line fell short that says it does. */
typedef struct {
    size_t found;
    const using_repo *repos[2];
    text_list short_of;
} two_users;

/** Looks among all but `core`, whose part it is. */
two_users users_of(user_list *users, const char *core, const char *key, const asked_use *asked);
void two_users_release(two_users *released);

/** Says of each repo that could not be read why, since it may be one that is missing. */
void users_say_unreadable(const user_list *users, const char *core);

#endif
