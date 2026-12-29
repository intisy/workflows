#include "novelty.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    const offer_set *before;
    const offer_set *now;
    /** For each offer of `before`, whether something new was taken for it already. */
    char *is_spent;
    /** For each offer of `now`, the shape it was called before, or whether it is a contract nobody knew. */
    const offer **former;
    char *is_new_contract;
    /** The symbols of the descriptions of the ids that are new in library.json. */
    text_list new_symbols;
} comparison;

static int is_same(const char *first, const char *second) {
    return strcmp(first, second) == 0;
}

static const offer *found_offer(const offer_set *offers, offer_kind kind, const char *key) {
    for (size_t at = 0; at < offers->count; at++) {
        if (offers->items[at].kind == kind && is_same(offers->items[at].key, key)) {
            return &offers->items[at];
        }
    }
    return NULL;
}

static int offers_contract(const offer_set *offers, const char *id) {
    return found_offer(offers, OFFER_CONTRACT, id) != NULL || list_holds(&offers->declared, id);
}

/**
 * Whether it stands in a table copied from another contract, which offers it. A copy of a contract that stands here too
 * is believed only where that one has the table as its own.
 */
static int is_copied(const offer_set *offers, const offer *held) {
    if (held->origin[0] == '\0') {
        return 0;
    }
    for (size_t at = 0; at < offers->count; at++) {
        const offer *table = &offers->items[at];
        if (table->is_table && table->origin[0] == '\0' && is_same(table->contract, held->origin) &&
            is_same(table->key, held->table)) {
            return 1;
        }
    }
    return found_offer(offers, OFFER_CONTRACT, held->origin) == NULL;
}

static int offers_own(const offer_set *offers, offer_kind kind, const char *key) {
    for (size_t at = 0; at < offers->count; at++) {
        const offer *held = &offers->items[at];
        if (held->kind == kind && is_same(held->key, key) && !is_copied(offers, held)) {
            return 1;
        }
    }
    return 0;
}

static const char *name_in_shape(const offer *part) {
    return part->key + strlen(part->parent) + 1;
}

/** Whether every part of the first shape is one of the second too; one without parts is like none. */
static int parts_stand_in(const offer_set *first, const char *shape, const offer_set *second, const char *other) {
    size_t parts = 0;
    for (size_t at = 0; at < first->count; at++) {
        const offer *part = &first->items[at];
        if (part->kind != OFFER_PART || !is_same(part->parent, shape)) {
            continue;
        }
        char *key = text_joined(other, ".", name_in_shape(part));
        int is_there = found_offer(second, OFFER_PART, key) != NULL;
        free(key);
        if (!is_there) {
            return 0;
        }
        parts++;
    }
    return parts > 0;
}

static size_t place_in(const offer_set *offers, const offer *held) {
    return (size_t)(held - offers->items);
}

static const offer *former_shape(const comparison *compared, const char *key) {
    for (size_t at = 0; at < compared->before->count; at++) {
        const offer *former = &compared->before->items[at];
        if (former->kind == OFFER_SHAPE && !compared->is_spent[at] &&
            found_offer(compared->now, OFFER_SHAPE, former->key) == NULL &&
            parts_stand_in(compared->before, former->key, compared->now, key) &&
            parts_stand_in(compared->now, key, compared->before, former->key)) {
            return former;
        }
    }
    return NULL;
}

static void spend(comparison *compared, offer_kind kind, const char *key) {
    for (size_t at = 0; at < compared->before->count; at++) {
        const offer *held = &compared->before->items[at];
        compared->is_spent[at] = compared->is_spent[at] || (held->kind == kind && is_same(held->key, key));
    }
}

static const offer *known_former(const comparison *compared, const char *key) {
    for (size_t at = 0; at < compared->now->count; at++) {
        if (compared->former[at] != NULL && is_same(compared->now->items[at].key, key)) {
            return compared->former[at];
        }
    }
    return NULL;
}

static void match_renamed_shapes(comparison *compared) {
    for (size_t at = 0; at < compared->now->count; at++) {
        const offer *held = &compared->now->items[at];
        if (held->kind != OFFER_SHAPE || found_offer(compared->before, OFFER_SHAPE, held->key) != NULL ||
            known_former(compared, held->key) != NULL) {
            continue;
        }
        const offer *former = former_shape(compared, held->key);
        if (former != NULL) {
            compared->former[at] = former;
            spend(compared, OFFER_SHAPE, former->key);
        }
    }
}

/** The contract that is gone and had the table, or NULL. */
static const offer *former_contract(const comparison *compared, const char *table) {
    for (size_t at = 0; at < compared->before->count; at++) {
        const offer *former = &compared->before->items[at];
        if (former->kind == OFFER_CONTRACT && !compared->is_spent[at] && is_same(former->table, table) &&
            !offers_contract(compared->now, former->key)) {
            return former;
        }
    }
    return NULL;
}

