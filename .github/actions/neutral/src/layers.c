#include "layers.h"

#include <stdlib.h>
#include <string.h>

#include "say.h"

static size_t layer_named(const layer_map *layers, const char *wanted) {
    size_t at = 0;
    while (at < layers->names.count && strcmp(layers->names.items[at], wanted) != 0) {
        at++;
    }
    return at;
}

static int read_repo(const text_list *line, layer_map *into) {
    int is_core = line->count == 5 && strcmp(line->items[4], "core") == 0;
    if ((line->count != 4 && !is_core) || layer_named(into, line->items[1]) == into->names.count ||
        !starts_with(line->items[2], "git:") || !is_repo_name(line->items[3])) {
        return 0;
    }
    into->repos = memory_grown(into->repos, into->repo_count + 1, sizeof *into->repos);
    into->repos[into->repo_count++] =
        (layered_repo){layer_named(into, line->items[1]), text_copy(line->items[2], strlen(line->items[2])),
                       text_copy(line->items[3], strlen(line->items[3])), is_core};
    return 1;
}

static int read_offer(const text_list *line, layer_map *into) {
    int is_members = strcmp(line->items[0], "members") == 0;
    if (line->count != 3 || (!is_members && strcmp(line->items[0], "functions") != 0)) {
        return 0;
    }
    into->offers = memory_grown(into->offers, into->offer_count + 1, sizeof *into->offers);
    into->offers[into->offer_count++] =
        (offered_place){is_members, text_copy(line->items[1], strlen(line->items[1])),
                        text_copy(line->items[2], strlen(line->items[2]))};
    return 1;
}

static int read_layer_line(const text_list *line, layer_map *into) {
    if (strcmp(line->items[0], "layer") == 0 && line->count == 2) {
        list_append(&into->names, line->items[1], strlen(line->items[1]));
        return 1;
    }
    if (strcmp(line->items[0], "outside") == 0 && line->count == 2 && is_plain_name(line->items[1])) {
        list_append(&into->outside, line->items[1], strlen(line->items[1]));
        return 1;
    }
    if (strcmp(line->items[0], "look") == 0 && line->count == 2 && is_plain_name(line->items[1]) &&
        strchr(line->items[1], '/') == NULL) {
        list_append(&into->looked, line->items[1], strlen(line->items[1]));
        return 1;
    }
    return strcmp(line->items[0], "repo") == 0 ? read_repo(line, into) : read_offer(line, into);
}

int layers_read(const char *path, layer_map *into) {
    text held = {0};
    int is_sound = file_read(path, &held) == FILE_READ;
    if (!is_sound) {
        say("%s cannot be read", path);
    }
    if (is_sound && text_holds_nul(&held)) {
        say("%s: holds a NUL byte, behind which nobody would read it", path);
        is_sound = 0;
    }
    text_list lines = text_lines(held.bytes);
    for (size_t at = 0; at < lines.count; at++) {
        text_list line = line_words(lines.items[at]);
        if (line.count > 0 && !read_layer_line(&line, into)) {
            say("%s:%zu: no layer, repo, outside, look, functions or members line", path, at + 1);
            is_sound = 0;
        }
        list_release(&line);
    }
    list_release(&lines);
    text_release(&held);
    if (is_sound && (into->repo_count == 0 || into->looked.count == 0)) {
        say("%s: lists no repo, or no organization to look in for users, `look <organization>`", path);
        is_sound = 0;
    }
    return is_sound;
}

const layered_repo *layers_core(const layer_map *layers, const char *place) {
    for (size_t at = 0; at < layers->repo_count; at++) {
        if (layers->repos[at].is_core && is_same_name(layers->repos[at].place, place)) {
            return &layers->repos[at];
        }
    }
    return NULL;
}

const layered_repo *layers_repo(const layer_map *layers, const char *identity) {
    for (size_t at = 0; at < layers->repo_count; at++) {
        if (strcmp(layers->repos[at].identity, identity) == 0) {
            return &layers->repos[at];
        }
    }
    return NULL;
}

void layers_release(layer_map *released) {
    for (size_t at = 0; at < released->repo_count; at++) {
        free(released->repos[at].identity);
        free(released->repos[at].place);
    }
    for (size_t at = 0; at < released->offer_count; at++) {
        free(released->offers[at].place);
        free(released->offers[at].path_start);
    }
    free(released->repos);
    free(released->offers);
    list_release(&released->names);
    list_release(&released->outside);
    list_release(&released->looked);
    memset(released, 0, sizeof *released);
}
