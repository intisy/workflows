#include "answers.h"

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
    return into->ref[0] != '\0';
}

void user_release(user_place *released) {
    free(released->repo);
    free(released->ref);
    free(released->path);
}

/** @implNote An id has neither an underscore nor a capital, so its last dot parts nothing. */
const char *answers_part_of(const char *offered) {
    const char *joint = strpbrk(offered, "/");
    if (joint == NULL) {
        joint = strrchr(offered, '.');
        size_t length = joint == NULL ? 0 : (size_t)(joint - offered);
        joint = strcspn(offered, "_ABCDEFGHIJKLMNOPQRSTUVWXYZ") < length ? joint : NULL;
    }
    return joint == NULL ? NULL : joint + 1;
}

static hit_list names_served(const name_list *names, const user_place *user) {
    hit_list served = {0};
    char *whole = text_joined(user->repo, " ", user->path);
    names_find(names, VENDORS_ALONE, "", whole, strlen(whole), &served);
    free(whole);
    return served;
}

int users_serve_the_same(const name_list *names, const user_place users[2]) {
    hit_list one = names_served(names, &users[0]);
    hit_list another = names_served(names, &users[1]);
    int is_shared = is_same_name(users[0].repo, users[1].repo);
    for (size_t at = 0; at < one.count; at++) {
        for (size_t other = 0; other < another.count; other++) {
            is_shared = is_shared || one.items[at].name == another.items[other].name;
        }
    }
    hits_release(&one);
    hits_release(&another);
    return is_shared;
}

static int read_used(const text_list *line, const name_list *names, answer_list *into) {
    int has_contract = line->count == 7 && strcmp(line->items[5], "of") == 0;
    if (line->count != 5 && !has_contract) {
        return 0;
    }
    into->used = memory_grown(into->used, into->used_count + 1, sizeof *into->used);
    used_answer *answer = &into->used[into->used_count++];
    memset(answer, 0, sizeof *answer);
    answer->place = text_copy(line->items[1], strlen(line->items[1]));
    answer->offered = text_copy(line->items[2], strlen(line->items[2]));
    answer->contract = has_contract ? text_copy(line->items[6], strlen(line->items[6])) : text_copy("", 0);
    return user_read(line->items[3], &answer->users[0]) && user_read(line->items[4], &answer->users[1]) &&
           !users_serve_the_same(names, answer->users);
}

static size_t position_of(const text_list *line, const char *word) {
    size_t at = 0;
    while (at < line->count && strcmp(line->items[at], word) != 0) {
        at++;
    }
    return at;
}

/** Reads `allow <core repo> <times> <name> [in <path start>] because <reason>`. */
static int read_allowed(const text_list *line, answer_list *into) {
    size_t because = position_of(line, "because");
    size_t within = position_of(line, "in");
    int is_within = within + 2 == because;
    size_t end = is_within ? within : because;
    long times = line->count > 2 ? atol(line->items[2]) : 0;
    if (end < 4 || because + 1 >= line->count || times <= 0) {
        return 0;
    }
    const char *path = is_within ? line->items[within + 1] : "";
    into->allowed = memory_grown(into->allowed, into->allowed_count + 1, sizeof *into->allowed);
    into->allowed[into->allowed_count++] =
        (allowed_bound){text_copy(line->items[1], strlen(line->items[1])), words_joined(line, 3, end, " "),
                        text_copy(path, strlen(path)), times, words_joined(line, because + 1, line->count, " ")};
    return 1;
}

static int read_answer(const text_list *line, const name_list *names, answer_list *into) {
    if (strcmp(line->items[0], "used") == 0) {
        return read_used(line, names, into);
    }
    return strcmp(line->items[0], "allow") == 0 && read_allowed(line, into);
}

int answers_read(const char *path, const name_list *names, answer_list *into) {
    text held = {0};
    int is_sound = file_read(path, &held) == FILE_READ;
    text_list lines = text_lines(held.bytes);
    for (size_t at = 0; at < lines.count; at++) {
        text_list line = line_words(lines.items[at]);
        if (line.count > 0 && !read_answer(&line, names, into)) {
            fprintf(stderr,
                    "%s:%zu: neither `used <core repo> <offered> <repo>[@<ref>]:<file> <repo>[@<ref>]:<file> "
                    "[of <contract id>]`, the two serving different things, nor `allow <core repo> <times> <name> "
                    "[in <path start>] because <reason>`\n",
                    path, at + 1);
            is_sound = 0;
        }
        list_release(&line);
    }
    list_release(&lines);
    text_release(&held);
    return is_sound;
}

int answers_name_users(const answer_list *answers, const char *place, const char *offered) {
    for (size_t at = 0; at < answers->used_count; at++) {
        if (strcmp(answers->used[at].place, place) == 0 && strcmp(answers->used[at].offered, offered) == 0) {
            return 1;
        }
    }
    return 0;
}

const allowed_bound *answers_allow(const answer_list *answers, const char *place, const char *name, size_t *from) {
    while (*from < answers->allowed_count) {
        const allowed_bound *bound = &answers->allowed[(*from)++];
        if (strcmp(bound->place, place) == 0 && strcmp(bound->name, name) == 0) {
            return bound;
        }
    }
    return NULL;
}

static int is_covered(const answer_list *answers, const char *place, const char *name, const char *path,
                      size_t shortest) {
    size_t from = 0;
    for (const allowed_bound *bound = answers_allow(answers, place, name, &from); bound != NULL;
         bound = answers_allow(answers, place, name, &from)) {
        if (strlen(bound->path) >= shortest && starts_with(path, bound->path)) {
            return 1;
        }
    }
    return 0;
}

int answers_cover(const answer_list *answers, const char *place, const char *name, const char *path) {
    return is_covered(answers, place, name, path, 0);
}

int answers_cover_part(const answer_list *answers, const char *place, const char *name, const char *path) {
    return is_covered(answers, place, name, path, 1);
}

void answers_release(answer_list *released) {
    for (size_t at = 0; at < released->used_count; at++) {
        free(released->used[at].place);
        free(released->used[at].contract);
        free(released->used[at].offered);
        user_release(&released->used[at].users[0]);
        user_release(&released->used[at].users[1]);
    }
    for (size_t at = 0; at < released->allowed_count; at++) {
        free(released->allowed[at].place);
        free(released->allowed[at].name);
        free(released->allowed[at].path);
        free(released->allowed[at].reason);
    }
    free(released->used);
    free(released->allowed);
    memset(released, 0, sizeof *released);
}