/** Whether only a header told of the table before, so that some contract may be the first to describe it. */
static int is_free_table(const offer_set *before, const char *table) {
    for (size_t at = 0; at < before->count; at++) {
        const offer *held = &before->items[at];
        if (held->kind == OFFER_SHAPE && is_same(held->key, table) && held->contract[0] != '\0') {
            return 0;
        }
    }
    return found_offer(before, OFFER_SHAPE, table) != NULL;
}

/** Whether the symbol is that of the table's description, which every library names after the table. */
static int describes(const char *symbol, const char *table) {
    return starts_with(symbol, table) && is_same(symbol + strlen(table), "_description");
}

/** Whether library.json gave the table to an id before that still stands. */
static int is_table_declared(const comparison *compared, const char *table) {
    const offer_set *before = compared->before;
    for (size_t at = 0; at < before->declared.count; at++) {
        if (describes(before->declared_symbols.items[at], table) &&
            offers_contract(compared->now, before->declared.items[at])) {
            return 1;
        }
    }
    return 0;
}

/** Whether a contract of now that was known, or an earlier new one, describes the table. */
static int is_table_taken(const comparison *compared, size_t end, const char *table) {
    for (size_t at = 0; at < compared->now->count; at++) {
        const offer *held = &compared->now->items[at];
        if (held->kind == OFFER_CONTRACT && is_same(held->table, table) &&
            (at < end || offers_contract(compared->before, held->key))) {
            return 1;
        }
    }
    return 0;
}

static int is_contract_new(comparison *compared, size_t at) {
    const offer *held = &compared->now->items[at];
    if (offers_contract(compared->before, held->key)) {
        return 0;
    }
    if (held->table[0] == '\0') {
        return 1;
    }
    const offer *renamed = known_former(compared, held->table);
    const char *table = renamed == NULL ? held->table : renamed->key;
    const offer *former = former_contract(compared, table);
    if (former != NULL) {
        compared->is_spent[place_in(compared->before, former)] = 1;
        return 0;
    }
    return !is_free_table(compared->before, table) || is_table_declared(compared, table) ||
           is_table_taken(compared, at, held->table);
}

static void find_new_contracts(comparison *compared) {
    for (size_t at = 0; at < compared->now->count; at++) {
        compared->is_new_contract[at] =
            compared->now->items[at].kind == OFFER_CONTRACT && is_contract_new(compared, at) ? 1 : 0;
    }
}

static void append_new(new_offer_list *into, const char *place, const char *key) {
    for (size_t at = 0; at < into->count; at++) {
        if (is_same(into->items[at].key, key)) {
            return;
        }
    }
    into->items = memory_grown(into->items, into->count + 1, sizeof *into->items);
    into->items[into->count++] = (new_offer){place, key};
}

/** Whether an id that is gone stood for the same description, and no other new one was taken for it. */
static int is_declared_anew(const comparison *compared, const char *symbol, text_list *spent) {
    const offer_set *before = compared->before;
    for (size_t at = 0; at < before->declared.count && symbol[0] != '\0'; at++) {
        const char *former = before->declared.items[at];
        if (is_same(before->declared_symbols.items[at], symbol) && !offers_contract(compared->now, former) &&
            !list_holds(spent, former)) {
            list_append(spent, former, strlen(former));
            return 1;
        }
    }
    return 0;
}

static void find_new_declared(comparison *compared, new_offer_list *into) {
    const offer_set *now = compared->now;
    text_list spent = {0};
    for (size_t at = 0; at < now->declared.count; at++) {
        const char *id = now->declared.items[at];
        if (!offers_contract(compared->before, id) && found_offer(now, OFFER_CONTRACT, id) == NULL &&
            !is_declared_anew(compared, now->declared_symbols.items[at], &spent)) {
            const char *symbol = now->declared_symbols.items[at];
            append_new(into, "library.json", id);
            list_append(&compared->new_symbols, symbol, strlen(symbol));
        }
    }
    list_release(&spent);
}

/** Whether a contract nobody knew describes the shape, so that the answer for the contract is one for the shape. */
static int is_in_new_contract(const comparison *compared, const char *shape) {
    for (size_t at = 0; at < compared->new_symbols.count; at++) {
        if (describes(compared->new_symbols.items[at], shape)) {
            return 1;
        }
    }
    for (size_t at = 0; at < compared->now->count; at++) {
        const offer *held = &compared->now->items[at];
        if (held->kind != OFFER_SHAPE || !is_same(held->key, shape) || is_copied(compared->now, held)) {
            continue;
        }
        const offer *contract = found_offer(compared->now, OFFER_CONTRACT, held->contract);
        if (contract != NULL && compared->is_new_contract[place_in(compared->now, contract)]) {
            return 1;
        }
    }
    return 0;
}

