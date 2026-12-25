#ifndef RELEASED_NUMBERS_PINS_H
#define RELEASED_NUMBERS_PINS_H

#include "text.h"

#define PINS_FILE "repo.json"

/**
 * The checkouts a repo is built on, side by side: `places` where each stands, `pinned` which repo and commit it is and
 * what is checked out below it.
 */
typedef struct {
    text_list places;
    text_list pinned;
} pin_list;

/**
 * Reads the members `id`, `commit`, `path` and `nested` of each of repo.json's `dependencies`; 0, saying why, for
 * another form.
 */
int pins_read(const char *bytes, pin_list *into);

/** What is pinned at a place, NULL for nothing. */
const char *pins_at(const pin_list *pins, const char *place);

void pins_release(pin_list *released);

#endif
