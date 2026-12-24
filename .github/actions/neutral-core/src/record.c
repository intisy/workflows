#include "record.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char HEADING[] =
    "# What this repo still names, or offers without two users, held by the shared neutral-core check. It only shrinks:\n"
    "# `known <times> <file>` and `open <file> <offered>...` go down with the change that clears them, never up.\n"
    "# What the repo offers anew takes `used <file> <offered> | <one user> | <another that shares nothing with it>`.\n";

void record_append(record *into, entry_kind kind, const char *path, const char *item, const char *answers,
                   size_t times) {
    into->entries = memory_grown(into->entries, into->count + 1, sizeof *into->entries);
    into->entries[into->count++] = (record_entry){kind, text_copy(path, strlen(path)), text_copy(item, strlen(item)),
                                                  text_copy(answers, strlen(answers)), times};
}

void record_release(record *released) {
    for (size_t at = 0; at < released->count; at++) {
        free(released->entries[at].path);
        free(released->entries[at].item);
        free(released->entries[at].answers);
    }
    free(released->entries);
    memset(released, 0, sizeof *released);
}

static int read_known(const text_list *line, record *into) {
    long times = line->count < 3 ? 0 : atol(line->items[1]);
    if (times <= 0) {
        return 0;
    }
    char *path = words_joined(line, 2, line->count, " ");
    int is_new = record_times(into, ENTRY_KNOWN, path, "") == 0;
    record_append(into, ENTRY_KNOWN, path, "", "", (size_t)times);
    free(path);
    return is_new;
}

static int read_open(const text_list *line, record *into) {
    for (size_t at = 2; at < line->count; at++) {
        if (record_times(into, ENTRY_OPEN, line->items[1], line->items[at]) > 0) {
            return 0;
        }
        record_append(into, ENTRY_OPEN, line->items[1], line->items[at], "", 1);
    }
    return line->count > 2;
}

static size_t next_bar(const text_list *line, size_t at) {
    while (at < line->count && strcmp(line->items[at], "|") != 0) {
        at++;
    }
    return at;
}

static int same_ignoring_case(const char *left, const char *right) {
    while (*left != '\0' && tolower((unsigned char)*left) == tolower((unsigned char)*right)) {
        left++;
        right++;
    }
    return *left == *right;
}

static int read_used(const text_list *line, record *into) {
    size_t second = line->count < 4 ? line->count : next_bar(line, 4);
    if (line->count < 4 || strcmp(line->items[3], "|") != 0 || second < 6 || line->count < second + 3 ||
        next_bar(line, second + 1) != line->count) {
        return 0;
    }
    char *one = words_joined(line, 4, second, " ");
    char *another = words_joined(line, second + 1, line->count, " ");
    int are_two = !same_ignoring_case(one, another);
    char *answers = text_joined(one, " | ", another);
    record_append(into, ENTRY_USED, line->items[1], line->items[2], answers, 1);
    free(answers);
    free(another);
    free(one);
    return are_two;
}

static int read_record_line(const text_list *line, record *into) {
    const char *kind = line->items[0];
    if (strcmp(kind, "names") == 0 && line->count == 2) {
        into->names_version = atoi(line->items[1]);
        return into->names_version > 0;
    }
    if (strcmp(kind, "known") == 0) {
        return read_known(line, into);
    }
    if (strcmp(kind, "open") == 0) {
        return read_open(line, into);
    }
    return strcmp(kind, "used") == 0 && read_used(line, into);
}

int record_read(const char *bytes, record *into) {
    int is_sound = 1;
    text_list lines = text_lines(bytes);
    for (size_t at = 0; at < lines.count; at++) {
        text_list line = line_words(lines.items[at]);
        if (line.count > 0 && !read_record_line(&line, into)) {
            fprintf(stderr,
                    RECORD_PATH ":%zu: no line of a record, a second one for the same place, or a `used` without two "
                    "different users of two words or more: `used <file> <offered> | <one> | <another>`\n",
                    at + 1);
            is_sound = 0;
        }
        list_release(&line);
    }
    list_release(&lines);
    return is_sound;
}

size_t record_times(const record *held, entry_kind kind, const char *path, const char *item) {
    for (size_t at = 0; at < held->count; at++) {
        const record_entry *entry = &held->entries[at];
        if (entry->kind == kind && strcmp(entry->path, path) == 0 && strcmp(entry->item, item) == 0) {
            return entry->times;
        }
    }
    return 0;
}

static void write_line_start(text *into, const char *kind, const char *second, const char *third) {
    const char *words[] = {"\n", kind, " ", second, " ", third};
    for (size_t at = 0; at < sizeof words / sizeof words[0]; at++) {
        text_append(into, words[at], strlen(words[at]));
    }
}

static int continues_open(const record *held, size_t at) {
    return at > 0 && held->entries[at].kind == ENTRY_OPEN && held->entries[at - 1].kind == ENTRY_OPEN &&
           strcmp(held->entries[at - 1].path, held->entries[at].path) == 0;
}

static void write_entry(const record *held, size_t at, text *into) {
    const record_entry *entry = &held->entries[at];
    char times[32];
    snprintf(times, sizeof times, "%zu", entry->times);
    if (continues_open(held, at)) {
        text_append(into, " ", 1);
        text_append(into, entry->item, strlen(entry->item));
    } else if (entry->kind == ENTRY_KNOWN) {
        write_line_start(into, "known", times, entry->path);
    } else {
        write_line_start(into, entry->kind == ENTRY_OPEN ? "open" : "used", entry->path, entry->item);
    }
    if (entry->kind == ENTRY_USED) {
        text_append(into, " | ", 3);
        text_append(into, entry->answers, strlen(entry->answers));
    }
}

char *record_written(const record *held) {
    text written = {0};
    char version[32];
    text_append(&written, HEADING, sizeof HEADING - 1);
    snprintf(version, sizeof version, "names %d", held->names_version);
    text_append(&written, version, strlen(version));
    for (size_t at = 0; at < held->count; at++) {
        write_entry(held, at, &written);
    }
    text_append(&written, "\n", 1);
    return written.bytes;
}

char *record_without_places(const char *bytes) {
    text kept = {0};
    text_list lines = text_lines(bytes);
    text_append(&kept, "", 0);
    for (size_t at = 0; at < lines.count; at++) {
        if (!starts_with(lines.items[at], "known ") && !starts_with(lines.items[at], "open ")) {
            text_append(&kept, lines.items[at], strlen(lines.items[at]));
        }
        text_append(&kept, "\n", 1);
    }
    list_release(&lines);
    return kept.bytes;
}
