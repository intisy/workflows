#include "releases.h"

#include <stdlib.h>
#include <string.h>

#include "code.h"

#define PREFIX "release_"

/** A parameter or an answer: `const type **name`. */
typedef struct {
    char *type;
    size_t stars;
    int is_const;
} pointed;

static size_t after_word(const char *code, size_t at, const char *word, int *is_there) {
    *is_there = code_is_word_at(code, at, word);
    return *is_there ? code_after_blanks(code, at + strlen(word)) : at;
}

/** What stands from `at` to `end`; its type is empty where that is more than one word and its stars before a name. */
static pointed pointed_at(const char *code, size_t at, size_t end) {
    pointed read = {0};
    int is_const_behind = 0;
    int is_struct = 0;
    at = after_word(code, code_after_blanks(code, at), "const", &read.is_const);
    at = after_word(code, at, "struct", &is_struct);
    size_t type_end = code_name_end(code, at);
    size_t next = after_word(code, code_after_blanks(code, type_end), "const", &is_const_behind);
    for (; next < end && code[next] == '*'; next = code_after_blanks(code, next + 1)) {
        read.stars++;
    }
    next = code_after_blanks(code, code_name_end(code, next));
    read.is_const |= is_const_behind;
    read.type = text_copy(code + at, next == end ? type_end - at : 0);
    return read;
}

/** Appends `type*` for a pointer the operation may write through and `type**` for one it answers or writes. */
static void append_handed(text *into, const pointed *given, int is_answer) {
    if (given->is_const || given->type[0] == '\0' || given->stars == 0) {
        return;
    }
    char *word = text_joined(given->type, given->stars > 1 || is_answer ? "**" : "*", " ");
    text_append(into, word, strlen(word));
    free(word);
}

static size_t parameter_end(const char *code, size_t at) {
    while (code[at] != ',' && code[at] != ')' && code[at] != '\0') {
        at = code[at] == '(' ? code_after_parentheses(code, at) : at + 1;
    }
    return at;
}

static size_t answer_start(const char *code, size_t start, size_t at) {
    while (at > start && strchr(";{}", code[at - 1]) == NULL) {
        at--;
    }
    return at;
}

static int is_release_name(const char *name) {
    return starts_with(name, PREFIX) && name[strlen(PREFIX)] != '\0';
}

void release_read(const char *code, size_t start, size_t opened, size_t end, const char *name, offer *into) {
    text handed = {0};
    pointed answer = pointed_at(code, answer_start(code, start, opened), opened);
    int may_free = is_release_name(name) && strcmp(answer.type, "void") == 0 && answer.stars == 0;
    size_t count = 0;
    append_handed(&handed, &answer, 1);
    free(answer.type);
    into->frees = NULL;
    size_t at = code_after_blanks(code, code_after_parentheses(code, opened));
    for (at++; at < end; count++) {
        size_t stop = parameter_end(code, at);
        pointed given = pointed_at(code, at, stop);
        int is_context = strcmp(given.type, "void") == 0 && given.stars == 1;
        int is_freed = !given.is_const && given.stars == 1;
        append_handed(&handed, &given, 0);
        may_free = may_free && count < 2 && (count == 0 ? is_context : is_freed);
        if (count == 1) {
            into->frees = text_copy(given.type, strlen(given.type));
        }
        free(given.type);
        at = stop + 1;
    }
    if (!may_free) {
        free(into->frees);
        into->frees = NULL;
    }
    into->hands_out = text_copy(handed.bytes == NULL ? "" : handed.bytes, handed.length);
    text_release(&handed);
}

char *release_told(const char *release, const text_list *parameter) {
    char *shape = words_joined(parameter, 4, 7, ":");
    char *kind = text_joined(parameter->items[2], ":", shape);
    char *told = text_joined(release, ":", kind);
    free(kind);
    free(shape);
    return told;
}

char *release_described(const char *name, const text_list *parameters, size_t count) {
    int is_release = is_release_name(name) && count == 2 && strcmp(parameters[0].items[2], "context") == 0;
    return is_release ? release_told(name, &parameters[1]) : NULL;
}

void release_types(const char *code, offer_set *into) {
    for (size_t at = 0; code[at] != '\0'; at++) {
        int is_there = 0;
        size_t tag = after_word(code, at, "struct", &is_there);
        if (!is_there) {
            continue;
        }
        size_t tag_end = code_name_end(code, tag);
        size_t next = code_after_blanks(code, tag_end);
        size_t end = code[next] == '{' ? code_body_end(code, next) : 0;
        size_t alias = end == 0 ? next : code_after_blanks(code, end);
        size_t alias_end = code_name_end(code, alias);
        int is_typedef = at >= 8 && strncmp(code + at - 8, "typedef ", 8) == 0;
        if (is_typedef && alias_end > alias && code[code_after_blanks(code, alias_end)] == ';') {
            list_append(&into->types, code + alias, alias_end - alias);
            if (end != 0) {
                list_append(&into->filled, code + alias, alias_end - alias);
            }
        }
    }
}

static int is_handed_out(const char *hands_out, const char *type, const char *stars) {
    char *word = text_joined(type, stars, " ");
    size_t length = strlen(word);
    int is_found = 0;
    for (const char *at = hands_out; *at != '\0' && !is_found; at += strcspn(at, " ") + 1) {
        is_found = strncmp(at, word, length) == 0;
    }
    free(word);
    return is_found;
}

static int is_only_one(const offer *release, const offer_set *all) {
    for (size_t at = 0; at < all->count; at++) {
        const offer *other = &all->items[at];
        if (strcmp(other->parent, release->parent) == 0 && strcmp(other->key, release->key) != 0 &&
            strcmp(other->frees, release->frees) == 0) {
            return 0;
        }
    }
    return 1;
}

int release_belongs_to(const offer *release, const offer *operation, const offer_set *all) {
    if (release->frees[0] == '\0' || strcmp(release->parent, operation->parent) != 0 ||
        release->is_described != operation->is_described) {
        return 0;
    }
    if (release->is_described) {
        return is_handed_out(operation->hands_out, release->frees, "");
    }
    return list_holds(&all->types, release->frees) && is_only_one(release, all) &&
           (is_handed_out(operation->hands_out, release->frees, "**") ||
            (list_holds(&all->filled, release->frees) && is_handed_out(operation->hands_out, release->frees, "*")));
}
