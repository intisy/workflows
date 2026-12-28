#include "outlived.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "git.h"
#include "surface.h"
#include "tree.h"

#define LONG_LIVED 2
#define FIX "Fix: take its line out, or have through.txt await the branch that brings it\n"

/** A branch of the core repo that is looked at, the two long-lived ones first. */
typedef struct {
    const char *branch;
    char *commit;
    offer_set offered;
    int is_needed;
} state;

typedef struct {
    const char *repository;
    const decision_lists *lists;
    const char *place;
    state *states;
    size_t count;
    long findings;
} search;

static source_tree tree_of(const search *in, size_t at) {
    return (source_tree){in->repository, in->states[at].commit};
}

static int is_offered(const offer_set *offered, const char *key) {
    for (size_t at = 0; at < offered->count; at++) {
        if (strcmp(offered->items[at].key, key) == 0) {
            return 1;
        }
    }
    return list_holds(&offered->declared, key);
}

/** Has the first state in which `is_true_in` holds count as needed; 0 when there is none. */
static int is_true_anywhere(search *in, const void *asked, int (*is_true_in)(const search *, size_t, const void *)) {
    for (size_t at = 0; at < in->count; at++) {
        if (in->states[at].commit != NULL && is_true_in(in, at, asked)) {
            in->states[at].is_needed = 1;
            return 1;
        }
    }
    in->findings++;
    return 0;
}

static int is_used_offer_in(const search *in, size_t at, const void *asked) {
    return is_offered(&in->states[at].offered, ((const used_answer *)asked)->offered);
}

static int is_way_true_in(const search *in, size_t at, const void *asked) {
    const through_answer *answer = asked;
    source_tree tree = tree_of(in, at);
    return is_offered(&in->states[at].offered, answer->offered) &&
           through_what_is_untrue(&in->lists->through, &tree, &in->states[at].offered, answer) == NULL;
}

static int is_header_needed_in(const search *in, size_t at, const void *asked) {
    const given_header *given = asked;
    const through_list *through = &in->lists->through;
    source_tree tree = tree_of(in, at);
    int is_needed = 0;
    for (size_t way = 0; way < through->count && !is_needed; way++) {
        const through_answer *answer = &through->answers[way];
        is_needed = strcmp(answer->place, given->place) == 0 && through_declares(&tree, given->header, answer->function);
    }
    return is_needed;
}

static void judge_answers(search *in) {
    const answer_list *answers = &in->lists->answers;
    const through_list *through = &in->lists->through;
    for (size_t at = 0; at < answers->used_count; at++) {
        const used_answer *used = &answers->used[at];
        if (strcmp(used->place, in->place) == 0 && !is_true_anywhere(in, used, is_used_offer_in)) {
            fprintf(stderr, "answers.txt: %s offers '%s' no more. " FIX, in->place, used->offered);
        }
    }
    for (size_t at = 0; at < through->count; at++) {
        const through_answer *way = &through->answers[at];
        if (strcmp(way->place, in->place) == 0 && !is_true_anywhere(in, way, is_way_true_in)) {
            fprintf(stderr, "through.txt: %s needs '%s' no more for '%s' of %s. " FIX, in->place, way->offered,
                    way->function, way->file);
        }
    }
    for (size_t at = 0; at < through->given_count; at++) {
        const given_header *given = &through->given[at];
        if (strcmp(given->place, in->place) == 0 && !is_true_anywhere(in, given, is_header_needed_in)) {
            fprintf(stderr, "through.txt: %s of %s declares no function a line there names. " FIX, given->header,
                    in->place);
        }
    }
}

static void judge_awaited(search *in) {
    for (size_t at = LONG_LIVED; at < in->count; at++) {
        const state *awaited = &in->states[at];
        if (!awaited->is_needed) {
            fprintf(stderr, "through.txt: no answer needs %s of %s, %s. Fix: take its line out\n", awaited->branch,
                    in->place, awaited->commit == NULL ? "which is gone" : "as each is true on development or main");
            in->findings++;
        }
    }
}

static void add_state(search *in, const char *branch) {
    char *begun = text_joined("rev-parse --verify --quiet \"refs/remotes/origin", "/", branch);
    char *asked = text_joined(begun, "\"", "");
    in->states = memory_grown(in->states, in->count + 1, sizeof *in->states);
    in->states[in->count++] = (state){.branch = branch, .commit = git_line(in->repository, asked)};
    free(asked);
    free(begun);
}

static int read_states(search *in, const layered_repo *self) {
    const through_list *through = &in->lists->through;
    add_state(in, "development");
    add_state(in, "main");
    for (size_t at = 0; at < through->awaited_count; at++) {
        if (strcmp(through->awaited[at].place, in->place) == 0) {
            add_state(in, through->awaited[at].branch);
        }
    }
    int is_read = in->states[0].commit != NULL && in->states[1].commit != NULL;
    for (size_t at = 0; at < in->count && is_read; at++) {
        state *held = &in->states[at];
        is_read =
            held->commit == NULL || surface_offers_at(in->repository, held->commit, in->lists, self, &held->offered);
    }
    return is_read;
}

int outlived_run(const char *repository, const decision_lists *lists) {
    const layered_repo *self = lists_self(lists, repository);
    if (self == NULL) {
        return 2;
    }
    search in = {.repository = repository, .lists = lists, .place = self->place};
    int is_read = read_states(&in, self);
    if (is_read) {
        judge_answers(&in);
        judge_awaited(&in);
    } else {
        fprintf(stderr, "neutral-core: %s tells not what its development and its main hold. Fix: git fetch origin\n",
                repository);
    }
    for (size_t at = 0; at < in.count; at++) {
        free(in.states[at].commit);
        offers_release(&in.states[at].offered);
    }
    free(in.states);
    return !is_read ? 2 : in.findings > 0;
}
