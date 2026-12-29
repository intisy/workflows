#include "names.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "say.h"

#define BINARY_PROBE_BYTES 8192

typedef struct {
    size_t start;
    size_t end;
    size_t line;
    int is_in_hash;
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

static void append_word(word_list *into, word appended) {
    if (into->count == into->capacity) {
        into->capacity = into->capacity * 2 + 64;
        into->items = memory_grown(into->items, into->capacity, sizeof *into->items);
    }
    into->items[into->count++] = appended;
}

/** The end of a hash as lock files and pins write it, `sha512-` and its letters; the start when none begins there. */
static size_t hash_end(const char *bytes, size_t at) {
    size_t start = at;
    if (strncmp(bytes + at, "sha256-", 7) != 0 && strncmp(bytes + at, "sha384-", 7) != 0 &&
        strncmp(bytes + at, "sha512-", 7) != 0) {
        return start;
    }
    at += 7;
    while (isalnum((unsigned char)bytes[at]) || bytes[at] == '+' || bytes[at] == '/') {
        at++;
    }
    return at - start > 40 ? at : start;
}

static word_list words_of(const char *bytes) {
    word_list words = {0};
    size_t line = 1;
    size_t hash = 0;
    for (size_t at = 0; bytes[at] != '\0';) {
        hash = at >= hash ? hash_end(bytes, at) : hash;
        if (is_lower(bytes[at]) || is_upper(bytes[at]) || is_digit(bytes[at])) {
            size_t end = word_end(bytes, at);
            append_word(&words, (word){at, end, line, at < hash});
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
    size_t compared = strcspn(wanted, "*");
    int is_long_enough = wanted[compared] == '*' ? length >= compared : length == compared;
    return is_long_enough && same_letters(bytes + held->start, wanted, compared);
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

static int is_an_excuse(const char *bytes, const word *beside, const name *found) {
    for (size_t at = 0; at < found->excuses.count; at++) {
        if (word_is(bytes, beside, found->excuses.items[at])) {
            return 1;
        }
    }
    return 0;
}

static void append_hit(hit_list *into, size_t line, size_t found) {
    if (into->count == into->capacity) {
        into->capacity = into->capacity * 2 + 16;
        into->items = memory_grown(into->items, into->capacity, sizeof *into->items);
    }
    into->items[into->count++] = (name_hit){line, found};
}

static int is_excused(const char *bytes, const word_list *words, const name *found, size_t first, size_t end) {
    return (first > 0 && is_an_excuse(bytes, &words->items[first - 1], found)) ||
           (end < words->count && is_an_excuse(bytes, &words->items[end], found));
}

static void find_words(const name_list *names, size_t found, const char *bytes, const word_list *words,
                       hit_list *into) {
    const name *wanted = &names->items[found];
    for (size_t at = 0; at < words->count; at++) {
        if (!words->items[at].is_in_hash && parts_stand_at(bytes, words, at, &wanted->parts) &&
            !is_excused(bytes, words, wanted, at, at + wanted->parts.count)) {
            append_hit(into, words->items[at].line, found);
        }
    }
}

/** `Open AI` is a name and `an open AI model` is none, so a blank joins only what goes on with a capital. */
static int is_joint(const char *text, const char *start) {
    return *text == '_' || *text == '-' || (*text == ' ' && is_upper(*start) && is_upper(text[1]));
}

static int is_hump(const char *text) {
    return is_upper(*text) && is_lower(text[-1]);
}

static int is_letter_or_digit(char character) {
    return is_lower(character) || is_upper(character) || is_digit(character);
}

/**
 * Whether the word before `text` goes on there. A version (`v4`) is no part of it. Of capitals only a last single one
 * is, as in `OPEN_AIR`, since more of them after a name in capitals are mostly a word of their own (`OPEN_AIKEY`).
 */
static int goes_on(const char *text, int is_capitals) {
    if (is_lower(*text)) {
        return !(*text == 'v' && is_digit(text[1]));
    }
    return is_capitals && is_upper(*text) && !is_letter_or_digit(text[1]);
}

/**
 * How long the name stands at `text`, or 0. A `-` in the name is any joint or none. Where the text has a joint or a
 * capital inside of the name, the name has to end with a word too: `open_ai` is one, `open_air` is none.
 */
static size_t letters_at(const char *text, const char *wanted) {
    size_t at = 0;
    int is_apart = 0;
    int is_capitals = 1;
    for (size_t letter = 0; wanted[letter] != '\0'; letter++) {
        int is_joined = at > 0 && is_joint(text + at, text);
        if (wanted[letter] == '-') {
            at += is_joined;
            continue;
        }
        if (is_joined && *wanted != '"' && tolower((unsigned char)text[at]) != wanted[letter]) {
            is_apart = 1;
            at++;
        }
        if (tolower((unsigned char)text[at]) != wanted[letter]) {
            return 0;
        }
        is_apart = is_apart || (at > 0 && is_hump(text + at));
        is_capitals = is_capitals && !is_lower(text[at]);
        at++;
    }
    return is_apart && goes_on(text + at, is_capitals) ? 0 : at;
}

static size_t word_from(const word_list *words, size_t position) {
    size_t low = 0;
    size_t high = words->count;
    while (low < high) {
        size_t middle = low + (high - low) / 2;
        if (words->items[middle].end <= position) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    return low;
}

static void find_letters(const name_list *names, size_t found, const char *bytes, size_t length,
                         const word_list *words, hit_list *into) {
    const name *wanted = &names->items[found];
    size_t line = 1;
    for (size_t at = 0; at < length; at++) {
        size_t held = tolower((unsigned char)bytes[at]) == wanted->shown[0] ? letters_at(bytes + at, wanted->shown) : 0;
        if (held > 0 &&
            !is_excused(bytes, words, wanted, word_from(words, at), word_from(words, at + held - 1) + 1)) {
            append_hit(into, line, found);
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

static int is_lock_file(const char *path) {
    return ends_with(path, "package-lock.json") || ends_with(path, ".lock");
}

void names_find(const name_list *names, size_t layer, const char *path, const char *bytes, size_t length,
                hit_list *into) {
    size_t kept;
    int is_binary = memchr(bytes, '\0', length < BINARY_PROBE_BYTES ? length : BINARY_PROBE_BYTES) != NULL;
    int has_words = !is_lock_file(path) && (!is_binary || is_source_path(path));
    char *text = without_nul_bytes(bytes, length, &kept);
    word_list words = words_of(text);
    for (size_t at = 0; at < names->count; at++) {
        int is_wanted = layer == VENDORS_ALONE ? !names->items[at].is_layer : layer <= names->items[at].highest_layer;
        if (!is_wanted) {
            continue;
        }
        if (!names->items[at].is_words) {
            find_letters(names, at, text, kept, &words, into);
        } else if (has_words) {
            find_words(names, at, text, &words, into);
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

static int is_lowercase(const char *shown) {
    for (; *shown != '\0'; shown++) {
        if (is_upper(*shown)) {
            return 0;
        }
    }
    return 1;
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
    into->is_layer = list_holds(layers, into->shown);
    if (!is_lowercase(into->shown)) {
        return 0;
    }
    for (size_t at = 2; at < end; at++) {
        list_append(&into->parts, line->items[at], strlen(line->items[at]));
    }
    for (size_t at = end + 1; at < line->count; at++) {
        list_append(&into->excuses, line->items[at], strlen(line->items[at]));
    }
    return 1;
}

static int read_name_line(const text_list *line, const text_list *layers, name_list *into) {
    into->items = memory_grown(into->items, into->count + 1, sizeof *into->items);
    memset(&into->items[into->count], 0, sizeof *into->items);
    return name_from(line, layers, &into->items[into->count]) && ++into->count > 0;
}

static int is_told_by(const char *shown, const char *written) {
    while (*shown != '\0' && (*shown == *written || (*shown == ' ' && *written == '-'))) {
        shown++;
        written++;
    }
    return *shown == '\0' && *written == '\0';
}

size_t names_application(const name_list *names, const char *written) {
    size_t at = names_place(names, written);
    return at < names->count && names->items[at].is_application ? at : names->count;
}

char *names_applications(const name_list *names) {
    text_list shown = {0};
    for (size_t at = 0; at < names->count; at++) {
        if (names->items[at].is_application) {
            list_append(&shown, names->items[at].shown, strlen(names->items[at].shown));
        }
    }
    char *joined = words_joined(&shown, 0, shown.count, ", ");
    list_release(&shown);
    return joined;
}

size_t names_place(const name_list *names, const char *written) {
    size_t at = 0;
    while (at < names->count && (names->items[at].is_layer || !is_told_by(names->items[at].shown, written))) {
        at++;
    }
    return at;
}

static int is_same_line(const text_list *line) {
    return strcmp(line->items[0], "same") == 0;
}

/** Reads `same <application> [<name>...]`, each a name of the list that no such line holds yet. */
static int read_meaning(const text_list *line, name_list *into) {
    size_t first = line->count < 2 ? into->count : names_place(into, line->items[1]);
    int is_sound = first < into->count;
    for (size_t at = 1; at < line->count && is_sound; at++) {
        size_t place = names_place(into, line->items[at]);
        is_sound = place < into->count && !into->items[place].is_joined;
        if (is_sound) {
            into->items[place].is_joined = 1;
            into->items[place].is_application = place == first;
            into->items[place].meaning = first;
        }
    }
    return is_sound;
}

static int read_meanings(const char *path, const text_list *lines, name_list *into) {
    int is_sound = 1;
    for (size_t at = 0; at < into->count; at++) {
        into->items[at].meaning = at;
    }
    for (size_t at = 0; at < lines->count; at++) {
        text_list line = line_words(lines->items[at]);
        if (line.count > 0 && is_same_line(&line) && !read_meaning(&line, into)) {
            say("%s:%zu: not `same <application> [<name>...]`, each a name of this list, none that of a layer and none told twice", path, at + 1);
            is_sound = 0;
        }
        list_release(&line);
    }
    return is_sound;
}

int names_read(const char *path, const text_list *layers, name_list *into) {
    text held = {0};
    int is_sound = file_read(path, &held) == FILE_READ;
    if (!is_sound) {
        say("%s cannot be read", path);
    }
    if (is_sound && text_holds_nul(&held)) {
        say("%s: holds a NUL byte, behind which nobody would read it", path);
        is_sound = 0;
    }
    text_list lines = text_lines(held.bytes);
    for (size_t at = 0; at < lines.count; at++) {
        text_list line = line_words(lines.items[at]);
        if (line.count > 0 && !is_same_line(&line) && !read_name_line(&line, layers, into)) {
            say("%s:%zu: not `<layer> letters|words <name> [unless <word>...]` in small letters", path, at + 1);
            is_sound = 0;
        }
        list_release(&line);
    }
    if (is_sound && into->count == 0) {
        say("%s: names nothing, so nothing would be checked", path);
        is_sound = 0;
    }
    is_sound = is_sound && read_meanings(path, &lines, into);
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
