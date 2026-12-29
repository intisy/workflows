#include "passing.h"

#include <stdlib.h>
#include <string.h>

#include "code.h"
#include "releases.h"
#include "say.h"
#include "surface.h"

unsigned passing_kinds(const offer_set *offered, const char *key) {
    static const unsigned KINDS[] = {[OFFER_CONTRACT] = PART_CONTRACT,
                                     [OFFER_SHAPE] = PART_SHAPE,
                                     [OFFER_PART] = PART_SHAPE,
                                     [OFFER_FUNCTION] = PART_NAME};
    unsigned kinds = list_holds(&offered->declared, key) ? PART_CONTRACT : 0;
    for (size_t at = 0; at < offered->count; at++) {
        kinds |= strcmp(offered->items[at].key, key) == 0 ? KINDS[offered->items[at].kind] : 0;
    }
    return kinds;
}

text_list passing_contracts(const offer_set *offered, const char *key) {
    text_list contracts = {0};
    for (size_t at = 0; at < offered->count; at++) {
        const offer *held = &offered->items[at];
        if (strcmp(held->key, key) == 0 && held->contract[0] != '\0') {
            list_append(&contracts, held->contract, strlen(held->contract));
        }
    }
    return contracts;
}

/** Whether it is a file of the core repo a part may pass through: a C file, or a header some repo names and nobody is offered. */
static int is_way(const passing *held, const char *path) {
    if (surface_is_made_up(path)) {
        return 0;
    }
    return ends_with(path, ".c") || (ends_with(path, ".h") && users_name(held->users, path) &&
                                     !surface_is_public(held->lists, held->self, path));
}

static void take_way(passing *held, const char *path, text source) {
    if (ends_with(path, ".h")) {
        held->headers = memory_grown(held->headers, held->header_count + 1, sizeof *held->headers);
        held->headers[held->header_count++] = (given_header){text_copy(path, strlen(path)), source};
    } else {
        held->sources = memory_grown(held->sources, held->files.count + 1, sizeof *held->sources);
        held->sources[held->files.count] = source;
        list_append(&held->files, path, strlen(path));
    }
}

static void read_core(passing *held) {
    text_list all = {0};
    text_list ways = {0};
    held->is_read = 1;
    int answered = checkout_paths(held->repository, held->reading, &all);
    for (size_t at = 0; at < all.count; at++) {
        if (is_way(held, all.items[at])) {
            list_append(&ways, all.items[at], strlen(all.items[at]));
        }
    }
    checkout_file *files = memory_grown(NULL, ways.count + 1, sizeof *files);
    answered = checkout_files(held->repository, held->reading, &ways, files) && answered;
    for (size_t at = 0; at < ways.count; at++) {
        if (answered && files[at].outcome == FILE_READ) {
            take_way(held, ways.items[at], files[at].held);
            files[at].held = (text){0};
        }
    }
    checkout_files_release(files, ways.count);
    list_release(&ways);
    list_release(&all);
}

/** Whether the function, or one of its file it comes to, names the part: a contract by its id, anything else as code. */
static int is_function_naming(const passing *held, const char *source, const char *function, const char *key) {
    if (offers_have_contract(held->offered, key)) {
        return code_uses_text(source, function, key) == USE_FOUND;
    }
    const char *within = part_within(key);
    char *whole = text_copy(key, within == NULL ? strlen(key) : (size_t)(within - key) - 1);
    int is_named = code_uses(source, function, whole, within) == USE_FOUND;
    free(whole);
    return is_named;
}

static int stand_together(const char *path, const char *other) {
    const char *name = strrchr(path, '/');
    const char *other_name = strrchr(other, '/');
    size_t length = name == NULL ? 0 : (size_t)(name - path);
    return length == (other_name == NULL ? 0 : (size_t)(other_name - other)) && strncmp(path, other, length) == 0;
}

