#ifndef NEUTRAL_OFFERS_H
#define NEUTRAL_OFFERS_H

#include "text.h"

typedef enum {
    /** A contract, by its id. */
    OFFER_CONTRACT,
    /** A table of operations, a struct or an enum, by its name. */
    OFFER_SHAPE,
    /** `table.operation`, `struct.member`, `enum.entry`, or `contract/function` where a contract has no table. */
    OFFER_PART,
    /** A function of a header, or a member a loader's declaration may hold. */
    OFFER_FUNCTION
} offer_kind;

/** Something a core repo offers to others. A text is empty where it does not apply. */
typedef struct {
    offer_kind kind;
    char *key;
    /** What a part stands in. */
    char *parent;
    /** The table of a contract whose lines it stands among; for a contract its own table. */
    char *table;
    /** The contract it is described in. */
    char *contract;
    /** For a contract its revision, as the text writes it. */
    char *revision;
    /** For a contract all lines a text tells of it, their words apart by one blank. */
    char *lines;
    /** For a contract the one function its text says answers its table, empty where it names none or several. */
    char *getter;
    /** The contract its table is said to be copied from. */
    char *origin;
    /** The type a release frees, in a text what `release_described` answers; empty for what frees nothing, or more than that. */
    char *frees;
    /** What an operation hands out, each with a blank behind it: `type*` and `type**`, in a text what `release_told` answers. */
    char *hands_out;
    /** The type a member `type *name` of a struct points to and may write to, by a header alone. */
    char *holds;
    /** For a list in a struct the member that counts it. */
    char *count;
    /** Whether it is a prototype `const void *name(void);`, the shape of every function that answers a contract's table. */
    int is_getter;
    /** Whether a text of contracts tells it, and no header. */
    int is_described;
    char *place;
    int is_table;
    /** Whether somebody has to say who uses it when it is new. The others only tell what is known already. */
    int is_asked;
} offer;

typedef struct {
    offer *items;
    size_t count;
    /** The ids library.json states in any of its lists. */
    text_list declared;
    /** For each of them the symbol its description comes from, empty where library.json states none. */
    text_list declared_symbols;
    /** The symbols of the ids that were forgotten, since the tables they describe stay described. */
    text_list forgotten_symbols;
    /** Those library.json states as a service, once for each time, and the revision of each, empty where it states no number. */
    text_list served;
    text_list served_revisions;
    /** The contracts told by texts in folders of tests, which offer nothing. */
    text_list made_up;
    /** The types headers declare. */
    text_list types;
    /** Those of them whose members they tell. */
    text_list filled;
} offer_set;

void offers_release(offer_set *released);

/** A C header's prototypes, inline functions, and the operations and members of its structs. */
void offers_of_header(const char *source, const char *place, offer_set *into);

/** The names a C file reads from a declaration: its string literals that are one word beginning with a small letter. */
void offers_of_reader(const char *source, const char *place, offer_set *into);

/** Whether a file is a text of contracts, by its name or its first line. */
int is_contracts_text(const char *path, const char *bytes);

/**
 * What a text of contracts offers.
 *
 * @implNote Lenient on purpose: whoever writes such a text has tools that refuse one that breaks its form, so an unknown line is
 * passed.
 */
void offers_of_contracts(const char *bytes, const char *place, offer_set *into);

/** Whether a text of contracts or library.json tells of a contract of that id. */
int offers_have_contract(const offer_set *offers, const char *id);

/** The contract of that id a text tells of; NULL for none. */
const offer *offers_contract_told(const offer_set *offers, const char *id);

/** Appends the ids of a text of contracts that stands in a folder of tests. */
void offers_of_made_up_contracts(const char *bytes, offer_set *into);

void offers_of_declaration(const char *json, offer_set *into);

/** The revision of an id library.json states as a service and as nothing else, always the same one; NULL for any other. */
const char *offers_revision_served(const offer_set *offers, const char *id);

/** Passes over what library.json states of the id, but for the symbols of its descriptions. */
void offers_forget_declared(offer_set *offers, const char *id);

#endif
