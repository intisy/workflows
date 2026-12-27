#ifndef NEUTRAL_CORE_LAYERS_H
#define NEUTRAL_CORE_LAYERS_H

#include "text.h"

/** A repo by the id of its first commit, the core ones being those the check is for. */
typedef struct {
    size_t layer;
    char *identity;
    char *place;
    int is_core;
} layered_repo;

/** Where a core repo offers something to others: the functions of its headers, or the members a file reads. */
typedef struct {
    int is_members;
    char *place;
    char *path_start;
} offered_place;

typedef struct {
    text_list names;
    layered_repo *repos;
    size_t repo_count;
    offered_place *offers;
    size_t offer_count;
    /** Repos of the core orgs that are no core repo, so that a new one is noticed. */
    text_list outside;
} layer_map;

int layers_read(const char *path, layer_map *into);
void layers_release(layer_map *released);

/** Whether `place` is a core repo, spelled as its line spells it. */
int layers_have_core(const layer_map *layers, const char *place);

const layered_repo *layers_repo(const layer_map *layers, const char *identity);

#endif
