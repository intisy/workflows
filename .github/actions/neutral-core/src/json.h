#ifndef NEUTRAL_CORE_JSON_H
#define NEUTRAL_CORE_JSON_H

#include <stddef.h>

typedef enum { JSON_WORD, JSON_NUMBER, JSON_TEXT, JSON_LIST, JSON_OBJECT } json_kind;

typedef struct json_value {
    json_kind kind;
    /** What it is called in its object; NULL outside of one. */
    char *name;
    /** A number, a word or a text as it is written, its escapes kept; NULL for a list or an object. */
    char *written;
    struct json_value *items;
    size_t count;
} json_value;

/**
 * Reads a whole JSON text; 0 for anything two readers could take for two things: what is no JSON, a member that stands
 * twice in its object, or the name of one with an escape. The caller releases `into` either way.
 */
int json_read(const char *bytes, json_value *into);

/** The member of an object, where it is of that kind; else NULL. */
const json_value *json_member(const json_value *object, const char *name, json_kind kind);

void json_release(json_value *released);

#endif
