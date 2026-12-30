#include "offers.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "code.h"
#include "json.h"
#include "releases.h"

/** Appends the offer with copies of its texts, a NULL among them as an empty one. */
static void append_offer(offer_set *into, offer added) {
    char **const texts[] = {&added.key,    &added.parent, &added.table,     &added.contract, &added.getter,
                            &added.origin, &added.frees,  &added.hands_out, &added.place,
                            &added.holds,  &added.count,  &added.revision, &added.lines};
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
        free(held->getter);
        free(held->origin);
        free(held->frees);
        free(held->hands_out);
        free(held->place);
        free(held->holds);
        free(held->count);
        free(held->revision);
        free(held->lines);
    }
    free(released->items);
    list_release(&released->declared);
    list_release(&released->declared_symbols);
    list_release(&released->forgotten_symbols);
    list_release(&released->served);
    list_release(&released->served_revisions);
    list_release(&released->made_up);
    list_release(&released->types);
    list_release(&released->filled);
    memset(released, 0, sizeof *released);
}

static size_t after_const(const char *code, size_t at) {
    return strncmp(code + at, "const ", 6) == 0 ? code_after_blanks(code, at + 6) : at;
}

/** Behind what may stand before the `*` of a function pointer: `CONVENTION` or `__attribute__((what))`. */
static size_t after_convention(const char *code, size_t at) {
    size_t end = code_after_blanks(code, code_name_end(code, at));
    return end > at && code[end] == '(' ? code_after_blanks(code, code_after_parentheses(code, end)) : end;
}

/** The name of `(*name)(` or `(CONVENTION *name)(`, its end in `end`; NULL where none stands at `at`. */
static char *pointer_name(const char *code, size_t at, size_t *end) {
    size_t star = code[at] == '(' ? after_convention(code, code_after_blanks(code, at + 1)) : at;
    if (code[at] != '(' || code[star] != '*') {
        return NULL;
    }
    size_t start = after_const(code, code_after_blanks(code, star + 1));
    size_t stop = code_name_end(code, start);
    size_t closed = code_after_blanks(code, stop);
    size_t opened = code_after_blanks(code, closed + (code[closed] == ')'));
    if (stop == start || code[closed] != ')' || code[opened] != '(') {
        return NULL;
    }
    *end = code_after_parentheses(code, opened);
    return text_copy(code + start, stop - start);
}

static int ends_a_member(char following) {
    return following == ';' || following == ',' || following == '[' || following == ':';
}

/** Has the list the member at `at` counts, which stands right in front of it, know so. */
static void tell_count(const char *code, size_t start, size_t at, const char *member, const char *parent, offer_set *into) {
    char *list = member_counts(code, start, at, member);
    char *key = list == NULL ? NULL : text_joined(parent, ".", list);
    offer *before = into->count == 0 ? NULL : &into->items[into->count - 1];
    if (key != NULL && before != NULL && strcmp(before->key, key) == 0) {
        free(before->count);
        before->count = text_copy(member, strlen(member));
    }
    free(key);
    free(list);
}

static void take_member(const char *code, size_t start, size_t at, size_t stop, offer part, offer_set *into) {
    char following = code[code_after_blanks(code, stop)];
    if (!ends_a_member(following)) {
        return;
    }
    char *member = text_copy(code + at, stop - at);
    if (following == ';') {
        tell_count(code, start, at, member, part.parent, into);
        part.holds = member_holds(code, start, at, stop);
    }
    append_part(into, part, ".", member);
    free(part.holds);
    free(member);
}

/** Takes what stands in a struct's body, and answers whether it is a table: whether it holds an operation. */
static int take_struct_body(const char *code, size_t at, size_t end, char *name, char *place, offer_set *into) {
    int is_table = 0;
    size_t start = at;
    while (at < end) {
        size_t after = at + 1;
        char *operation = pointer_name(code, at, &after);
        size_t stop = code_name_end(code, at);
        offer part = {.parent = name, .place = place};
        if (operation != NULL) {
            part.is_asked = 1;
            release_read(code, start, at, after, operation, &part);
            append_part(into, part, ".", operation);
            free(part.frees);
            free(part.hands_out);
            is_table = 1;
        } else if (stop > at) {
            take_member(code, start, at, stop, part, into);
            after = stop;
        }
        free(operation);
        at = after;
    }
    return is_table;
}