/** Whether a text described the table before, under this name or the one it had. */
static int was_described(const comparison *compared, const char *table) {
    const offer *renamed = known_former(compared, table);
    const char *former = renamed == NULL ? table : renamed->key;
    for (size_t at = 0; at < compared->before->count; at++) {
        const offer *held = &compared->before->items[at];
        if (held->is_table && held->contract[0] != '\0' && is_same(held->key, former)) {
            return 1;
        }
    }
    return 0;
}

static int is_shape_new(const comparison *compared, const offer *held) {
    return !offers_own(compared->before, OFFER_SHAPE, held->key) && known_former(compared, held->key) == NULL &&
           !is_in_new_contract(compared, held->key) && (held->is_table || was_described(compared, held->table));
}

static int is_part_new(const comparison *compared, const offer *held) {
    if (offers_own(compared->before, OFFER_PART, held->key)) {
        return 0;
    }
    return offers_own(compared->before, OFFER_SHAPE, held->parent) ||
           (found_offer(compared->now, OFFER_CONTRACT, held->parent) != NULL &&
            found_offer(compared->before, OFFER_CONTRACT, held->parent) != NULL);
}

static int is_new(const comparison *compared, size_t at) {
    const offer *held = &compared->now->items[at];
    if (!held->is_asked || is_copied(compared->now, held)) {
        return 0;
    }
    switch (held->kind) {
    case OFFER_CONTRACT:
        return compared->is_new_contract[at];
    case OFFER_SHAPE:
        return is_shape_new(compared, held);
    case OFFER_PART:
        return is_part_new(compared, held);
    default:
        return found_offer(compared->before, OFFER_FUNCTION, held->key) == NULL;
    }
}

static int is_asked_for(const new_offer_list *asked, const char *key) {
    for (size_t at = 0; at < asked->count; at++) {
        if (is_same(asked->items[at].key, key)) {
            return 1;
        }
    }
    return 0;
}

static int is_carried(const comparison *compared, const offer *held, const new_offer_list *asked) {
    int is_inside = held->kind == OFFER_SHAPE || held->kind == OFFER_PART;
    const char *shape = held->kind == OFFER_PART ? held->parent : held->key;
    return is_inside && held->is_asked && !is_asked_for(asked, held->key) && !is_copied(compared->now, held) &&
           !offers_own(compared->before, held->kind, held->key) && known_former(compared, shape) == NULL;
}

/** The contract whose text tells of the shape, or else the header it stands in. */
static const char *carrier_of(const offer_set *now, const offer *held) {
    for (size_t at = 0; at < now->count && held->kind == OFFER_SHAPE; at++) {
        if (is_same(now->items[at].key, held->key) && now->items[at].contract[0] != '\0') {
            return now->items[at].contract;
        }
    }
    return held->kind == OFFER_SHAPE ? held->place : held->parent;
}

static void append_carried(carried_offer_list *into, const offer_set *now, const offer *held) {
    for (size_t at = 0; at < into->count; at++) {
        if (is_same(into->items[at].key, held->key)) {
            return;
        }
    }
    into->items = memory_grown(into->items, into->count + 1, sizeof *into->items);
    into->items[into->count++] = (carried_offer){held->key, carrier_of(now, held)};
}

new_offer_list novelty_between(const offer_set *before, const offer_set *now, carried_offer_list *carried) {
    comparison compared = {before, now, calloc(before->count + 1, 1), NULL, calloc(now->count + 1, 1), {0}};
    compared.former = calloc(now->count + 1, sizeof *compared.former);
    new_offer_list found = {0};
    new_offer_list declared = {0};
    if (compared.is_spent == NULL || compared.former == NULL || compared.is_new_contract == NULL) {
        abort();
    }
    match_renamed_shapes(&compared);
    find_new_contracts(&compared);
    find_new_declared(&compared, &declared);
    for (size_t at = 0; at < now->count; at++) {
        if (is_new(&compared, at)) {
            append_new(&found, now->items[at].place, now->items[at].key);
        }
    }
    for (size_t at = 0; at < declared.count; at++) {
        append_new(&found, declared.items[at].place, declared.items[at].key);
    }
    for (size_t at = 0; at < now->count && carried != NULL; at++) {
        if (is_carried(&compared, &now->items[at], &found)) {
            append_carried(carried, now, &now->items[at]);
        }
    }
    free(declared.items);
    list_release(&compared.new_symbols);
    free(compared.is_spent);
    free(compared.is_new_contract);
    free(compared.former);
    return found;
}
