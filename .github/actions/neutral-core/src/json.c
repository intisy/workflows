#include "json.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "text.h"

#define DEEPEST 32

static const char *after_blanks(const char *at) {
    return at + strspn(at, " \t\r\n");
}

/** The text at `at`, moved behind it; NULL where none stands there. */
static char *text_taken(const char **at) {
    const char *start = *at + 1;
    const char *end = start;
    if (**at != '"') {
        return NULL;
    }
    while (*end != '"') {
        end += *end == '\\' && end[1] != '\0';
        if ((unsigned char)*end < ' ') {
            return NULL;
        }
        end++;
    }
    *at = end + 1;
    return text_copy(start, (size_t)(end - start));
}

/** Behind the digits at `at`; NULL where none stands there. */
static const char *after_digits(const char *at) {
    size_t digits = at == NULL ? 0 : strspn(at, "0123456789");
    return digits == 0 ? NULL : at + digits;
}

static int is_number(const char *word) {
    const char *whole = word + (*word == '-');
    const char *at = after_digits(whole);
    if (at == NULL || (*whole == '0' && at > whole + 1)) {
        return 0;
    }
    if (*at == '.') {
        at = after_digits(at + 1);
    }
    if (at != NULL && (*at == 'e' || *at == 'E')) {
        at = after_digits(at + 1 + (at[1] == '+' || at[1] == '-'));
    }
    return at != NULL && *at == '\0';
}

static int is_word(const char *word) {
    return strcmp(word, "true") == 0 || strcmp(word, "false") == 0 || strcmp(word, "null") == 0;
}

static int read_bare(const char **at, json_value *into) {
    size_t length = 0;
    while (isalnum((unsigned char)(*at)[length]) || ((*at)[length] != '\0' && strchr("+-.", (*at)[length]) != NULL)) {
        length++;
    }
    into->written = text_copy(*at, length);
    into->kind = is_number(into->written) ? JSON_NUMBER : JSON_WORD;
    *at += length;
    return into->kind == JSON_NUMBER || is_word(into->written);
}

static int read_name(const char **at, const json_value *object, json_value *into) {
    into->name = text_taken(at);
    if (into->name == NULL || strchr(into->name, '\\') != NULL) {
        return 0;
    }
    for (size_t before = 0; before + 1 < object->count; before++) {
        if (strcmp(object->items[before].name, into->name) == 0) {
            return 0;
        }
    }
    *at = after_blanks(*at);
    return *(*at)++ == ':';
}

static int read_value(const char **at, size_t depth, json_value *into);

static int read_items(const char **at, size_t depth, json_value *into) {
    char end = into->kind == JSON_OBJECT ? '}' : ']';
    *at = after_blanks(*at + 1);
    if (**at == end) {
        (*at)++;
        return 1;
    }
    for (;;) {
        into->items = memory_grown(into->items, into->count + 1, sizeof *into->items);
        json_value *item = &into->items[into->count++];
        *item = (json_value){0};
        *at = after_blanks(*at);
        if ((into->kind == JSON_OBJECT && !read_name(at, into, item)) || !read_value(at, depth + 1, item)) {
            return 0;
        }
        if (**at == end) {
            (*at)++;
            return 1;
        }
        if (*(*at)++ != ',') {
            return 0;
        }
    }
}

/** Reads the value at `at` and moves behind it and the blanks after it. */
static int read_value(const char **at, size_t depth, json_value *into) {
    int is_sound = 0;
    *at = after_blanks(*at);
    if (depth > DEEPEST) {
        return 0;
    }
    if (**at == '{' || **at == '[') {
        into->kind = **at == '{' ? JSON_OBJECT : JSON_LIST;
        is_sound = read_items(at, depth, into);
    } else if (**at == '"') {
        into->kind = JSON_TEXT;
        into->written = text_taken(at);
        is_sound = into->written != NULL;
    } else {
        is_sound = read_bare(at, into);
    }
    *at = is_sound ? after_blanks(*at) : *at;
    return is_sound;
}

int json_read(const char *bytes, json_value *into) {
    const char *at = bytes;
    *into = (json_value){0};
    return read_value(&at, 0, into) && *at == '\0';
}

const json_value *json_member(const json_value *object, const char *name, json_kind kind) {
    for (size_t at = 0; object->kind == JSON_OBJECT && at < object->count; at++) {
        if (strcmp(object->items[at].name, name) == 0) {
            return object->items[at].kind == kind ? &object->items[at] : NULL;
        }
    }
    return NULL;
}

void json_release(json_value *released) {
    for (size_t at = 0; at < released->count; at++) {
        json_release(&released->items[at]);
    }
    free(released->items);
    free(released->name);
    free(released->written);
    *released = (json_value){0};
}
