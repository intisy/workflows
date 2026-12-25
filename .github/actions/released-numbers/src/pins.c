#include "pins.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *past_blanks(const char *at) {
    return at + strspn(at, " \t\r\n");
}

/** Past the string that begins at `at`, its quotes included; NULL when it does not end. */
static const char *past_string(const char *at) {
    for (at++; *at != '"'; at++) {
        at += *at == '\\';
        if (*at == '\0') {
            return NULL;
        }
    }
    return at + 1;
}

/** Past any value: a string, an object or a list with all it holds, or a word; NULL when it does not end. */
static const char *past_value(const char *at) {
    size_t depth = 0;
    do {
        at = past_blanks(at);
        if (*at == '\0') {
            return NULL;
        }
        if (*at == '"') {
            at = past_string(at);
            if (at == NULL) {
                return NULL;
            }
        } else if (*at == '{' || *at == '[') {
            depth++;
            at++;
        } else if (*at == '}' || *at == ']') {
            depth--;
            at++;
        } else {
            size_t length = strcspn(at, "\"{}[] \t\r\n,");
            at += length == 0 ? 1 : length;
        }
    } while (depth > 0);
    return at;
}

/** The value of a member of the object that begins at `object`, its closing brace for none, NULL for a broken one. */
static const char *member_of(const char *object, const char *name) {
    const char *at = past_blanks(object);
    size_t length = strlen(name);
    at = *at == '{' ? past_blanks(at + 1) : NULL;
    while (at != NULL && *at == '"') {
        const char *key = at + 1;
        const char *value = past_string(at);
        value = value == NULL ? NULL : past_blanks(value);
        if (value == NULL || *value != ':') {
            return NULL;
        }
        value = past_blanks(value + 1);
        if (strncmp(key, name, length) == 0 && key[length] == '"') {
            return value;
        }
        at = past_value(value);
        at = at == NULL ? NULL : past_blanks(at);
        at = at != NULL && *at == ',' ? past_blanks(at + 1) : at;
    }
    return at != NULL && *at == '}' ? at : NULL;
}

/** The text of a string member without escapes, which the caller frees; NULL for any other. */
static char *member_text(const char *object, const char *name) {
    const char *value = member_of(object, name);
    const char *end = value != NULL && *value == '"' ? past_string(value) : NULL;
    size_t length = end == NULL ? 0 : (size_t)(end - value) - 2;
    return end == NULL || memchr(value + 1, '\\', length) != NULL ? NULL : text_copy(value + 1, length);
}

/** What a member holds, as it is written but for blanks, "" for none; the caller frees it. */
static char *member_written(const char *object, const char *name) {
    const char *value = member_of(object, name);
    const char *end = value == NULL || *value == '}' ? NULL : past_value(value);
    text written = {0};
    text_append(&written, "", 0);
    while (end != NULL && value < end) {
        size_t length = strcspn(value, " \t\r\n");
        length = length > (size_t)(end - value) ? (size_t)(end - value) : length;
        text_append(&written, value, length);
        value += length;
        value = value < end ? past_blanks(value) : value;
    }
    return written.bytes;
}

static int take_pin(const char *dependency, pin_list *into) {
    char *place = member_text(dependency, "path");
    char *id = member_text(dependency, "id");
    char *commit = member_text(dependency, "commit");
    int is_taken = place != NULL && id != NULL && commit != NULL;
    if (is_taken) {
        char *nested = member_written(dependency, "nested");
        char *checkout = text_joined(id, " at ", commit);
        char *pinned = text_joined(checkout, " with ", nested);
        list_append(&into->places, place, strlen(place));
        list_append(&into->pinned, pinned, strlen(pinned));
        free(pinned);
        free(checkout);
        free(nested);
    }
    free(place);
    free(id);
    free(commit);
    return is_taken;
}

int pins_read(const char *bytes, pin_list *into) {
    const char *at = member_of(bytes, "dependencies");
    if (at != NULL && *at == '}') {
        return 1;
    }
    at = at != NULL && *at == '[' ? past_blanks(at + 1) : NULL;
    while (at != NULL && *at == '{' && take_pin(at, into)) {
        at = past_value(at);
        at = at == NULL ? NULL : past_blanks(at);
        at = at != NULL && *at == ',' ? past_blanks(at + 1) : at;
    }
    if (at == NULL || *at != ']') {
        fprintf(stderr, "released-numbers: the dependencies of %s cannot be read, each needs an id, a commit and, for "
                        "this check, a path\n", PINS_FILE);
        return 0;
    }
    return 1;
}

const char *pins_at(const pin_list *pins, const char *place) {
    for (size_t at = 0; at < pins->places.count; at++) {
        if (strcmp(pins->places.items[at], place) == 0) {
            return pins->pinned.items[at];
        }
    }
    return NULL;
}

void pins_release(pin_list *released) {
    list_release(&released->places);
    list_release(&released->pinned);
}
