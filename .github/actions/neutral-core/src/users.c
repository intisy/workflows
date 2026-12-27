#include "users.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int user_read(const char *written, user_place *into) {
    size_t repo = strcspn(written, "@:");
    size_t place = strcspn(written, ":");
    if (memchr(written, '/', repo) == NULL || written[place] != ':' || written[place + 1] == '\0') {
        return 0;
    }
    into->repo = text_copy(written, repo);
    into->ref = repo < place ? text_copy(written + repo + 1, place - repo - 1) : text_copy("HEAD", 4);
    into->path = text_copy(written + place + 1, strlen(written) - place - 1);
    return is_plain_name(into->repo) && is_plain_name(into->ref);
}

void user_release(user_place *released) {
    free(released->repo);
    free(released->ref);
    free(released->path);
}

static int is_listed_name(const name_list *names, const char *wanted) {
    for (size_t at = 0; at < names->count; at++) {
        if (!names->items[at].is_layer && strcmp(names->items[at].shown, wanted) == 0) {
            return 1;
        }
    }
    return 0;
}

static const application *application_of(const user_map *known, const char *id) {
    for (size_t at = 0; at < known->application_count; at++) {
        if (strcmp(known->applications[at].id, id) == 0) {
            return &known->applications[at];
        }
    }
    return NULL;
}

static const serving_repo *serving_repo_of(const user_map *known, const char *repo) {
    for (size_t at = 0; at < known->repo_count; at++) {
        if (is_same_name(known->repos[at].repo, repo)) {
            return &known->repos[at];
        }
    }
    return NULL;
}

/** Reads `application <id> <name>...`. */
static int read_application(const text_list *line, user_map *into) {
    if (line->count < 3 || application_of(into, line->items[1]) != NULL) {
        return 0;
    }
    into->applications = memory_grown(into->applications, into->application_count + 1, sizeof *into->applications);
    application *read = &into->applications[into->application_count++];
    *read = (application){text_copy(line->items[1], strlen(line->items[1])), {0}};
    int is_sound = strcmp(read->id, "nothing") != 0;
    for (size_t at = 2; at < line->count; at++) {
        list_append(&read->names, line->items[at], strlen(line->items[at]));
        is_sound = is_sound && is_listed_name(into->names, line->items[at]);
    }
    return is_sound;
}

static int says_nothing(const text_list *line) {
    return line->count > 4 && strcmp(line->items[2], "nothing") == 0 && strcmp(line->items[3], "because") == 0;
}

/** Reads `serves <repo> <application>...` or `serves <repo> nothing because <reason>`. */
static int read_serving(const text_list *line, user_map *into) {
    if (line->count < 3 || strchr(line->items[1], '/') == NULL || !is_plain_name(line->items[1]) ||
        serving_repo_of(into, line->items[1]) != NULL) {
        return 0;
    }
    into->repos = memory_grown(into->repos, into->repo_count + 1, sizeof *into->repos);
    serving_repo *read = &into->repos[into->repo_count++];
    *read = (serving_repo){text_copy(line->items[1], strlen(line->items[1])), {0}};
    if (says_nothing(line)) {
        return 1;
    }
    int is_sound = 1;
    for (size_t at = 2; at < line->count; at++) {
        list_append(&read->served, line->items[at], strlen(line->items[at]));
        is_sound = is_sound && application_of(into, line->items[at]) != NULL;
    }
    return is_sound;
}

static int read_line(const text_list *line, user_map *into) {
    if (strcmp(line->items[0], "application") == 0) {
        return read_application(line, into);
    }
    return strcmp(line->items[0], "serves") == 0 && read_serving(line, into);
}

int users_read(const char *path, const name_list *names, user_map *into) {
    text held = {0};
    into->names = names;
    int is_sound = file_read(path, &held) == FILE_READ;
    text_list lines = text_lines(held.bytes);
    for (size_t at = 0; at < lines.count; at++) {
        text_list line = line_words(lines.items[at]);
        if (line.count > 0 && !read_line(&line, into)) {
            fprintf(stderr,
                    "%s:%zu: neither `application <id> <name of names.txt>...` nor `serves <repo> nothing because "
                    "<reason>` or `serves <repo> <application>...`, each application above it and each repo once\n",
                    path, at + 1);
            is_sound = 0;
        }
        list_release(&line);
    }
    list_release(&lines);
    text_release(&held);
    return is_sound;
}

void users_release(user_map *released) {
    for (size_t at = 0; at < released->application_count; at++) {
        free(released->applications[at].id);
        list_release(&released->applications[at].names);
    }
    for (size_t at = 0; at < released->repo_count; at++) {
        free(released->repos[at].repo);
        list_release(&released->repos[at].served);
    }
    free(released->applications);
    free(released->repos);
    memset(released, 0, sizeof *released);
}

/** What a user serves: the applications users.txt tells, and each name it holds with the application that name means. */
static text_list things_served(const user_map *known, const serving_repo *repo, const user_place *user) {
    text_list served = {0};
    hit_list held = {0};
    char *whole = text_joined(user->repo, " ", user->path);
    for (size_t at = 0; at < repo->served.count; at++) {
        list_append(&served, repo->served.items[at], strlen(repo->served.items[at]));
    }
    names_find(known->names, VENDORS_ALONE, "", whole, strlen(whole), &held);
    for (size_t at = 0; at < held.count; at++) {
        const char *shown = known->names->items[held.items[at].name].shown;
        list_append(&served, shown, strlen(shown));
        for (size_t of = 0; of < known->application_count; of++) {
            const application *meant = &known->applications[of];
            if (list_holds(&meant->names, shown)) {
                list_append(&served, meant->id, strlen(meant->id));
            }
        }
    }
    hits_release(&held);
    free(whole);
    return served;
}

static int is_any_shared(const text_list *one, const text_list *other) {
    int is_shared = 0;
    for (size_t at = 0; at < one->count && !is_shared; at++) {
        is_shared = list_holds(other, one->items[at]);
    }
    return is_shared;
}

int users_serve_different_things(const user_map *known, const user_place users[2]) {
    const serving_repo *repos[2] = {serving_repo_of(known, users[0].repo), serving_repo_of(known, users[1].repo)};
    for (size_t at = 0; at < 2; at++) {
        if (repos[at] == NULL) {
            fprintf(stderr,
                    "users.txt does not say what %s serves, so it counts as no user. Fix: add `serves %s <application>` "
                    "or `serves %s nothing because <reason>` there\n",
                    users[at].repo, users[at].repo, users[at].repo);
        }
    }
    if (repos[0] == NULL || repos[1] == NULL || repos[0] == repos[1]) {
        return 0;
    }
    text_list one = things_served(known, repos[0], &users[0]);
    text_list other = things_served(known, repos[1], &users[1]);
    int is_shared = is_any_shared(&one, &other);
    list_release(&one);
    list_release(&other);
    return !is_shared;
}