/** Takes the struct whose word stands at `at`, blanks it so nothing in it is read twice, and answers where it ends. */
static size_t take_struct(char *code, size_t at, char *place, offer_set *into) {
    size_t tag = code_after_blanks(code, at + strlen("struct"));
    size_t tag_end = code_name_end(code, tag);
    size_t opened = code_after_blanks(code, tag_end);
    size_t end = code[opened] == '{' ? code_body_end(code, opened) : 0;
    if (end == 0) {
        return at + strlen("struct");
    }
    size_t alias = code_after_blanks(code, end);
    size_t alias_end = code_name_end(code, alias);
    char *name = alias_end > alias ? text_copy(code + alias, alias_end - alias) : text_copy(code + tag, tag_end - tag);
    int is_table = take_struct_body(code, opened + 1, end - 1, name, place, into);
    append_offer(into, (offer){.kind = OFFER_SHAPE, .key = name, .place = place, .is_table = is_table,
                               .is_asked = is_table});
    free(name);
    code_blank(code, at, end);
    return end;
}

/** Behind the words, each after blanks, or 0 where something else stands there. */
static size_t after_words(const char *code, size_t at, const char *const *words, size_t count) {
    for (size_t word = 0; word < count; word++) {
        at = code_after_blanks(code, at);
        int is_name = isalpha((unsigned char)words[word][0]);
        if (is_name ? !code_is_word_at(code, at, words[word]) : !starts_with(code + at, words[word])) {
            return 0;
        }
        at += strlen(words[word]);
    }
    return at;
}

