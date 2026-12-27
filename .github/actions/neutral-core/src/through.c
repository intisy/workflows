#include "through.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "code.h"
#include "git.h"
#include "surface.h"

static const char FORM[] = "neither `given <core repo> <header> <user> <user>` nor `through <core repo> <offered> "
                           "<its .c file> <its function> <user> <user>`, each user a `<repo>[@<ref>]:<file>` and the "
                           "two in other repos that serve different things";

static char *word_of(const text_list *line, size_t at) {
    return text_copy(line->items[at], strlen(line->items[at]));
}

/** Reads the last two words of a line as users in two repos other than `place` that serve different things. */
static int read_two_others(const text_list *line, const name_list *names, const char *place, user_place users[2]) {
    return user_read(line->items[line->count - 2], &users[0]) && user_read(line->items[line->count - 1], &users[1]) &&
           !is_same_name(place, users[0].repo) && !is_same_name(place, users[1].repo) &&
           !users_serve_the_same(names, users);
}

static int read_given(const text_list *line, const name_list *names, through_list *into) {
    if (line->count != 5 || !ends_with(line->items[2], ".h")) {
        return 0;
    }
    into->given = memory_grown(into->given, into->given_count + 1, sizeof *into->given);
    given_header *given = &into->given[into->given_count++];
    *given = (given_header){word_of(line, 1), word_of(line, 2), {{0}, {0}}};
    return read_two_others(line, names, given->place, given->users);
}

static int read_through(const text_list *line, const name_list *names, through_list *into) {
    if (line->count != 7 || !ends_with(line->items[3], ".c")) {
        return 0;
    }
    into->answers = memory_grown(into->answers, into->count + 1, sizeof *into->answers);
    through_answer *answer = &into->answers[into->count++];
    *answer = (through_answer){word_of(line, 1), word_of(line, 2), word_of(line, 3), word_of(line, 4), {{0}, {0}}};
    return read_two_others(line, names, answer->place, answer->users);
}

static int read_line(const text_list *line, const name_list *names, through_list *into) {
    if (strcmp(line->items[0], "given") == 0) {
        return read_given(line, names, into);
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
        user_release(&released->given[at].users[0]);
        user_release(&released->given[at].users[1]);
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
    int is_declared = read_source(repository, header, &held) && code_declares(held.bytes, function);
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

static code_use use_in(const char *source, const through_answer *answer) {
    const char *part = answers_part_of(answer->offered);
    size_t length = part == NULL ? strlen(answer->offered) : (size_t)(part - answer->offered) - 1;
    char *whole = text_copy(answer->offered, length);
    code_use use = code_uses(source, answer->function, whole, part);
    free(whole);
    return use;
}

static int is_true(const through_list *list, const char *repository, const through_answer *answer) {
    text source = {0};
    const char *untrue = NULL;
    int is_source = read_source(repository, answer->file, &source);
    code_use use = is_source ? use_in(source.bytes, answer) : USE_NO_BODY;
    if (!is_source) {
        untrue = "it is no source of the repo";
    } else if (use == USE_NO_BODY) {
        untrue = "it does not hold the body of the function";
    } else if (use == USE_NONE) {
        untrue = "neither the function nor one of the file it comes to names the offer";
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
