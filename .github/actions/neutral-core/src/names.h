#ifndef NEUTRAL_CORE_NAMES_H
#define NEUTRAL_CORE_NAMES_H

#include "text.h"

/**
 * One name of the list. As `letters` it is found inside any longer word and in any case; as `words` its parts are
 * whole words, whether they stand in prose or in an identifier (`GPT-4`, `toGptModel`, `gpt_model`).
 */
typedef struct {
    size_t highest_layer;
    int is_words;
    char *shown;
    text_list parts;
    text_list excuses;
} name;

typedef struct {
    int version;
    name *items;
    size_t count;
} name_list;

typedef struct {
    size_t line;
    const char *shown;
} name_hit;

typedef struct {
    name_hit *items;
    size_t count;
    size_t capacity;
} hit_list;

/** Reads the list, its layers named as in `layers`; prints what is wrong with it and answers 0 otherwise. */
int names_read(const char *path, const text_list *layers, name_list *into);
void names_release(name_list *released);

/**
 * Every place the bytes hold a name that a repo of `layer` may not hold, a name given an excuse left out where one of
 * its excuses stands within two lines.
 *
 * @implNote NUL bytes are dropped first, so a text of two bytes a letter is read as well. In a binary file only
 * `letters` are looked for, since three random letters make a word.
 */
void names_find(const name_list *names, size_t layer, const char *bytes, size_t length, hit_list *into);

void hits_release(hit_list *released);

#endif