/** Behind the macro in capitals a library exports a function with, or `at` where none stands there. */
static size_t after_export(const char *code, size_t at) {
    size_t start = code_after_blanks(code, at);
    size_t length = strspn(code + start, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_");
    return code_name_end(code, start) == start + length ? start + length : at;
}

static int is_getter(const char *code, size_t at, size_t end) {
    static const char *const ANSWER[] = {"const", "void", "*"};
    static const char *const TAKEN[] = {"(", "void", ")", ";"};
    size_t start = at;
    while (start > 0 && strchr(";{}", code[start - 1]) == NULL) {
        start--;
    }
    size_t answered = after_words(code, after_export(code, start), ANSWER, sizeof ANSWER / sizeof ANSWER[0]);
    return answered > 0 && code_after_blanks(code, answered) == at &&
           after_words(code, end, TAKEN, sizeof TAKEN / sizeof TAKEN[0]) > 0;
}

static void take_functions(const char *code, char *place, offer_set *into) {
    for (size_t at = 0; code[at] != '\0';) {
        size_t end = code_name_end(code, at);
        size_t after = end > at ? end : at + 1;
        char *name = end > at ? NULL : pointer_name(code, at, &after);
        int answers_table = 0;
        if (end > at && code_is_function(code, at, end)) {
            name = text_copy(code + at, end - at);
            answers_table = is_getter(code, at, end);
            after = code_function_end(code, code_after_parentheses(code, code_after_blanks(code, end)));
        }
        if (name != NULL) {
            append_offer(into, (offer){.kind = OFFER_FUNCTION, .key = name, .place = place,
                                       .is_getter = answers_table, .is_asked = 1});
        }
        free(name);
        at = after;
    }
}

void offers_of_header(const char *source, const char *place, offer_set *into) {
    char *code = code_of(source, 0);
    char *file = text_copy(place, strlen(place));
    release_types(code, into);
    for (size_t at = 0; code[at] != '\0';) {
        at = code_is_word_at(code, at, "struct") ? take_struct(code, at, file, into) : at + 1;
    }
    take_functions(code, file, into);
    free(file);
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

void offers_of_reader(const char *source, const char *place, offer_set *into) {
    char *code = code_of(source, 1);
    char *file = text_copy(place, strlen(place));
    for (size_t at = 0; code[at] != '\0';) {
        size_t end = code[at] == '"' || code[at] == '\'' ? code_literal_end(code, at) : at + 1;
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
    static const char FIRST_WORD_END[] = "-contracts ";
    const char *behind_maker = bytes + strspn(bytes, "abcdefghijklmnopqrstuvwxyz0123456789");
    return ends_with(path, ".contracts") || ends_with(path, "contracts/recorded.txt") ||
           (behind_maker > bytes && starts_with(behind_maker, FIRST_WORD_END) &&
            isdigit((unsigned char)behind_maker[strlen(FIRST_WORD_END)]));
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

/** The lines of the contract at `contract`, for the caller to free. */
static char *lines_told(const line_list *lines, size_t contract) {
    text told = {0};
    for (size_t at = contract; at == contract || (at < lines->count && !is_kind(&lines->items[at], "contract", 1)); at++) {
        const text_list *line = &lines->items[at];
        for (size_t word = 0; word < line->count; word++) {
            text_append(&told, line->items[word], strlen(line->items[word]));
            text_append(&told, word + 1 < line->count ? " " : "\n", 1);
        }
    }
    return told.bytes;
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

/** The one function that answers the table of the contract at `contract`, right below it; NULL for none or several. */
static char *getter_of(const line_list *lines, size_t contract) {
    size_t named = 0;
    for (size_t at = contract + 1; at < lines->count && !is_kind(&lines->items[at], "contract", 1); at++) {
        named += is_kind(&lines->items[at], "answered-by", 1);
    }
    int is_one = named == 1 && is_kind(&lines->items[contract + 1], "answered-by", 2) &&
                 lines->items[contract + 1].count == 2;
    return is_one ? lines->items[contract + 1].items[1] : NULL;
}

/** The contract the table defined at `definition` is said to be copied from, or NULL. */
static char *origin_of(const line_list *lines, size_t definition) {
    int is_copy = definition + 1 < lines->count && is_kind(&lines->items[definition + 1], "of", 2);
    return is_copy ? lines->items[definition + 1].items[1] : NULL;
}

/** What the operation at `at` frees, NULL where it answers something or is no release. */
static char *freed_by(const line_list *lines, size_t at) {
    const text_list *line = &lines->items[at];
    size_t end = at + 1;
    while (end < lines->count && is_kind(&lines->items[end], "parameter", 8)) {
        end++;
    }
    int is_nothing = line->count > 3 && strcmp(line->items[3], "nothing") == 0;
    return is_nothing ? release_described(line->items[2], line + 1, end - at - 1) : NULL;
}

/** The count the text names for the list at `at`, where the same struct has it as a size; else NULL. */
static char *count_told(const line_list *lines, size_t at) {
    const char *wanted = is_kind(&lines->items[at], "member", 7) ? lines->items[at].items[5] : "-";
    size_t first = at;
    while (first > 0 && is_kind(&lines->items[first - 1], "member", 2)) {
        first--;
    }
    for (size_t other = first; other < lines->count && is_kind(&lines->items[other], "member", 2); other++) {
        const text_list *line = &lines->items[other];
        if (line->count > 2 && strcmp(line->items[1], wanted) == 0 && strcmp(line->items[2], "size") == 0) {
            return line->items[1];
        }
    }
    return NULL;
}

/** Appends what the line at `at` offers. `within` tells what the lines before it stand for, and is moved on. */
static void take_contracts_line(const line_list *lines, size_t at, offer *within, offer_set *into) {
    const text_list *line = &lines->items[at];
    offer added = *within;
    if (is_kind(line, "contract", 2)) {
        char *told = lines_told(lines, at);
        *within = (offer){.contract = line->items[1], .place = within->place, .is_asked = 1, .is_described = 1};
        append_offer(into, (offer){.kind = OFFER_CONTRACT, .key = line->items[1], .table = own_table(lines, at),
                                   .revision = line->count == 3 ? line->items[2] : NULL, .lines = told,
                                   .getter = getter_of(lines, at), .place = within->place, .is_asked = 1});
        free(told);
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
        added.frees = freed_by(lines, at);
        append_part(into, added, ".", line->items[2]);
        free(added.frees);
    } else if (is_kind(line, "parameter", 8) && strcmp(line->items[3], "answer") == 0 && into->count > 0) {
        offer *operation = &into->items[into->count - 1];
        char *told = release_told(line->items[7], line);
        char *handed = text_joined(operation->hands_out, told, " ");
        free(told);
        free(operation->hands_out);
        operation->hands_out = handed;
    } else if (is_kind(line, "struct", 3) || is_kind(line, "enum", 3)) {
        within->parent = line->items[2];
        added.kind = OFFER_SHAPE;
        added.parent = NULL;
        added.key = line->items[2];
        append_offer(into, added);
    } else if (is_kind(line, "member", 2) || is_kind(line, "entry", 2)) {
        added.count = count_told(lines, at);
        append_part(into, added, ".", line->items[1]);
    }
}

void offers_of_contracts(const char *bytes, const char *place, offer_set *into) {
    char *file = text_copy(place, strlen(place));
    offer within = {.place = file, .is_asked = 1, .is_described = 1};
    line_list lines = lines_of(bytes);
    for (size_t at = 0; at < lines.count; at++) {
        take_contracts_line(&lines, at, &within, into);
    }
    lines_release(&lines);
    free(file);
}

void offers_of_made_up_contracts(const char *bytes, offer_set *into) {
    offer_set told = {0};
    offers_of_contracts(bytes, "", &told);
    for (size_t at = 0; at < told.count; at++) {
        if (told.items[at].kind == OFFER_CONTRACT) {
            list_append(&into->made_up, told.items[at].key, strlen(told.items[at].key));
        }
    }
    offers_release(&told);
}

const offer *offers_contract_told(const offer_set *offers, const char *id) {
    for (size_t at = 0; at < offers->count; at++) {
        if (offers->items[at].kind == OFFER_CONTRACT && strcmp(offers->items[at].key, id) == 0) {
            return &offers->items[at];
        }
    }
    return NULL;
}

int offers_have_contract(const offer_set *offers, const char *id) {
    return offers_contract_told(offers, id) != NULL || list_holds(&offers->declared, id);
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

/** @implNote A library.json that is no sound JSON serves nothing here, so that its ids count as offered. */
static void take_services(const char *json, offer_set *into) {
    json_value whole = {0};
    const json_value *services = json_read(json, &whole) ? json_member(&whole, "services", JSON_LIST) : NULL;
    for (size_t at = 0; services != NULL && at < services->count; at++) {
        const json_value *id = json_member(&services->items[at], "id", JSON_TEXT);
        const json_value *revision = json_member(&services->items[at], "revision", JSON_NUMBER);
        const char *written = revision == NULL ? "" : revision->written;
        if (id != NULL) {
            list_append(&into->served, id->written, strlen(id->written));
            list_append(&into->served_revisions, written, strlen(written));
        }
    }
    json_release(&whole);
}

static size_t times_held(const text_list *list, const char *item) {
    size_t times = 0;
    for (size_t at = 0; at < list->count; at++) {
        times += strcmp(list->items[at], item) == 0;
    }
    return times;
}

const char *offers_revision_served(const offer_set *offers, const char *id) {
    const char *revision = NULL;
    for (size_t at = 0; at < offers->served.count; at++) {
        const char *stated = offers->served_revisions.items[at];
        if (strcmp(offers->served.items[at], id) != 0) {
            continue;
        }
        if (stated[0] == '\0' || (revision != NULL && strcmp(revision, stated) != 0)) {
            return NULL;
        }
        revision = stated;
    }
    return times_held(&offers->served, id) == times_held(&offers->declared, id) ? revision : NULL;
}

void offers_forget_declared(offer_set *offers, const char *id) {
    text_list declared = {0};
    text_list symbols = {0};
    for (size_t at = 0; at < offers->declared.count; at++) {
        const char *symbol = offers->declared_symbols.items[at];
        int is_forgotten = strcmp(offers->declared.items[at], id) == 0;
        if (!is_forgotten) {
            list_append(&declared, offers->declared.items[at], strlen(offers->declared.items[at]));
        }
        list_append(is_forgotten ? &offers->forgotten_symbols : &symbols, symbol, strlen(symbol));
    }
    list_release(&offers->declared);
    list_release(&offers->declared_symbols);
    offers->declared = declared;
    offers->declared_symbols = symbols;
}

void offers_of_declaration(const char *json, offer_set *into) {
    take_services(json, into);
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
