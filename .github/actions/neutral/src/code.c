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
    return at + strcspn(source + at, "\n");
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

/** Where compilers differ: whether a backslash with blanks behind it continues its line, which MSVC denies and gcc does. */
typedef enum { JOINS_AT_LINE_END, JOINS_OVER_BLANKS } line_reading;

/** The source with every line joined that a backslash continues. */
static char *joined_lines(const char *source, line_reading reading) {
    const char *passed = reading == JOINS_OVER_BLANKS ? " \t\r\f\v" : "\r";
    char *joined = text_copy(source, strlen(source));
    size_t end = 0;
    for (size_t at = 0; source[at] != '\0'; at++) {
        size_t blanks = source[at] == '\\' ? strspn(source + at + 1, passed) : 0;
        if (source[at] == '\\' && source[at + 1 + blanks] == '\n') {
            at += blanks + 1;
        } else {
            joined[end++] = source[at];
        }
    }
    joined[end] = '\0';
    return joined;
}

/** Writes the digraph at `at`, if one stands there, as the character it is another spelling of, and a blank. */
static void spell_out(char *source, size_t at) {
    static const char *const DIGRAPHS[] = {"<%{", "%>}", "<:[", ":>]", "%:#"};
    for (size_t of = 0; of < sizeof DIGRAPHS / sizeof DIGRAPHS[0]; of++) {
        if (strncmp(source + at, DIGRAPHS[of], 2) == 0) {
            source[at] = DIGRAPHS[of][2];
            source[at + 1] = ' ';
        }
    }
}

/** The place behind `word` where that is what stands behind the blanks at `at`, else 0. */
static size_t after_word(const char *line, size_t at, const char *word) {
    at += strspn(line + at, " \t");
    return code_is_word_at(line, at, word) ? at + strlen(word) : 0;
}

/** Where the name in angle brackets ends that the line at `at` includes, or 0 where it includes none. */
static size_t included_end(const char *source, size_t at) {
    size_t begun = source[at] == '#' ? after_word(source, at + 1, "include") : 0;
    begun += begun == 0 ? 0 : strspn(source + begun, " \t");
    size_t end = begun + strcspn(source + begun, ">\n");
    return begun > 0 && source[begun] == '<' && source[end] == '>' ? end + 1 : 0;
}

/** The source as a compiler has it before it looks for preprocessor lines: joined, each comment blank, no digraphs. */
static char *plain_source(const char *source, line_reading reading) {
    char *plain = joined_lines(source, reading);
    int begins_line = 1;
    for (size_t at = 0; plain[at] != '\0';) {
        size_t end = at + 1;
        if (plain[at] == '/' && (plain[at + 1] == '/' || plain[at + 1] == '*')) {
            end = comment_end(plain, at);
            memset(plain + at, ' ', end - at);
        } else if (plain[at] == '"' || plain[at] == '\'') {
            end = code_literal_end(plain, at);
        } else {
            spell_out(plain, at);
            size_t included = begins_line ? included_end(plain, at) : 0;
            end = included > 0 ? included : end;
        }
        begins_line = plain[at] == '\n' || (begins_line && is_blank(plain[at]));
        int is_mark = plain[at] == MARK_IF || plain[at] == MARK_ELSE || plain[at] == MARK_ENDIF;
        plain[at] = is_mark ? ' ' : plain[at];
        at = end;
    }
    return plain;
}

/** A plain source with its literals and preprocessor lines blank unless they are kept, as long as that. */
static char *code_with(const char *plain, int keeps_literals, int keeps_directives) {
    char *code = text_copy(plain, strlen(plain));
    int begins_line = 1;
    for (size_t at = 0; plain[at] != '\0';) {
        size_t end = at + 1;
        if (plain[at] == '#' && begins_line) {
            end = directive_end(plain, at);
            code_blank(code, at, keeps_directives ? at : end);
            code[at] = keeps_directives ? '#' : condition_mark(plain + at);
        } else if (plain[at] == '"' || plain[at] == '\'') {
            end = code_literal_end(plain, at);
            code_blank(code, at, keeps_literals ? at : end);
        }
        begins_line = plain[at] == '\n' || (begins_line && is_blank(plain[at]));
        at = end;
    }
    return code;
}

