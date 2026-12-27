#include "through.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "git.h"
#include "offers.h"
#include "surface.h"

static const char FORM[] = "neither `given <core repo> <header>` nor `through <core repo> <offered> <its file> "
                           "<its function> <repo>[@<ref>]:<file> <repo>[@<ref>]:<file>`, the two in other repos and "
                           "serving different things";

static char *word_of(const text_list *line, size_t at) {
    return text_copy(line->items[at], strlen(line->items[at]));
}

static int read_given(const text_list *line, through_list *into) {
    if (line->count != 3 || !ends_with(line->items[2], ".h")) {
        return 0;
    }
    into->given = memory_grown(into->given, into->given_count + 1, sizeof *into->given);
    into->given[into->given_count++] = (given_header){word_of(line, 1), word_of(line, 2)};
    return 1;
}

static int is_another_repo(const through_answer *answer, const user_place *user) {
    return strcmp(answer->place, user->repo) != 0;
}

static int read_through(const text_list *line, const name_list *names, through_list *into) {
    if (line->count != 7) {
        return 0;
    }
    into->answers = memory_grown(into->answers, into->count + 1, sizeof *into->answers);
    through_answer *answer = &into->answers[into->count++];
    *answer = (through_answer){word_of(line, 1), word_of(line, 2), word_of(line, 3), word_of(line, 4), {{0}, {0}}};
    return user_read(line->items[5], &answer->users[0]) && user_read(line->items[6], &answer->users[1]) &&
           is_another_repo(answer, &answer->users[0]) && is_another_repo(answer, &answer->users[1]) &&
           !users_serve_the_same(names, answer->users);
}

static int read_line(const text_list *line, const name_list *names, through_list *into) {
    if (strcmp(line->items[0], "given") == 0) {
        return read_given(line, into);
    }
    return strcmp(line->items[0], "through") == 0 && read_through(line, names, into);
}

int through_read(const char *path, const name_list *names, through_list *into) {
    text held = {0};
    int is_sound = file_read(path, &held) == FILE_READ;
    text_list lines = text_lines(held.bytes);
    for (size_t at = 0; at < lines.count; at++) {
        text_list line = line_words(lines.items[at]);
        if (line.count > 0 && !read_line(&line, names, into)) {
            fprintf(stderr, "%s:%zu: %s\n", path, at + 1, FORM);
            is_sound = 0;
        }
        list_release(&line);
    }
    list_release(&lines);
    text_release(&held);
    return is_sound;
}

void through_release(through_list *released) {
    for (size_t at = 0; at < released->given_count; at++) {
        free(released->given[at].place);
        free(released->given[at].header);
    }
    for (size_t at = 0; at < released->count; at++) {
        free(released->answers[at].place);
        free(released->answers[at].offered);
        free(released->answers[at].file);
        free(released->answers[at].function);
        user_release(&released->answers[at].users[0]);
        user_release(&released->answers[at].users[1]);
    }
    free(released->given);
    free(released->answers);
    memset(released, 0, sizeof *released);
}

static int read_source(const char *repository, const char *path, text *into) {
    text_list all = {0};
    int is_own = git_items(repository, "ls-files -z --cached --others --exclude-standard", &all) &&
                 list_holds(&all, path) && !surface_is_made_up(path);
    char *full = text_joined(repository, "/", path);
    int is_read = is_own && file_read(full, into) == FILE_READ;
    free(full);
    list_release(&all);
    return is_read;
}

static int declares(const char *repository, const char *header, const char *function) {
    text held = {0};
    offer_set offered = {0};
    int is_declared = 0;
    if (read_source(repository, header, &held)) {
        offers_of_header(held.bytes, header, &offered);
    }
    for (size_t at = 0; at < offered.count; at++) {
        const offer *found = &offered.items[at];
        is_declared = is_declared || (found->kind == OFFER_FUNCTION && strcmp(found->key, function) == 0);
    }
    offers_release(&offered);
    text_release(&held);
    return is_declared;
}

static int is_given(const through_list *list, const char *repository, const through_answer *answer) {
    int is_declared = 0;
    for (size_t at = 0; at < list->given_count && !is_declared; at++) {
        const given_header *given = &list->given[at];
        is_declared = strcmp(given->place, answer->place) == 0 && declares(repository, given->header, answer->function);
    }
    return is_declared;
}

static int names_offer(const char *source, const char *offered) {
    const char *part = answers_part_of(offered);
    size_t whole_length = part == NULL ? strlen(offered) : (size_t)(part - offered) - 1;
    char *whole = text_copy(offered, whole_length);
    int is_named = code_names(source, whole) && (part == NULL || code_names(source, part));
    free(whole);
    return is_named;
}

static int is_true(const through_list *list, const char *repository, const through_answer *answer) {
    text source = {0};
    const char *untrue = NULL;
    if (!read_source(repository, answer->file, &source)) {
        untrue = "it is no source of the repo";
    } else if (!code_defines(source.bytes, answer->function)) {
        untrue = "it does not hold the body of the function";
    } else if (!names_offer(source.bytes, answer->offered)) {
        untrue = "its code does not name the offer";
    } else if (!is_given(list, repository, answer)) {
        untrue = "no header through.txt says is given declares the function";
    }
    if (untrue != NULL) {
        fprintf(stderr, "%s: through.txt says it uses '%s' for '%s', but %s\n", answer->file, answer->offered,
                answer->function, untrue);
    }
    text_release(&source);
    return untrue == NULL;
}

through_outcome through_judge(const through_list *list, const char *repository, const char *place, const char *offered) {
    through_outcome outcome = THROUGH_UNTOLD;
    for (size_t at = 0; at < list->count && outcome != THROUGH_PROVEN; at++) {
        const through_answer *answer = &list->answers[at];
        if (strcmp(answer->place, place) == 0 && strcmp(answer->offered, offered) == 0) {
            outcome = is_true(list, repository, answer) ? THROUGH_PROVEN : THROUGH_UNTRUE;
        }
    }
    return outcome;
}
