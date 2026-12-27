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

/** What a line that begins, turns or ends a condition leaves in the code, each a blank to everyone else. */
enum { MARK_IF = '\v', MARK_ELSE = '\f', MARK_ENDIF = '\r' };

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

/** The source with its comments blank, and its literals and preprocessor lines too unless `keeps_literals`. */
static char *code_of(const char *source, int keeps_literals) {
    char *code = without_marks(source);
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
            code[at] = condition_mark(source + at);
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

/** Appends the offer with copies of its texts, a NULL among them as an empty one. */
static void append_offer(offer_set *into, offer added) {
    char **const texts[] = {&added.key, &added.parent, &added.table, &added.contract, &added.origin, &added.place};
    for (size_t at = 0; at < sizeof texts / sizeof texts[0]; at++) {
        const char *held = *texts[at] == NULL ? "" : *texts[at];
        *texts[at] = text_copy(held, strlen(held));
    }
    into->items = memory_grown(into->items, into->count + 1, sizeof *into->items);
    into->items[into->count++] = added;
}

/** Appends the part `name` of what `added` names as its parent. */
static void append_part(offer_set *into, offer added, const char *joint, const char *name) {
    added.kind = OFFER_PART;
    added.key = text_joined(added.parent == NULL ? "" : added.parent, joint, name);
    append_offer(into, added);
    free(added.key);
}

void offers_release(offer_set *released) {
    for (size_t at = 0; at < released->count; at++) {
        offer *held = &released->items[at];
        free(held->key);
        free(held->parent);
        free(held->table);
        free(held->contract);
        free(held->origin);
        free(held->place);
    }
    free(released->items);
    list_release(&released->declared);
    list_release(&released->declared_symbols);
    memset(released, 0, sizeof *released);
}

static size_t name_end(const char *code, size_t at) {
    while (is_name_character(code[at])) {
        at++;
    }
    return at;
}

static size_t after_const(const char *code, size_t at) {
    return strncmp(code + at, "const ", 6) == 0 ? after_blanks(code, at + 6) : at;
}

/** Behind what may stand before the `*` of a function pointer: `CONVENTION` or `__attribute__((what))`. */
static size_t after_convention(const char *code, size_t at) {
    size_t end = after_blanks(code, name_end(code, at));
    return end > at && code[end] == '(' ? after_blanks(code, after_parentheses(code, end)) : end;
}

/** The name of `(*name)(` or `(CONVENTION *name)(`, its end in `end`; NULL where none stands at `at`. */
static char *pointer_name(const char *code, size_t at, size_t *end) {
    size_t star = code[at] == '(' ? after_convention(code, after_blanks(code, at + 1)) : at;
    if (code[at] != '(' || code[star] != '*') {
        return NULL;
    }
    size_t start = after_const(code, after_blanks(code, star + 1));
    size_t stop = name_end(code, start);
    size_t closed = after_blanks(code, stop);
    size_t opened = after_blanks(code, closed + (code[closed] == ')'));
    if (stop == start || code[closed] != ')' || code[opened] != '(') {
        return NULL;
    }
    *end = after_parentheses(code, opened);
    return text_copy(code + start, stop - start);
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
 * Where the body ends that opens at `opened`, or 0 where it never does.
 *
 * @implNote Each half of a condition starts with the braces open before it, so a body two halves open closes once.
 * After the condition the most that a half left open counts, since a later condition may close what one half opened.
 */
static size_t body_end(const char *code, size_t opened) {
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

static int ends_a_member(char following) {
    return following == ';' || following == ',' || following == '[' || following == ':';
}

/** Takes what stands in a struct's body, and answers whether it is a table: whether it holds an operation. */
static int take_struct_body(const char *code, size_t at, size_t end, char *name, char *place, offer_set *into) {
    int is_table = 0;
    while (at < end) {
        size_t after = at + 1;
        char *operation = pointer_name(code, at, &after);
        size_t stop = name_end(code, at);
        offer part = {.parent = name, .place = place};
        if (operation != NULL) {
            part.is_asked = 1;
            append_part(into, part, ".", operation);
            is_table = 1;
        } else if (stop > at) {
            char *member = text_copy(code + at, stop - at);
            if (ends_a_member(code[after_blanks(code, stop)])) {
                append_part(into, part, ".", member);
            }
            free(member);
            after = stop;
        }
        free(operation);
        at = after;
    }
    return is_table;
}

/** Takes the struct whose word stands at `at`, blanks it so nothing in it is read twice, and answers where it ends. */
static size_t take_struct(char *code, size_t at, char *place, offer_set *into) {
    size_t tag = after_blanks(code, at + strlen("struct"));
    size_t tag_end = name_end(code, tag);
    size_t opened = after_blanks(code, tag_end);
    size_t end = code[opened] == '{' ? body_end(code, opened) : 0;
    if (end == 0) {
        return at + strlen("struct");
    }
    size_t alias = after_blanks(code, end);
    size_t alias_end = name_end(code, alias);
    char *name = alias_end > alias ? text_copy(code + alias, alias_end - alias) : text_copy(code + tag, tag_end - tag);
    int is_table = take_struct_body(code, opened + 1, end - 1, name, place, into);
    append_offer(into, (offer){.kind = OFFER_SHAPE, .key = name, .place = place, .is_table = is_table,
                               .is_asked = is_table});
    free(name);
    blank(code, at, end);
    return end;
}

static int is_word_at(const char *code, size_t at, const char *word) {
    size_t length = strlen(word);
    return strncmp(code + at, word, length) == 0 && !is_name_character(code[at + length]) &&
           (at == 0 || !is_name_character(code[at - 1]));
}

/** Where a function ends whose parameters end at `at`, its body included, since a call in it offers nothing. */
static size_t function_end(const char *code, size_t at) {
    size_t opened = after_blanks(code, at);
    size_t end = code[opened] == '{' ? body_end(code, opened) : 0;
    return end == 0 ? at : end;
}

static void take_functions(const char *code, char *place, offer_set *into) {
    for (size_t at = 0; code[at] != '\0';) {
        size_t end = name_end(code, at);
        size_t after = end > at ? end : at + 1;
        char *name = end > at ? NULL : pointer_name(code, at, &after);
        if (end > at && is_function(code, at, end)) {
            name = text_copy(code + at, end - at);
            after = function_end(code, after_parentheses(code, after_blanks(code, end)));
        }
        if (name != NULL) {
            append_offer(into, (offer){.kind = OFFER_FUNCTION, .key = name, .place = place, .is_asked = 1});
        }
        free(name);
        at = after;
    }
}

void offers_of_header(const char *source, const char *place, offer_set *into) {
    char *code = code_of(source, 0);
    char *file = text_copy(place, strlen(place));
    for (size_t at = 0; code[at] != '\0';) {
        at = is_word_at(code, at, "struct") ? take_struct(code, at, file, into) : at + 1;
    }
    take_functions(code, file, into);
    free(file);
    free(code);
}

int code_defines(const char *source, const char *function) {
    char *code = code_of(source, 0);
    int is_defined = 0;
    for (size_t at = 0; code[at] != '\0' && !is_defined;) {
        size_t end = name_end(code, at);
        size_t after = end > at ? end : at + 1;
        if (end > at && is_function(code, at, end)) {
            size_t closed = after_blanks(code, after_parentheses(code, after_blanks(code, end)));
            is_defined = code[closed] == '{' && is_word_at(code, at, function);
            after = function_end(code, closed);
        }
        at = after;
    }
    free(code);
    return is_defined;
}

/** The text in small letters and without its underscores, as every language spells a name alike. */
static char *plain_text(const char *source) {
    char *plain = text_copy(source, strlen(source));
    size_t end = 0;
    for (const char *at = source; *at != '\0'; at++) {
        plain[end] = (char)tolower((unsigned char)*at);
        end += *at != '_';
    }
    plain[end] = '\0';
    return plain;
}

int code_names(const char *source, const char *name) {
    char *code = code_of(source, 0);
    char *plain = plain_text(code);
    char *wanted = plain_text(name);
    int is_named = 0;
    for (const char *at = strstr(plain, wanted); at != NULL && !is_named; at = strstr(at + 1, wanted)) {
        is_named = is_word_at(plain, (size_t)(at - plain), wanted);
    }
    free(wanted);
    free(plain);
    free(code);
    return is_named;
}

static int is_member_name(const char *literal, size_t length) {
    for (size_t at = 0; at < length; at++) {
        if (!isalpha((unsigned char)literal[at])) {
            return 0;
        }
    }
    return length > 0 && islower((unsigned char)literal[0]);
}

void offers_of_reader(const char *source, const char *place, offer_set *into) {
    char *code = code_of(source, 1);
    char *file = text_copy(place, strlen(place));
    for (size_t at = 0; code[at] != '\0';) {
        size_t end = code[at] == '"' || code[at] == '\'' ? literal_end(code, at) : at + 1;
        if (code[at] == '"' && end > at + 2 && is_member_name(code + at + 1, end - at - 2)) {
            char *member = text_copy(code + at + 1, end - at - 2);
            append_offer(into, (offer){.kind = OFFER_FUNCTION, .key = member, .place = file, .is_asked = 1});
            free(member);
        }
        at = end;
    }
    free(file);
    free(code);
}

int is_contracts_text(const char *path, const char *bytes) {
    static const char FIRST_WORD[] = "weivel-contracts ";
    return ends_with(path, ".contracts") || ends_with(path, "contracts/recorded.txt") ||
           (starts_with(bytes, FIRST_WORD) && isdigit((unsigned char)bytes[strlen(FIRST_WORD)]));
}

/** The words of every line, which the offers of a text borrow while it is read. */
typedef struct {
    text_list *items;
    size_t count;
} line_list;

static line_list lines_of(const char *bytes) {
    text_list lines = text_lines(bytes);
    line_list split = {memory_grown(NULL, lines.count + 1, sizeof(text_list)), lines.count};
    for (size_t at = 0; at < lines.count; at++) {
        split.items[at] = line_words(lines.items[at]);
    }
    list_release(&lines);
    return split;
}

static void lines_release(line_list *released) {
    for (size_t at = 0; at < released->count; at++) {
        list_release(&released->items[at]);
    }
    free(released->items);
}

static int is_kind(const text_list *line, const char *kind, size_t words) {
    return line->count >= words && strcmp(line->items[0], kind) == 0;
}

/** The first table among the lines of the contract at `contract`, which is its own; NULL for a contract without one. */
static char *own_table(const line_list *lines, size_t contract) {
    for (size_t at = contract + 1; at < lines->count && !is_kind(&lines->items[at], "contract", 1); at++) {
        if (is_kind(&lines->items[at], "definition", 2)) {
            return lines->items[at].items[1];
        }
    }
    return NULL;
}

/** The contract the table defined at `definition` is said to be copied from, or NULL. */
static char *origin_of(const line_list *lines, size_t definition) {
    int is_copy = definition + 1 < lines->count && is_kind(&lines->items[definition + 1], "of", 2);
    return is_copy ? lines->items[definition + 1].items[1] : NULL;
}

/** Appends what the line at `at` offers. `within` tells what the lines before it stand for, and is moved on. */
static void take_contracts_line(const line_list *lines, size_t at, offer *within, offer_set *into) {
    const text_list *line = &lines->items[at];
    offer added = *within;
    if (is_kind(line, "contract", 2)) {
        *within = (offer){.contract = line->items[1], .place = within->place, .is_asked = 1};
        append_offer(into, (offer){.kind = OFFER_CONTRACT, .key = line->items[1], .table = own_table(lines, at),
                                   .place = within->place, .is_asked = 1});
    } else if (is_kind(line, "definition", 2)) {
        within->table = line->items[1];
        within->origin = origin_of(lines, at);
        added = *within;
        added.kind = OFFER_SHAPE;
        added.key = line->items[1];
        added.is_table = 1;
        append_offer(into, added);
    } else if (is_kind(line, "function", 2)) {
        added.parent = within->contract;
        append_part(into, added, "/", line->items[1]);
    } else if (is_kind(line, "operation", 3)) {
        added.parent = line->items[1];
        append_part(into, added, ".", line->items[2]);
    } else if (is_kind(line, "struct", 3) || is_kind(line, "enum", 3)) {
        within->parent = line->items[2];
        added.kind = OFFER_SHAPE;
        added.parent = NULL;
        added.key = line->items[2];
        append_offer(into, added);
    } else if (is_kind(line, "member", 2) || is_kind(line, "entry", 2)) {
        append_part(into, added, ".", line->items[1]);
    }
}

void offers_of_contracts(const char *bytes, const char *place, offer_set *into) {
    char *file = text_copy(place, strlen(place));
    offer within = {.place = file, .is_asked = 1};
    line_list lines = lines_of(bytes);
    for (size_t at = 0; at < lines.count; at++) {
        take_contracts_line(&lines, at, &within, into);
    }
    lines_release(&lines);
    free(file);
}

/** Where the text begins that a member of an object has as its value; NULL where the member has none there. */
static const char *json_text(const char *member, const char *name) {
    size_t length = strlen(name);
    if (strncmp(member, name, length) != 0) {
        return NULL;
    }
    const char *value = member + length + strspn(member + length, " \t\r\n:");
    return *value == '"' ? value + 1 : NULL;
}

static const char *id_at(const char *member) {
    const char *id = json_text(member, "\"id\"");
    return id == NULL ? json_text(member, "\"capability\"") : id;
}

/** The symbol stated after an id in the object the id stands in, or an empty text. */
static const char *symbol_after(const char *id) {
    size_t depth = 0;
    for (const char *at = strchr(id, '"') + 1; *at != '\0' && (depth > 0 || *at != '}'); at++) {
        const char *symbol = depth == 0 ? json_text(at, "\"description\"") : NULL;
        if (symbol != NULL) {
            return symbol;
        }
        depth += *at == '{';
        depth -= *at == '}';
    }
    return "";
}

void offers_of_declaration(const char *json, offer_set *into) {
    for (const char *at = json; *at != '\0'; at++) {
        const char *id = id_at(at);
        if (id == NULL || strchr(id, '"') == NULL) {
            continue;
        }
        const char *symbol = symbol_after(id);
        list_append(&into->declared, id, strcspn(id, "\""));
        list_append(&into->declared_symbols, symbol, strcspn(symbol, "\""));
    }
}