char *code_of(const char *source, int keeps_literals) {
    char *plain = plain_source(source, JOINS_AT_LINE_END);
    char *code = code_with(plain, keeps_literals, keeps_literals);
    free(plain);
    return code;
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

/** Whether conditions stand in each other deeper than anybody writes them, which only wears out the stack. */
static int is_too_deep(const char *code) {
    size_t depth = 0;
    size_t deepest = 0;
    for (; *code != '\0'; code++) {
        depth += *code == MARK_IF;
        depth -= *code == MARK_ENDIF && depth > 0;
        deepest = larger(deepest, depth);
    }
    return deepest > 200;
}

/** The plain source of what is compiled for some system at least, as far as the text tells, the rest of it blank. */
static char *living_source(const char *source, line_reading reading) {
    char *plain = plain_source(source, reading);
    char *alive = text_copy(plain, strlen(plain));
    char *whole = code_with(plain, 0, 0);
    if (is_too_deep(whole)) {
        code_blank(alive, 0, strlen(alive));
        whole[0] = '\0';
    }
    for (size_t at = 0; whole[at] != '\0';) {
        at = whole[at] == MARK_IF ? blank_dead_halves(alive, plain, whole, at) : at + 1;
    }
    free(whole);
    free(plain);
    return alive;
}

static char *living_code(const char *source, line_reading reading) {
    char *alive = living_source(source, reading);
    char *code = code_with(alive, 0, 0);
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

/** Asks both readings of the source, since compilers differ on which one they take. */
static int is_so_in_both(int (*is_so)(const char *, const char *), const char *source, const char *wanted) {
    char *first = living_source(source, JOINS_AT_LINE_END);
    char *second = living_source(source, JOINS_OVER_BLANKS);
    int is_so_twice = is_so(first, wanted) && is_so(second, wanted);
    free(first);
    free(second);
    return is_so_twice;
}

static int is_plain_word(const char *name) {
    return name[0] != '\0' && name[code_name_end(name, 0)] == '\0';
}

/** Whether a literal of the source is the text, or with `is_name` spells that name. */
static int has_literal(const char *alive, const char *wanted, int is_name) {
    char *spelled = is_name ? plain_text(wanted, strlen(wanted)) : text_copy(wanted, strlen(wanted));
    int is_held = 0;
    for (size_t at = 0; alive[at] != '\0' && !is_held;) {
        int is_literal = alive[at] == '"' || alive[at] == '\'';
        size_t end = is_literal ? code_literal_end(alive, at) : at + 1;
        if (is_literal && end > at + 1) {
            char *held = is_name ? plain_text(alive + at + 1, end - at - 2) : text_copy(alive + at + 1, end - at - 2);
            is_held = alive[end - 1] == alive[at] && strcmp(held, spelled) == 0;
            free(held);
        }
        at = end;
    }
    free(spelled);
    return is_held;
}

static int has_name(const char *alive, const char *name) {
    char *code = code_with(alive, 0, 0);
    char *plain = plain_text(code, strlen(code));
    int is_held = holds_name(plain, name) || has_literal(alive, name, 1);
    free(plain);
    free(code);
    return is_held;
}

int code_names(const char *source, const char *name) {
    return is_plain_word(name) && is_so_in_both(has_name, source, name);
}

static int has_text(const char *alive, const char *wanted) {
    return has_literal(alive, wanted, 0);
}

int code_holds_text(const char *source, const char *wanted) {
    return is_so_in_both(has_text, source, wanted);
}

static int includes(const char *alive, const char *header) {
    size_t length = strlen(header);
    for (const char *line = alive; line != NULL; line = strchr(line, '\n')) {
        line += strspn(line, " \t\r\n");
        size_t begun = *line == '#' ? after_word(line, 1, "include") : 0;
        begun += begun == 0 ? 0 : strspn(line + begun, " \t");
        int is_opened = begun > 0 && (line[begun] == '"' || line[begun] == '<');
        if (is_opened && strncmp(line + begun + 1, header, length) == 0 &&
            line[begun + 1 + length] == (line[begun] == '"' ? '"' : '>')) {
            return 1;
        }
    }
    return 0;
}

int code_includes(const char *source, const char *header) {
    return is_so_in_both(includes, source, header);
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

text_list code_functions(const char *source) {
    text_list names = {0};
    char *code = living_code(source, JOINS_AT_LINE_END);
    body_list bodies = bodies_of(code, "");
    for (size_t at = 0; at < bodies.count; at++) {
        size_t start = bodies.items[at].start;
        if (!is_static(code, start)) {
            list_append(&names, code + start, code_name_end(code, start) - start);
        }
    }
    free(bodies.items);
    free(code);
    return names;
}

/** Whether what stands at `at` is a member of something, which is no function of the file. */
static int is_member(const char *code, size_t at) {
    while (at > 0 && is_blank(code[at - 1])) {
        at--;
    }
    return at > 0 && (code[at - 1] == '.' || (at > 1 && code[at - 1] == '>' && code[at - 2] == '-'));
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

/** Whether a line of the file defines the name as a macro, wherever that stands. */
static int is_macro(const char *directives, const char *name) {
    for (const char *line = directives; line != NULL; line = strchr(line, '\n')) {
        line += strspn(line, " \t\r\n");
        size_t defined = *line == '#' ? after_word(line, 1, "define") : 0;
        if (defined > 0 && after_word(line, defined, name) > 0) {
            return 1;
        }
    }
    return 0;
}

static size_t before_blanks(const char *code, size_t at) {
    while (at > 0 && is_blank(code[at - 1])) {
        at--;
    }
    return at;
}

static size_t name_start(const char *code, size_t end) {
    while (end > 0 && is_name_character(code[end - 1])) {
        end--;
    }
    return end;
}

/** Where the parenthesis, bracket or brace opens that `at` stands in, or `start` for none behind that. */
static size_t opened_before(const char *code, size_t start, size_t at) {
    size_t depth = 1;
    while (at > start && depth > 0) {
        at--;
        depth += strchr(")]}", code[at]) != NULL;
        depth -= strchr("([{", code[at]) != NULL;
    }
    return at;
}

static int is_one_of(const char *const *words, size_t count, const char *name) {
    for (size_t at = 0; at < count; at++) {
        if (strcmp(name, words[at]) == 0) {
            return 1;
        }
    }
    return 0;
}

/** A word whose parentheses only the compiler reads, so that no call in them is ever run. */
static int is_never_run(const char *name) {
    static const char *const WORDS[] = {"sizeof", "alignof", "alignas", "static_assert", "asm", "typeof", "typeof_unqual"};
    return name[0] == '_' || is_one_of(WORDS, sizeof WORDS / sizeof WORDS[0], name);
}

/** A word that takes parentheses and hands nothing in them to a function. */
static int is_no_call(const char *name) {
    static const char *const WORDS[] = {"", "if", "for", "while", "switch", "return", "else", "do", "case"};
    return is_never_run(name) || is_one_of(WORDS, sizeof WORDS / sizeof WORDS[0], name);
}

/** Whether nothing the parentheses around `at` belong to keeps it from being run: no macro of the file, no `sizeof`. */
static int is_run(const char *code, const char *directives, size_t start, size_t at) {
    int is_kept = 1;
    for (size_t opened = opened_before(code, start, at); opened > start && is_kept;
         opened = opened_before(code, start, opened)) {
        size_t end = before_blanks(code, opened);
        size_t begun = name_start(code, end);
        size_t before = before_blanks(code, begun);
        char *name = text_copy(code + begun, end - begun);
        char *word = text_copy(code + name_start(code, before), before - name_start(code, before));
        int is_dropped = is_never_run(name) || strcmp(word, "sizeof") == 0 || is_macro(directives, name) ||
                         is_macro(directives, word);
        is_kept = code[opened] != '(' || !is_dropped;
        free(word);
        free(name);
    }
    return is_kept;
}

/** Whether only the compiler reads what stands at `at`: `sizeof` and its like, with parentheses or without. */
static int is_measured(const char *code, size_t start, size_t at) {
    size_t before = before_blanks(code, at);
    while (before > start && (is_member(code, before) || strchr("*&(", code[before - 1]) != NULL)) {
        size_t holder = before - (code[before - 1] == '>' ? 2 : 1);
        before = is_member(code, before) ? before_blanks(code, name_start(code, before_blanks(code, holder)))
                                         : before_blanks(code, before - 1);
    }
    size_t begun = name_start(code, before);
    int is_word = before - begun == strlen("sizeof") && strncmp(code + begun, "sizeof", before - begun) == 0;
    return is_word || !is_run(code, NULL, start, at);
}

/** Whether a word can stand before a name without being the type of a variable. */
static int is_no_type(const char *word) {
    static const char *const WORDS[] = {"", "return", "else", "case", "goto", "do", "const", "volatile", "struct", "enum", "union", "static"};
    return is_never_run(word) || is_one_of(WORDS, sizeof WORDS / sizeof WORDS[0], word);
}

/** Whether a variable or a parameter is declared by the name that reaches from `at` to `end`: `<type> name =`, `<type> *name;`. */
static int is_declaring(const char *code, const function_body *body, size_t at, size_t end) {
    size_t before = before_blanks(code, at);
    int is_pointer = 0;
    while (before > 0 && code[before - 1] == '*') {
        is_pointer = 1;
        before = before_blanks(code, before - 1);
    }
    size_t begun = name_start(code, before);
    size_t outer = before_blanks(code, begun);
    char following = code[code_after_blanks(code, end)];
    char *type = text_copy(code + begun, before - begun);
    int is_statement = outer == 0 || strchr(";{}", code[outer - 1]) != NULL || is_name_character(code[outer - 1]);
    int is_parameter = memchr(code + body->start, '{', at - body->start) == NULL;
    int is_declared = !is_no_type(type) && following != '\0' && strchr("=;,[)", following) != NULL &&
                      (!is_pointer || is_statement || is_parameter);
    free(type);
    return is_declared;
}

/** Whether the word can be nothing but a type. */
static int is_type(const char *word) {
    static const char *const WORDS[] = {"void", "char", "short", "int", "long", "float", "double", "signed", "unsigned", "bool", "_Bool"};
    return ends_with(word, "_t") || is_one_of(WORDS, sizeof WORDS / sizeof WORDS[0], word);
}

/** Whether the parentheses that open at `at` hold parameters and no arguments: `void` alone, or two words side by side. */
static int holds_parameters(const char *code, size_t at) {
    size_t end = code_after_parentheses(code, at);
    size_t first = code_after_blanks(code, at + 1);
    int is_so = code_is_word_at(code, first, "void") && code[code_after_blanks(code, first + strlen("void"))] == ')';
    while (first < end && !is_so) {
        size_t behind = code_name_end(code, first);
        size_t next = code_after_blanks(code, behind);
        char *word = text_copy(code + first, behind - first);
        is_so = behind > first && next > behind && is_name_character(code[next]) && !is_never_run(word);
        free(word);
        first = behind > first ? next : code_after_blanks(code, first + 1);
    }
    return is_so;
}

/**
 * Whether the name that reaches from `at` to `end` is only declared as a function there.
 *
 * @implNote A word before a call may be a macro, so it takes a known type, a tag, or parameters to tell the two apart.
 */
static int is_prototype(const char *code, size_t at, size_t end) {
    size_t opened = code_after_blanks(code, end);
    if (code[opened] != '(' || strchr(";,", code[code_after_blanks(code, code_after_parentheses(code, opened))]) == NULL) {
        return 0;
    }
    size_t before = before_blanks(code, at);
    while (before > 0 && code[before - 1] == '*') {
        before = before_blanks(code, before - 1);
    }
    size_t begun = name_start(code, before);
    size_t outer = before_blanks(code, begun);
    char *type = text_copy(code + begun, before - begun);
    char *tag = text_copy(code + name_start(code, outer), outer - name_start(code, outer));
    static const char *const TAGS[] = {"struct", "enum", "union", "extern"};
    int is_declared = is_type(type) || (!is_no_type(type) && (is_one_of(TAGS, sizeof TAGS / sizeof TAGS[0], tag) ||
                                                              holds_parameters(code, opened)));
    free(tag);
    free(type);
    return is_declared;
}

typedef struct {
    size_t uses;
    size_t declarations;
} name_count;

/** How often the function names something of that name for the program to run, and how often it declares a variable by it. */
static name_count count_name(const char *code, const function_body *body, const char *name) {
    char *wanted = plain_text(name, strlen(name));
    name_count found = {0};
    for (size_t at = code_name_end(code, body->start); at < body->end;) {
        size_t end = code_name_end(code, at);
        char *held = plain_text(code + at, end - at);
        if (end > at && strcmp(held, wanted) == 0) {
            int is_declared = !is_member(code, at) && is_declaring(code, body, at, end);
            found.declarations += is_declared;
            found.uses += !is_declared && !is_prototype(code, at, end) && !is_measured(code, body->start, at);
        }
        free(held);
        at = end > at ? end : at + 1;
    }
    free(wanted);
    return found;
}

/** @implNote What a member holds may be kept in a variable of its name, so only the whole must not be one. */
static int is_naming(const char *code, const function_body *body, const sought_use *sought) {
    name_count whole = count_name(code, body, sought->whole);
    return whole.uses > 0 && whole.declarations == 0 &&
           (sought->part == NULL || count_name(code, body, sought->part).uses > 0);
}

/** Whether what reaches from `at` to `end` is all of an argument a function is called with. */
static int is_argument(const char *code, const char *literals, size_t start, size_t at, size_t end) {
    size_t before = before_blanks(literals, at);
    char following = literals[code_after_blanks(literals, end)];
    size_t opened = opened_before(code, start, at);
    if (strchr("(,", literals[before - 1]) == NULL || (following != ')' && following != ',') || code[opened] != '(') {
        return 0;
    }
    size_t name_end = before_blanks(code, opened);
    size_t begun = name_start(code, name_end);
    char *name = text_copy(code + begun, name_end - begun);
    int is_call = !is_no_call(name);
    free(name);
    return is_call;
}

static int is_handing_text(const char *code, const function_body *body, const sought_use *sought) {
    const char *literals = sought->literals;
    size_t length = strlen(sought->quoted);
    for (size_t at = body->start; at < body->end;) {
        int is_literal = literals[at] == '"' || literals[at] == '\'';
        size_t end = is_literal ? code_literal_end(literals, at) : at + 1;
        if (end - at == length && strncmp(literals + at, sought->quoted, length) == 0 &&
            is_argument(code, literals, body->start, at, end) && is_run(code, sought->directives, body->start, at)) {
            return 1;
        }
        at = end;
    }
    return 0;
}

static void reach_word(body_list *bodies, const char *code, size_t start, size_t end) {
    for (size_t other = 0; other < bodies->count; other++) {
        function_body *body = &bodies->items[other];
        size_t length = code_name_end(code, body->start) - body->start;
        body->is_reached = body->is_reached || (length == end - start && !is_member(code, start) && !is_prototype(code, start, end) &&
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
        sought->quoted == NULL ? is_naming : is_handing_text;
    body_list bodies = bodies_of(code, function);
    code_use use = USE_NO_BODY;
    for (function_body *body = next_reached(&bodies); body != NULL && use != USE_FOUND; body = next_reached(&bodies)) {
        reach_from(&bodies, code, body);
        use = is_used(code, body, sought) ? USE_FOUND : USE_NONE;
    }
    free(bodies.items);
    return use;
}

static code_use lesser(code_use first, code_use second) {
    return first < second ? first : second;
}

static code_use name_use(const char *source, line_reading reading, const char *function, const char *whole,
                         const char *part) {
    char *code = living_code(source, reading);
    code_use use = use_of(code, function, &(sought_use){.whole = whole, .part = part});
    free(code);
    return use;
}

code_use code_uses(const char *source, const char *function, const char *whole, const char *part) {
    return lesser(name_use(source, JOINS_AT_LINE_END, function, whole, part),
                  name_use(source, JOINS_OVER_BLANKS, function, whole, part));
}

static code_use text_use(const char *source, line_reading reading, const char *function, const char *wanted) {
    char *alive = living_source(source, reading);
    char *code = code_with(alive, 0, 0);
    char *literals = code_with(alive, 1, 0);
    char *directives = code_with(alive, 1, 1);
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

code_use code_uses_text(const char *source, const char *function, const char *wanted) {
    return lesser(text_use(source, JOINS_AT_LINE_END, function, wanted),
                  text_use(source, JOINS_OVER_BLANKS, function, wanted));
}

static text_list declared_in(const char *source, line_reading reading) {
    char *code = living_code(source, reading);
    text_list declared = {0};
    for (size_t at = 0; code[at] != '\0';) {
        size_t end = code_name_end(code, at);
        int is_function = end > at && code_is_function(code, at, end);
        size_t after = is_function ? end_with_body(code, end) : 0;
        if (is_function && after == 0 && !is_static(code, at)) {
            list_append(&declared, code + at, end - at);
        }
        at = after > 0 ? after : end > at ? end : at + 1;
    }
    free(code);
    return declared;
}

int code_may_use(const char *source, const char *name) {
    char *plain = plain_text(source, strlen(source));
    char *wanted = plain_text(name, strlen(name));
    int is_there = strstr(plain, wanted) != NULL;
    free(wanted);
    free(plain);
    return is_there;
}

text_list code_declared(const char *source) {
    text_list first = declared_in(source, JOINS_AT_LINE_END);
    text_list second = declared_in(source, JOINS_OVER_BLANKS);
    text_list both = {0};
    for (size_t at = 0; at < first.count; at++) {
        if (list_holds(&second, first.items[at])) {
            list_append(&both, first.items[at], strlen(first.items[at]));
        }
    }
    list_release(&second);
    list_release(&first);
    return both;
}

int code_declares(const char *source, const char *function) {
    text_list declared = code_declared(source);
    int is_declared = list_holds(&declared, function);
    list_release(&declared);
    return is_declared;
}
