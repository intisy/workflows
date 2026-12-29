#ifndef NEUTRAL_CODE_H
#define NEUTRAL_CODE_H

#include <stddef.h>

#include "text.h"

/**
 * @file How C code is read here: by its words, parentheses and braces, with no preprocessor and no types. Lines a
 * backslash continues are joined first, so a place in the code is none in the source. Compilers differ on one with blanks
 * behind it: what is offered is read without that, and a use or a declaration somebody relies on has to stand either way.
 */

/** The source with its comments blank, and its literals and preprocessor lines too unless `keeps_literals`. */
char *code_of(const char *source, int keeps_literals);

void code_blank(char *source, size_t start, size_t end);

/** Whether the word stands there, being no part of a longer one. */
int code_is_word_at(const char *code, size_t at, const char *word);

/** Whether `name(...)` followed by a semicolon or a body stands there, the name reaching from `start` to `end`. */
int code_is_function(const char *code, size_t start, size_t end);

/* Each answers the place behind what stands at `at`. */

size_t code_after_blanks(const char *code, size_t at);
size_t code_after_parentheses(const char *code, size_t at);
size_t code_name_end(const char *code, size_t at);
size_t code_literal_end(const char *source, size_t at);

/** Where the body ends that opens at `opened`, or 0 where it never does. */
size_t code_body_end(const char *code, size_t opened);

/** Where a function ends whose parameters end at `at`, its body included. */
size_t code_function_end(const char *code, size_t at);

typedef enum { USE_NO_BODY, USE_NONE, USE_FOUND } code_use;

/**
 * Whether the function a C file holds, or another of the file it comes to, names both `whole` and `part`, NULL for none,
 * in any spelling of capitals and underscores. What stands beside those functions does not count, nor what is in a
 * comment, a literal or a half of a condition that is `0`.
 *
 * The name of a function is no use of it, nor a prototype inside of a body, nor what only `sizeof` and its like read, nor a variable the function declares under
 * that name.
 *
 * @implNote It comes to a function by the name alone, also where that is handed on, but not by a member of that name.
 */
code_use code_uses(const char *source, const char *function, const char *whole, const char *part);

/**
 * The same for a string literal that is exactly the text and, alone, an argument of a call. No parentheses around it may
 * belong to a macro the file defines or to `sizeof` and its like, since those may join it, drop it or never run the call.
 */
code_use code_uses_text(const char *source, const char *function, const char *wanted);

/** The names of the functions a file holds the bodies of, but those only the file itself can call. */
text_list code_functions(const char *source);

/*
 * What a file of somebody else names, in C or a language with its comments. What is in a comment or in a half of a condition
 * that is `0` counts nowhere.
 */

/** Whether the code has the name as a word, or a literal that is nothing but it, in any spelling of capitals and underscores. */
int code_names(const char *source, const char *name);

/** Whether a literal is exactly that text. */
int code_holds_text(const char *source, const char *wanted);

int code_includes(const char *source, const char *header);

/** Whether the bytes hold the name at all, in any spelling; cheap, and true for whatever `code_uses` could find. */
int code_may_use(const char *source, const char *name);

/** Whether a header declares the function for others: with no body, not static, and where it can be compiled. */
int code_declares(const char *source, const char *function);

/** All functions a header declares so. */
text_list code_declared(const char *source);

#endif
