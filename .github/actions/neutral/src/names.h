#ifndef NEUTRAL_NAMES_H
#define NEUTRAL_NAMES_H

#include "text.h"

/**
 * One name of the list. As `letters` it is found inside any longer word, in any case and with `_` or `-` between its
 * letters, a `-` of its own standing for any joint or none. As `words` its parts are whole words, whether they stand in prose or in
 * an identifier (`ZED-4`, `toZedModel`, `zed_model`), the last one with any ending where the list ends it with `*`.
 */
typedef struct {
    size_t highest_layer;
    int is_words;
    /** Whether it is the name of a layer, which its own repos share without serving one vendor. */
    int is_layer;
    char *shown;
    text_list parts;
    text_list excuses;
    /** The first name of the `same` line it stands in, itself where no line holds it. */
    size_t meaning;
    int is_joined;
    /** Whether a `same` line begins with it, which declares an application. */
    int is_application;
} name;

typedef struct {
    name *items;
    size_t count;
} name_list;

typedef struct {
    size_t line;
    /** The place of the name in its list. */
    size_t name;
} name_hit;

typedef struct {
    name_hit *items;
    size_t count;
    size_t capacity;
} hit_list;

/** Reads the list, its layers named as in `layers`; prints what is wrong with it and answers 0 otherwise. */
int names_read(const char *path, const text_list *layers, name_list *into);
/**
 * The place of the name `written` tells, a `-` in it standing for each blank of the name; `names->count` for none and for
 * the name of a layer, which tells no application.
 */
size_t names_place(const name_list *names, const char *written);

/** The same for a name that a `same` line begins with, which is what declares an application. */
size_t names_application(const name_list *names, const char *written);

/** All of those, for a message; the caller frees it. */
char *names_applications(const name_list *names);

void names_release(name_list *released);

/** In place of a layer: every name but those of the layers themselves. */
#define VENDORS_ALONE ((size_t)-1)

/**
 * Every place the bytes hold a name that a repo of `layer` may not hold, but those where the word right beside it is
 * one of the name's excuses.
 *
 * @implNote NUL bytes are dropped first, so a text of two bytes a letter is read as well. Where any three letters make
 * a word by chance, in a binary file, a lock file or a hash, only `letters` are looked for.
 */
void names_find(const name_list *names, size_t layer, const char *path, const char *bytes, size_t length,
                hit_list *into);

void hits_release(hit_list *released);

#endif