/** Why the function lets the part pass by those that include the header; NULL, with what is missing, where they are too few. */
static char *reason_by_header(passing *held, const char *file, const char *function, const given_header *given, text_list *short_of) {
    text_list named = {0};
    list_append(&named, function, strlen(function));
    asked_use asked = {PART_HEADER, NULL, &named};
    two_users two = users_of(held->users, held->self->place, given->path, &asked);
    char *why = NULL;
    if (two.found == 2) {
        why = text_formatted("%s of %s names it, and %s and %s include %s and name that function", function, file,
                             two.repos[0]->place, two.repos[1]->place, given->path);
    } else {
        char *told = text_formatted("%s of %s names it, but of two different users of that function by %s it has %s", function, file,
                                    given->path, two.found == 0 ? "none" : two.repos[0]->place);
        list_append(short_of, told, strlen(told));
        free(told);
        for (size_t at = 0; at < two.short_of.count; at++) {
            list_append(short_of, two.short_of.items[at], strlen(two.short_of.items[at]));
        }
    }
    list_release(&named);
    two_users_release(&two);
    return why;
}

/** Why the part passes through one function of the core repo, which never is the part itself. */
static char *reason_by_function(passing *held, size_t file, const char *function, const char *key, text_list *short_of) {
    const char *path = held->files.items[file];
    char *why = NULL;
    for (size_t at = 0; at < held->header_count && why == NULL && strcmp(function, key) != 0; at++) {
        const given_header *given = &held->headers[at];
        if (stand_together(path, given->path) && code_declares(given->held.bytes, function) &&
            is_function_naming(held, held->sources[file].bytes, function, key)) {
            why = reason_by_header(held, path, function, given, short_of);
        }
    }
    return why;
}

static char *reason_in_file(passing *held, size_t file, const char *key, text_list *short_of) {
    const char *within = part_within(key);
    const char *source = held->sources[file].bytes;
    char *why = NULL;
    if (!code_may_use(source, within == NULL ? key : within)) {
        return NULL;
    }
    text_list functions = code_functions(source);
    for (size_t at = 0; at < functions.count && why == NULL; at++) {
        why = reason_by_function(held, file, functions.items[at], key, short_of);
    }
    list_release(&functions);
    return why;
}

static char *reason_through_core(passing *held, const char *key, text_list *short_of) {
    char *why = NULL;
    if (!held->is_read) {
        read_core(held);
    }
    for (size_t at = 0; at < held->files.count && why == NULL && held->header_count > 0; at++) {
        why = reason_in_file(held, at, key, short_of);
    }
    return why;
}

/** @implNote Its place in the list moves with the next part, so nobody keeps it over a second call. */
static const known_part *known(passing *held, const char *key) {
    for (size_t at = 0; at < held->part_count; at++) {
        if (strcmp(held->parts[at].key, key) == 0) {
            return &held->parts[at];
        }
    }
    text_list contracts = passing_contracts(held->offered, key);
    asked_use asked = {passing_kinds(held->offered, key), &contracts, NULL};
    two_users two = users_of(held->users, held->self->place, key, &asked);
    list_release(&contracts);
    known_part part = {text_copy(key, strlen(key)), NULL, two.found, two.repos[0], two.short_of};
    part.why = two.found == 2 ? text_formatted("%s and %s use it", two.repos[0]->place, two.repos[1]->place)
                              : reason_through_core(held, key, &part.short_of);
    held->parts = memory_grown(held->parts, held->part_count + 1, sizeof *held->parts);
    held->parts[held->part_count] = part;
    return &held->parts[held->part_count++];
}

/** Why a part passes that belongs to `other`, if that passes itself. */
static char *reason_beside(passing *held, const char *what, const char *other) {
    const known_part *part = known(held, other);
    return part->why == NULL ? NULL : text_formatted("%s '%s', and %s", what, other, part->why);
}

/** Whether headers declare the function, and always as one that answers a table. */
static int is_getter(const offer_set *offers, const char *key) {
    size_t declared = 0;
    for (size_t at = 0; at < offers->count; at++) {
        const offer *held = &offers->items[at];
        if (held->kind == OFFER_FUNCTION && strcmp(held->key, key) == 0) {
            if (!held->is_getter) {
                return 0;
            }
            declared++;
        }
    }
    return declared > 0;
}

