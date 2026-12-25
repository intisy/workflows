#ifndef NEUTRAL_CORE_OFFERS_H
#define NEUTRAL_CORE_OFFERS_H

#include "text.h"

/**
 * Something a core repo offers to others. Its `key` is a contract's id, `table.operation`, `struct.member`,
 * `enum.entry`, or the name of a function, a table or a member read from a declaration.
 */
typedef struct {
    char *key;
    /** The key of what it stands in, empty for none: where that is new itself, one answer is enough for both. */
    char *parent;
    /** A contract's own table, empty for everything else. */
    char *table;
    char *place;
    /** Whether somebody has to say who uses it when it is new. The others only tell what is known already. */
    int is_asked;
} offer;

typedef struct {
    offer *items;
    size_t count;
    /** The ids library.json states in any of its lists. They count where nothing else says something was added. */
    text_list declared;
} offer_set;

void offers_release(offer_set *released);

/** The first offer of that key, one that is asked before one that is not; NULL for none. */
const offer *offers_find(const offer_set *offers, const char *key);

/** A C header's prototypes, inline functions, and the operations and members of its structs. */
void offers_of_header(const char *source, const char *place, offer_set *into);

/** The names a C file reads from a declaration: its string literals that are one word beginning with a small letter. */
void offers_of_reader(const char *source, const char *place, offer_set *into);

/** Whether a file is a text of contracts, by its name or its first line. */
int is_contracts_text(const char *path, const char *bytes);

/**
 * What a text of contracts offers. A definition copied from another contract (`of`) is offered there, not here.
 *
 * @implNote Lenient on purpose: weivel's own tools refuse a text that breaks its form, so an unknown line is passed.
 */
void offers_of_contracts(const char *bytes, const char *place, offer_set *into);

void offers_of_declaration(const char *json, offer_set *into);

#endif
