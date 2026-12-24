#include "offers.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static int is_name_character(char character) {
    return isalnum((unsigned char)character) || character == '_';
}

static int is_blank(char character) {
    return isspace((unsigned char)character) != 0;
}

static size_t literal_end(const char *source, size_t at) {
    char quote = source[at++];
    while (source[at] != '\0' && source[at] != quote && source[at] != '\n') {
        at += source[at] == '\\' && source[at + 1] != '\0' ? 2 : 1;
    }
    return source[at] == quote ? at + 1 : at;
}

static size_t comment_end(const char *source, size_t at) {
    if (source[at + 1] == '/') {
        return at + strcspn(source + at, "\n");
    }
    const char *end = strstr(source + at + 2, "*/");
    return end == NULL ? strlen(source) : (size_t)(end - source) + 2;
}

static size_t directive_end(const char *source, size_t at) {
    while (source[at] != '\0' && source[at] != '\n') {
        at += source[at] == '\\' && source[at + 1] != '\0' ? 2 : 1;
    }
    return at;
}

static void blank(char *source, size_t start, size_t end) {
    for (size_t at = start; at < end; at++) {
        if (source[at] != '\n') {
            source[at] = ' ';
        }
    }
}

/** The source with its comments blank, and its literals and preprocessor lines too unless `keeps_literals`. */
static char *code_of(const char *source, int keeps_literals) {
    char *code = text_copy(source, strlen(source));
    int begins_line = 1;
    for (size_t at = 0; source[at] != '\0';) {
        size_t end = at + 1;
        if (source[at] == '/' && (source[at + 1] == '/' || source[at + 1] == '*')) {
            end = comment_end(source, at);
            blank(code, at, end);
        } else if (source[at] == '"' || source[at] == '\'') {
            end = literal_end(source, at);
            blank(code, at, keeps_literals ? at : end);
        } else if (source[at] == '#' && begins_line && !keeps_literals) {
            end = directive_end(source, at);
            blank(code, at, end);
        }
        begins_line = source[at] == '\n' || (begins_line && is_blank(source[at]));
        at = end;
    }
    return code;
}

static size_t after_blanks(const char *code, size_t at) {
    while (is_blank(code[at])) {
        at++;
    }
    return at;
}

static size_t after_parentheses(const char *code, size_t at) {
    size_t depth = 0;
    do {
        depth += code[at] == '(';
        depth -= code[at] == ')';
        at++;
    } while (depth > 0 && code[at] != '\0');
    return at;
}

static void append_once(text_list *into, const char *found, size_t length) {
    char *item = text_copy(found, length);
    if (!list_holds(into, item)) {
        list_append(into, item, length);
    }
    free(item);
}

/** Takes the name of `(*name)(` where one stands at an opening parenthesis. */
static void take_pointer(const char *code, size_t at, text_list *into) {
    size_t start = after_blanks(code, at + 1);
    if (code[at] != '(' || code[start] != '*') {
        return;
    }
    start = after_blanks(code, start + 1);
    size_t end = start;
    while (is_name_character(code[end])) {
        end++;
    }
    size_t closed = after_blanks(code, end);
    if (end > start && code[closed] == ')' && code[after_blanks(code, closed + 1)] == '(') {
        append_once(into, code + start, end - start);
    }
}

static int is_control_word(const char *found, size_t length) {
    static const char *const WORDS[] = {"if", "for", "while", "switch"};
    for (size_t at = 0; at < sizeof WORDS / sizeof WORDS[0]; at++) {
        if (length == strlen(WORDS[at]) && strncmp(found, WORDS[at], length) == 0) {
            return 1;
        }
    }
    return 0;
}

/** Whether `name(...)` followed by a semicolon or a body stands there, the name reaching from `start` to `end`. */
static int is_function(const char *code, size_t start, size_t end) {
    size_t opened = after_blanks(code, end);
    if (code[opened] != '(' || is_control_word(code + start, end - start)) {
        return 0;
    }
    char following = code[after_blanks(code, after_parentheses(code, opened))];
    return following == ';' || following == '{';
}

void offers_of_header(const char *source, text_list *into) {
    char *code = code_of(source, 0);
    for (size_t at = 0; code[at] != '\0';) {
        size_t start = at;
        while (is_name_character(code[at])) {
            at++;
        }
        if (at == start) {
            take_pointer(code, at++, into);
            continue;
        }
        if (is_function(code, start, at)) {
            append_once(into, code + start, at - start);
            at = after_parentheses(code, after_blanks(code, at));
        }
    }
    free(code);
}

static int is_member_name(const char *literal, size_t length) {
    for (size_t at = 0; at < length; at++) {
        if (!isalpha((unsigned char)literal[at])) {
            return 0;
        }
    }
    return length > 0 && islower((unsigned char)literal[0]);
}

void offers_of_reader(const char *source, text_list *into) {
    char *code = code_of(source, 1);
    for (size_t at = 0; code[at] != '\0';) {
        size_t end = code[at] == '"' || code[at] == '\'' ? literal_end(code, at) : at + 1;
        if (code[at] == '"' && end > at + 2 && is_member_name(code + at + 1, end - at - 2)) {
            append_once(into, code + at + 1, end - at - 2);
        }
        at = end;
    }
    free(code);
}