/** Whether every text that tells of the contract names that function for it. */
static int is_named_alike(const offer_set *offers, const char *contract, const char *getter) {
    for (size_t at = 0; at < offers->count; at++) {
        const offer *held = &offers->items[at];
        if (held->kind == OFFER_CONTRACT && strcmp(held->key, contract) == 0 && strcmp(held->getter, getter) != 0) {
            return 0;
        }
    }
    return 1;
}

static char *reason_as_getter(passing *held, const char *key) {
    const offer_set *all = held->offered;
    char *why = NULL;
    for (size_t at = 0; at < all->count && why == NULL && is_getter(all, key); at++) {
        const offer *contract = &all->items[at];
        if (contract->kind == OFFER_CONTRACT && is_named_alike(all, contract->key, key)) {
            why = reason_beside(held, "it answers the table of", contract->key);
        }
    }
    return why;
}

/** What `part` is to `other`, which may be nothing. */
static const char *belonging(const offer *part, const offer *other, const offer_set *all) {
    return release_belongs_to(part, other, all)          ? "it releases what is handed out by"
           : release_belongs_to_member(part, other, all) ? "it releases what is in"
           : count_belongs_to(part, other)               ? "it counts"
                                                         : NULL;
}

static char *reason_as_belonging(passing *held, const char *key) {
    const offer_set *all = held->offered;
    char *why = NULL;
    for (size_t at = 0; at < all->count && why == NULL; at++) {
        for (size_t of = 0; of < all->count && why == NULL && strcmp(all->items[at].key, key) == 0; of++) {
            const char *what = belonging(&all->items[at], &all->items[of], all);
            why = what == NULL ? NULL : reason_beside(held, what, all->items[of].key);
        }
    }
    return why;
}

char *passing_reason(passing *held, const char *key) {
    const known_part *part = known(held, key);
    if (part->why != NULL) {
        return text_copy(part->why, strlen(part->why));
    }
    char *why = reason_as_getter(held, key);
    return why == NULL ? reason_as_belonging(held, key) : why;
}

/** The end of the line a user writes, for a part a contract may stand for. */
static char *contract_option(const offer_set *offered, const char *key) {
    for (size_t at = 0; at < offered->count; at++) {
        const offer *held = &offered->items[at];
        if (held->kind != OFFER_CONTRACT && held->contract[0] != '\0' && strcmp(held->key, key) == 0) {
            return text_joined(" [of ", held->contract, "]");
        }
    }
    return text_copy("", 0);
}

void passing_say_missing(passing *held, const char *place, const char *key) {
    const known_part *part = known(held, key);
    char *option = contract_option(held->offered, key);
    say("%s offers '%s' anew, and %s%s", place, key,
        part->found == 0 ? "no repo is known to use it" : "of two different users it has one, ",
        part->found == 0 ? "" : part->user->place);
    for (size_t at = 0; at < part->short_of.count; at++) {
        say("  does not count: %s", part->short_of.items[at]);
    }
    say("  Fix: two repos that serve different things each write in " USES_FILE " on their development:");
    say("    serves <application>...");
    say("    used %s <its file that names it>%s [at <its branch, until that lands>]", key, option);
    say("  or leave '%s' with the one it serves. Where %s calls it itself for a function two others use, they name the header "
        "of that function: used <header> <its file that includes it>[+<its file that names the function>]",
        key, held->self->place);
    free(option);
}

void passing_release(passing *released) {
    for (size_t at = 0; at < released->part_count; at++) {
        free(released->parts[at].key);
        free(released->parts[at].why);
        list_release(&released->parts[at].short_of);
    }
    for (size_t at = 0; at < released->header_count; at++) {
        free(released->headers[at].path);
        text_release(&released->headers[at].held);
    }
    for (size_t at = 0; at < released->files.count; at++) {
        text_release(&released->sources[at]);
    }
    free(released->parts);
    free(released->headers);
    free(released->sources);
    list_release(&released->files);
}
