#include "names.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define EXCUSE_LINES 2
#define BINARY_PROBE_BYTES 8192

typedef struct {
    size_t start;
    size_t end;
    size_t line;
} word;

typedef struct {
    word *items;
    size_t count;
    size_t capacity;
} word_list;

static int is_lower(char character) {
    return islower((unsigned char)character) != 0;
}

static int is_upper(char character) {
    return isupper((unsigned char)character) != 0;
}

static int is_digit(char character) {
    return isdigit((unsigned char)character) != 0;
}

static size_t word_end(const char *bytes, size_t at) {
    size_t start = at;
    if (is_digit(bytes[at])) {
        while (is_digit(bytes[at])) {
            at++;
        }
        return at;
    }
    while (is_upper(bytes[at])) {
        at++;
    }
    if (at - start > 1 && is_lower(bytes[at])) {
        return at - 1;
    }
    while (is_lower(bytes[at])) {
        at++;
    }
    return at;
}

static void append_word(word_list *into, size_t start, size_t end, size_t line) {
    if (into->count == into->capacity) {
        into->capacity = into->capacity * 2 + 64;
        into->items = memory_grown(into->items, into->capacity, sizeof *into->items);
    }
    into->items[into->count++] = (word){start, end, line};
}

static word_list words_of(const char *bytes) {
    word_list words = {0};
    size_t line = 1;
    for (size_t at = 0; bytes[at] != '\0';) {
        if (is_lower(bytes[at]) || is_upper(bytes[at]) || is_digit(bytes[at])) {
            size_t end = word_end(bytes, at);
            append_word(&words, at, end, line);
            at = end;
        } else {
            line += bytes[at] == '\n';
            at++;
        }
    }
    return words;
}

static int same_letters(const char *left, const char *right, size_t length) {
    for (size_t at = 0; at < length; at++) {
        if (tolower((unsigned char)left[at]) != tolower((unsigned char)right[at])) {
            return 0;
        }
    }
    return 1;
}

static int word_is(const char *bytes, const word *held, const char *wanted) {
    size_t length = held->end - held->start;
    return length == strlen(wanted) && same_letters(bytes + held->start, wanted, length);
}

/** Two words belong together when nothing or one sign other than a line end stands between them. */
static int is_joined(const char *bytes, const word *first, const word *second) {
    size_t gap = second->start - first->end;
    return gap == 0 || (gap == 1 && bytes[first->end] != '\n');
}

static int parts_stand_at(const char *bytes, const word_list *words, size_t at, const text_list *parts) {
    if (at + parts->count > words->count) {
        return 0;
    }
    for (size_t part = 0; part < parts->count; part++) {
        if (!word_is(bytes, &words->items[at + part], parts->items[part]) ||
            (part > 0 && !is_joined(bytes, &words->items[at + part - 1], &words->items[at + part]))) {
            return 0;
        }
    }
    return 1;
}

static int is_excused(const char *bytes, const word_list *words, const name *found, size_t line) {
    for (size_t at = 0; found->excuses.count > 0 && at < words->count; at++) {
        const word *near = &words->items[at];
        if (near->line > line + EXCUSE_LINES) {
            return 0;
        }
        for (size_t excuse = 0; near->line + EXCUSE_LINES >= line && excuse < found->excuses.count; excuse++) {
            if (word_is(bytes, near, found->excuses.items[excuse])) {
                return 1;
            }
        }
    }
    return 0;
}

static void append_hit(hit_list *into, size_t line, const char *shown) {
    if (into->count == into->capacity) {
        into->capacity = into->capacity * 2 + 16;
        into->items = memory_grown(into->items, into->capacity, sizeof *into->items);
    }
    into->items[into->count++] = (name_hit){line, shown};
}

static void find_words(const name *wanted, const char *bytes, const word_list *words, hit_list *into) {
    for (size_t at = 0; at < words->count; at++) {
        size_t line = words->items[at].line;
        if (parts_stand_at(bytes, words, at, &wanted->parts) && !is_excused(bytes, words, wanted, line)) {
            append_hit(into, line, wanted->shown);
        }
    }
}

