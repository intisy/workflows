#include "code.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "text.h"

static int is_name_character(char character) {
    return isalnum((unsigned char)character) || character == '_';
}

static int is_blank(char character) {
    return isspace((unsigned char)character) != 0;
}

/** What a line that begins, turns or ends a condition leaves in the code, each a blank to everyone else. */
enum { MARK_IF = '\v', MARK_ELSE = '\f', MARK_ENDIF = '\r' };

size_t code_literal_end(const char *source, size_t at) {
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

void code_blank(char *source, size_t start, size_t end) {
    for (size_t at = start; at < end; at++) {
        if (source[at] != '\n') {
            source[at] = ' ';
        }
    }
}

static char condition_mark(const char *directive) {
    const char *word = directive + 1;
    while (*word == ' ' || *word == '\t') {
        word++;
    }
    if (starts_with(word, "if")) {
        return MARK_IF;
    }
    if (starts_with(word, "el")) {
        return MARK_ELSE;
    }
    return starts_with(word, "endif") ? MARK_ENDIF : ' ';
}

static char *without_marks(const char *source) {
    char *code = text_copy(source, strlen(source));
    for (char *at = code; *at != '\0'; at++) {
        *at = *at == MARK_IF || *at == MARK_ELSE || *at == MARK_ENDIF ? ' ' : *at;
    }
    return code;
}

static char *code_with(const char *source, int keeps_literals, int keeps_directives) {
    char *code = without_marks(source);
    int begins_line = 1;
    for (size_t at = 0; source[at] != '\0';) {
        size_t end = at + 1;
        if (source[at] == '/' && (source[at + 1] == '/' || source[at + 1] == '*')) {
            end = comment_end(source, at);
            code_blank(code, at, end);
        } else if (source[at] == '"' || source[at] == '\'') {
            end = code_literal_end(source, at);
            code_blank(code, at, keeps_literals ? at : end);
        } else if (source[at] == '#' && begins_line && !keeps_directives) {
            end = directive_end(source, at);
            code_blank(code, at, end);
            code[at] = condition_mark(source + at);
        }
        begins_line = source[at] == '\n' || (begins_line && is_blank(source[at]));
        at = end;
    }
    return code;
}

char *code_of(const char *source, int keeps_literals) {
    return code_with(source, keeps_literals, keeps_literals);
}

size_t code_after_blanks(const char *code, size_t at) {
    while (is_blank(code[at])) {
        at++;
    }
    return at;
}

size_t code_after_parentheses(const char *code, size_t at) {
    size_t depth = 0;
    do {
        depth += code[at] == '(';
        depth -= code[at] == ')';
        at++;
    } while (depth > 0 && code[at] != '\0');
    return at;
}

size_t code_name_end(const char *code, size_t at) {
    while (is_name_character(code[at])) {
        at++;
    }
    return at;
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

int code_is_function(const char *code, size_t start, size_t end) {
    size_t opened = code_after_blanks(code, end);
    if (code[opened] != '(' || is_control_word(code + start, end - start)) {
        return 0;
    }
    char following = code[code_after_blanks(code, code_after_parentheses(code, opened))];
    return following == ';' || following == '{';
}

/** Where the condition ends in whose first half `at` stands, its other halves passed over. */
static size_t condition_end(const char *code, size_t at) {
    size_t depth = 1;
    while (depth > 0 && code[at] != '\0') {
        depth += code[at] == MARK_IF;
        depth -= code[at] == MARK_ENDIF;
        at++;
    }
    return at;
}

static size_t larger(size_t first, size_t second) {
    return first > second ? first : second;
}

/**
 * @implNote Each half of a condition starts with the braces open before it, so a body two halves open closes once.
 * After the condition the most that a half left open counts, since a later condition may close what one half opened.
 */
size_t code_body_end(const char *code, size_t opened) {
    size_t before_condition[32];
    size_t deepest_half[32];
    size_t conditions = 0;
    size_t depth = 0;
    size_t at = opened;
    do {
        char held = code[at++];
        if (held == MARK_IF && conditions < sizeof before_condition / sizeof before_condition[0]) {
            deepest_half[conditions] = 0;
            before_condition[conditions++] = depth;
        } else if (held == MARK_ELSE && conditions > 0) {
            deepest_half[conditions - 1] = larger(deepest_half[conditions - 1], depth);
            depth = before_condition[conditions - 1];
        } else if (held == MARK_ELSE) {
            at = condition_end(code, at);
        } else if (held == MARK_ENDIF && conditions > 0) {
            depth = larger(deepest_half[--conditions], depth);
        }
        depth += held == '{';
        depth -= held == '}';
    } while (depth > 0 && code[at] != '\0');
    return depth > 0 ? 0 : at;
}

int code_is_word_at(const char *code, size_t at, const char *word) {
    size_t length = strlen(word);
    return strncmp(code + at, word, length) == 0 && !is_name_character(code[at + length]) &&
           (at == 0 || !is_name_character(code[at - 1]));
}

size_t code_function_end(const char *code, size_t at) {
    size_t opened = code_after_blanks(code, at);
    size_t end = code[opened] == '{' ? code_body_end(code, opened) : 0;
    return end == 0 ? at : end;
}

/** What a directive that begins or turns a condition decides: 0 or 1 where it is that number, else -1. */
static int condition_value(const char *directive) {
    const char *word = directive + 1 + strspn(directive + 1, " \t");
    size_t length = strspn(word, "abcdefghijklmnopqrstuvwxyz");
    int is_asking = (length == 2 && starts_with(word, "if")) || (length == 4 && starts_with(word, "elif"));
    const char *value = word + length + strspn(word + length, " \t(");
    size_t rest = strspn(value + (*value != '\0'), " \t)");
    char following = *value == '\0' ? '\0' : value[1 + rest];
    int is_alone = following == '\0' || following == '\r' || following == '\n' || following == '/';
    return is_asking && is_alone && (*value == '0' || *value == '1') ? *value - '0' : -1;
}

/** Blanks in `alive` each half never compiled of the condition at `at`, and answers where the condition ends. */
static size_t blank_dead_halves(char *alive, const char *source, const char *code, size_t at) {
    int is_taken = 0;
    for (;;) {
        int value = condition_value(source + at);
        size_t start = directive_end(source, at);
        size_t end = start;
        while (code[end] != '\0' && code[end] != MARK_ELSE && code[end] != MARK_ENDIF) {
            end = code[end] == MARK_IF ? blank_dead_halves(alive, source, code, end) : end + 1;
        }
        if (is_taken || value == 0) {
            code_blank(alive, start, end);
        }
        is_taken = is_taken || value == 1;
        if (code[end] != MARK_ELSE) {
            return end + (code[end] == MARK_ENDIF);
        }
        at = end;
    }
}

/** The source of what is compiled for some system at least, as far as the text tells, the rest of it blank. */
static char *living_source(const char *source) {
    char *alive = text_copy(source, strlen(source));
    char *whole = code_of(source, 0);
    for (size_t at = 0; whole[at] != '\0';) {
        at = whole[at] == MARK_IF ? blank_dead_halves(alive, source, whole, at) : at + 1;
    }
    free(whole);
    return alive;
}

static char *living_code(const char *source) {
    char *alive = living_source(source);
    char *code = code_of(alive, 0);
    free(alive);
    return code;
}

/** The text in small letters and without its underscores, as every language spells a name alike. */
static char *plain_text(const char *bytes, size_t length) {
    char *plain = text_copy(bytes, length);
    size_t end = 0;
    for (size_t at = 0; at < length; at++) {
        plain[end] = (char)tolower((unsigned char)bytes[at]);
        end += bytes[at] != '_';
    }
    plain[end] = '\0';
    return plain;
}

static int holds_name(const char *plain, const char *name) {
    char *wanted = plain_text(name, strlen(name));
    int is_held = 0;
    for (const char *at = strstr(plain, wanted); at != NULL && !is_held; at = strstr(at + 1, wanted)) {
        is_held = code_is_word_at(plain, (size_t)(at - plain), wanted);
    }
    free(wanted);
    return is_held;
}

/** A function with its body, from its name to its last brace. */
typedef struct {
    size_t start;
    size_t end;
    int is_reached;
    int is_read;
} function_body;

typedef struct {
    function_body *items;
    size_t count;
} body_list;

/** Where the function ends whose name reaches from `start` to `end`, 0 for one without a body. */
static size_t end_with_body(const char *code, size_t end) {
    size_t closed = code_after_parentheses(code, code_after_blanks(code, end));
    size_t after = code_function_end(code, closed);
    return after > closed ? after : 0;
}

static body_list bodies_of(const char *code, const char *function) {
    body_list bodies = {0};
    for (size_t at = 0; code[at] != '\0';) {
        size_t end = code_name_end(code, at);
        size_t after = end > at && code_is_function(code, at, end) ? end_with_body(code, end) : 0;
        if (after > 0) {
            bodies.items = memory_grown(bodies.items, bodies.count + 1, sizeof *bodies.items);
            bodies.items[bodies.count++] = (function_body){at, after, code_is_word_at(code, at, function), 0};
        }
        at = after > 0 ? after : end > at ? end : at + 1;
    }
    return bodies;
}

/** Whether what stands at `at` is a member of something, which is no function of the file. */
static int is_member(const char *code, size_t at) {
    while (at > 0 && is_blank(code[at - 1])) {
        at--;
    }
    return at > 0 && (code[at - 1] == '.' || (at > 1 && code[at - 1] == '>' && code[at - 2] == '-'));
}

static void reach_word(body_list *bodies, const char *code, size_t start, size_t end) {
    for (size_t other = 0; other < bodies->count; other++) {
        function_body *body = &bodies->items[other];
        size_t length = code_name_end(code, body->start) - body->start;
        body->is_reached = body->is_reached || (length == end - start && !is_member(code, start) &&
                                                strncmp(code + body->start, code + start, length) == 0);
    }
}

static void reach_from(body_list *bodies, const char *code, function_body *body) {
    size_t last = body->end;
    body->is_read = 1;
    for (size_t at = code_name_end(code, body->start); at < last;) {
        size_t end = code_name_end(code, at);
        if (end > at) {
            reach_word(bodies, code, at, end);
        }
        at = end > at ? end : at + 1;
    }
}

/** What a function is asked for: a name with its part, or a text where `quoted` is one, and the source to find that in. */
typedef struct {
    const char *whole;
    const char *part;
    /** The text as a literal, its quotes included. */
    const char *quoted;
    /** The code with its literals, and with its preprocessor lines too; both as long as the code. */
    const char *literals;
    const char *directives;
} sought_use;

static int is_naming(const char *code, const function_body *body, const sought_use *sought) {
    char *plain = plain_text(code + body->start, body->end - body->start);
    int names_both = holds_name(plain, sought->whole) && (sought->part == NULL || holds_name(plain, sought->part));
    free(plain);
    return names_both;
}

/** Whether no literal and no name stands beside it, which could make a longer text of it. */
static int is_whole_text(const char *literals, size_t start, size_t end) {
    char following = literals[code_after_blanks(literals, end)];
    while (start > 0 && is_blank(literals[start - 1])) {
        start--;
    }
    char before = start == 0 ? ' ' : literals[start - 1];
    int is_answered = start >= 6 && code_is_word_at(literals, start - 6, "return");
    return following != '"' && !is_name_character(following) && before != '"' &&
           (is_answered || !is_name_character(before));
}

/** The place behind `word` where that is what stands behind the blanks at `at`, else 0. */
static size_t after_word(const char *line, size_t at, const char *word) {
    at += strspn(line + at, " \t");
    return code_is_word_at(line, at, word) ? at + strlen(word) : 0;
}

/** Whether the lines define the name once, above `before`, as that literal alone, and never turn to it again. */
static int is_defined_as(const char *directives, const char *name, const char *quoted, size_t before) {
    size_t mentions = 0;
    int is_text = 0;
    for (size_t at = 0; directives[at] != '\0'; at += directives[at] == '\n') {
        size_t end = directive_end(directives, at);
        size_t begun = at + strspn(directives + at, " \t");
        size_t defined = directives[begun] == '#' ? after_word(directives, begun + 1, "define") : 0;
        size_t undefined = directives[begun] == '#' ? after_word(directives, begun + 1, "undef") : 0;
        size_t named = defined + undefined == 0 ? 0 : after_word(directives, defined + undefined, name);
        if (named > 0) {
            size_t value = code_after_blanks(directives, named);
            int is_literal = value > named && value < end && starts_with(directives + value, quoted);
            is_text = is_literal && at < before && code_after_blanks(directives, value + strlen(quoted)) >= end;
            mentions++;
        }
        at = end;
    }
    return is_text && mentions == 1;
}

static int is_text_at(const char *code, size_t start, size_t end, const sought_use *sought) {
    if (sought->literals[start] == '"') {
        return end - start == strlen(sought->quoted) && starts_with(sought->literals + start, sought->quoted);
    }
    char *name = text_copy(code + start, end - start);
    int is_text = !is_member(code, start) && is_defined_as(sought->directives, name, sought->quoted, start);
    free(name);
    return is_text;
}

static int is_holding_text(const char *code, const function_body *body, const sought_use *sought) {
    const char *literals = sought->literals;
    for (size_t at = body->start; at < body->end;) {
        int is_literal = literals[at] == '"' || literals[at] == '\'';
        size_t end = is_literal ? code_literal_end(literals, at) : code_name_end(code, at);
        if (end > at && is_text_at(code, at, end, sought) && is_whole_text(literals, at, end)) {
            return 1;
        }
        at = end > at ? end : at + 1;
    }
    return 0;
}

static function_body *next_reached(body_list *bodies) {
    for (size_t at = 0; at < bodies->count; at++) {
        if (bodies->items[at].is_reached && !bodies->items[at].is_read) {
            return &bodies->items[at];
        }
    }
    return NULL;
}

static code_use use_of(const char *code, const char *function, const sought_use *sought) {
    int (*is_used)(const char *, const function_body *, const sought_use *) =
        sought->quoted == NULL ? is_naming : is_holding_text;
    body_list bodies = bodies_of(code, function);
    code_use use = USE_NO_BODY;
    for (function_body *body = next_reached(&bodies); body != NULL && use != USE_FOUND; body = next_reached(&bodies)) {
        reach_from(&bodies, code, body);
        use = is_used(code, body, sought) ? USE_FOUND : USE_NONE;
    }
    free(bodies.items);
    return use;
}

code_use code_uses(const char *source, const char *function, const char *whole, const char *part) {
    char *code = living_code(source);
    code_use use = use_of(code, function, &(sought_use){.whole = whole, .part = part});
    free(code);
    return use;
}

code_use code_uses_text(const char *source, const char *function, const char *wanted) {
    char *alive = living_source(source);
    char *code = code_of(alive, 0);
    char *literals = code_with(alive, 1, 0);
    char *directives = code_of(alive, 1);
    char *begun = text_joined("\"", "", wanted);
    char *quoted = text_joined(begun, "\"", "");
    code_use use = use_of(code, function,
                          &(sought_use){.quoted = quoted, .literals = literals, .directives = directives});
    free(quoted);
    free(begun);
    free(directives);
    free(literals);
    free(code);
    free(alive);
    return use;
}

static int is_static(const char *code, size_t at) {
    size_t start = at;
    while (start > 0 && strchr(";{}", code[start - 1]) == NULL) {
        start--;
    }
    for (; start < at; start++) {
        if (code_is_word_at(code, start, "static")) {
            return 1;
        }
    }
    return 0;
}

int code_declares(const char *source, const char *function) {
    char *code = living_code(source);
    int is_declared = 0;
    for (size_t at = 0; code[at] != '\0' && !is_declared;) {
        size_t end = code_name_end(code, at);
        int is_function = end > at && code_is_function(code, at, end);
        size_t after = is_function ? end_with_body(code, end) : 0;
        is_declared = is_function && after == 0 && code_is_word_at(code, at, function) && !is_static(code, at);
        at = after > 0 ? after : end > at ? end : at + 1;
    }
    free(code);
    return is_declared;
}
