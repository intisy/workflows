#ifndef NEUTRAL_RELEASES_H
#define NEUTRAL_RELEASES_H

#include "offers.h"

/** @file Which release of a table needs no users of its own, as a binding calls it for whoever uses the operation it belongs to. */

/**
 * Fills in what the operation of a header frees and hands out. Its name's parenthesis opens at `opened`, `end` is behind its
 * parameters, and `start` is where the struct's body begins.
 */
void release_read(const char *code, size_t start, size_t opened, size_t end, const char *name, offer *into);

/**
 * What a release in a text of contracts frees: its name with what it takes behind the context, as `release_told` puts it. NULL for
 * any other name than `release_...`, and for what takes something else than the context and one thing.
 */
char *release_described(const char *name, const text_list *parameters, size_t count);

/** The parameter of a text and the release it goes to, in one word. */
char *release_told(const char *release, const text_list *parameter);

/** The type of the member `type *name;` whose name stands from `at` to `stop`, where its declaration may be written through; else NULL. */
char *member_holds(const char *code, size_t start, size_t at, size_t stop);

/** The list a member `size_t` counts: the pointer right in front of it that has its name in the singular with `_count`; else NULL. */
char *member_counts(const char *code, size_t start, size_t at, const char *name);

/** Appends the types a header declares, those with a body to `filled` too. */
void release_types(const char *code, offer_set *into);

/**
 * Whether `release` alone of its table frees what `operation` hands out: a type of the library's own whose pointer that answers or
 * fills in, or, in a text of contracts, the very thing the text names it for there.
 * @implNote A header does not say whether a struct behind a pointer that is not const is filled in or only read, so it counts as handed
 * out: a release of a struct that a used operation merely takes so passes, though nobody uses it.
 */
int release_belongs_to(const offer *release, const offer *operation, const offer_set *all);

/**
 * Whether `release` alone of its table frees what a struct's `member` holds, a type the library declares without telling what is in
 * it: a plain struct may just as well be the caller's own.
 */
int release_belongs_to_member(const offer *release, const offer *member, const offer_set *all);

/** Whether `count` counts the list `member`, both of one struct. */
int count_belongs_to(const offer *count, const offer *member);

#endif