static void find_letters(const name *wanted, const char *bytes, size_t length, const word_list *words,
                         hit_list *into) {
    size_t line = 1;
    size_t wanted_length = strlen(wanted->shown);
    for (size_t at = 0; at + wanted_length <= length; at++) {
        if (same_letters(bytes + at, wanted->shown, wanted_length) && !is_excused(bytes, words, wanted, line)) {
            append_hit(into, line, wanted->shown);
        }
        line += bytes[at] == '\n';
    }
}

static char *without_nul_bytes(const char *bytes, size_t length, size_t *kept) {
    char *text = memory_grown(NULL, length + 1, 1);
    *kept = 0;
    for (size_t at = 0; at < length; at++) {
        if (bytes[at] != '\0') {
            text[(*kept)++] = bytes[at];
        }
    }
    text[*kept] = '\0';
    return text;
}

void names_find(const name_list *names, size_t layer, const char *bytes, size_t length, hit_list *into) {
    size_t kept;
    int is_binary = memchr(bytes, '\0', length < BINARY_PROBE_BYTES ? length : BINARY_PROBE_BYTES) != NULL;
    char *text = without_nul_bytes(bytes, length, &kept);
    word_list words = words_of(text);
    for (size_t at = 0; at < names->count; at++) {
        const name *wanted = &names->items[at];
        if (layer > wanted->highest_layer) {
            continue;
        }
        if (!wanted->is_words) {
            find_letters(wanted, text, kept, &words, into);
        } else if (!is_binary) {
            find_words(wanted, text, &words, into);
        }
    }
    free(words.items);
    free(text);
}

void hits_release(hit_list *released) {
    free(released->items);
    memset(released, 0, sizeof *released);
}

static size_t position_of(const text_list *list, const char *item) {
    size_t at = 0;
    while (at < list->count && strcmp(list->items[at], item) != 0) {
        at++;
    }
    return at;
}

static int name_from(const text_list *line, const text_list *layers, name *into) {
    size_t end = position_of(line, "unless");
    size_t layer = line->count == 0 ? layers->count : position_of(layers, line->items[0]);
    if (line->count < 3 || layer == layers->count || end < 3) {
        return 0;
    }
    int is_words = strcmp(line->items[1], "words") == 0;
    if (!is_words && (strcmp(line->items[1], "letters") != 0 || end != 3)) {
        return 0;
    }
    into->highest_layer = layer;
    into->is_words = is_words;
    into->shown = words_joined(line, 2, end, " ");
    for (size_t at = 2; at < end; at++) {
        list_append(&into->parts, line->items[at], strlen(line->items[at]));
    }
    for (size_t at = end + 1; at < line->count; at++) {
        list_append(&into->excuses, line->items[at], strlen(line->items[at]));
    }
    return 1;
}

static int read_name_line(const text_list *line, const text_list *layers, name_list *into) {
    if (line->count == 2 && strcmp(line->items[0], "version") == 0) {
        into->version = atoi(line->items[1]);
        return into->version > 0;
    }
    into->items = memory_grown(into->items, into->count + 1, sizeof *into->items);
    memset(&into->items[into->count], 0, sizeof *into->items);
    return name_from(line, layers, &into->items[into->count]) && ++into->count > 0;
}

int names_read(const char *path, const text_list *layers, name_list *into) {
    text held = {0};
    int is_sound = file_read(path, &held) == FILE_READ;
    text_list lines = text_lines(held.bytes);
    for (size_t at = 0; at < lines.count; at++) {
        text_list line = line_words(lines.items[at]);
        if (line.count > 0 && !read_name_line(&line, layers, into)) {
            fprintf(stderr, "%s:%zu: not `<layer> letters|words <name> [unless <word>...]`\n", path, at + 1);
            is_sound = 0;
        }
        list_release(&line);
    }
    if (is_sound && (into->version == 0 || into->count == 0)) {
        fprintf(stderr, "%s: names nothing or states no version, so nothing would be checked\n", path);
        is_sound = 0;
    }
    list_release(&lines);
    text_release(&held);
    return is_sound;
}

void names_release(name_list *released) {
    for (size_t at = 0; at < released->count; at++) {
        free(released->items[at].shown);
        list_release(&released->items[at].parts);
        list_release(&released->items[at].excuses);
    }
    free(released->items);
    memset(released, 0, sizeof *released);
}
