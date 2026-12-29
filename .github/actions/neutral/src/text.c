#include "text.h"

#include <errno.h>
#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#endif

void *memory_grown(void *memory, size_t count, size_t size) {
    void *grown = realloc(memory, count * size);
    if (grown == NULL) {
        fprintf(stderr, "neutral: out of memory\n");
        exit(2);
    }
    return grown;
}

void text_append(text *into, const char *bytes, size_t length) {
    if (into->length + length + 1 > into->capacity) {
        into->capacity = (into->length + length + 1) * 2;
        into->bytes = memory_grown(into->bytes, into->capacity, 1);
    }
    if (length > 0) {
        memcpy(into->bytes + into->length, bytes, length);
    }
    into->length += length;
    into->bytes[into->length] = '\0';
}

void text_release(text *released) {
    free(released->bytes);
    memset(released, 0, sizeof *released);
}

char *text_copy(const char *bytes, size_t length) {
    char *copy = memory_grown(NULL, length + 1, 1);
    memcpy(copy, bytes, length);
    copy[length] = '\0';
    return copy;
}

char *text_joined(const char *first, const char *between, const char *second) {
    text joined = {0};
    text_append(&joined, first, strlen(first));
    text_append(&joined, between, strlen(between));
    text_append(&joined, second, strlen(second));
    return joined.bytes;
}

void list_append(text_list *into, const char *bytes, size_t length) {
    if (into->count == into->capacity) {
        into->capacity = into->capacity * 2 + 8;
        into->items = memory_grown(into->items, into->capacity, sizeof *into->items);
    }
    into->items[into->count++] = text_copy(bytes, length);
}

int list_holds(const text_list *list, const char *item) {
    for (size_t at = 0; at < list->count; at++) {
        if (strcmp(list->items[at], item) == 0) {
            return 1;
        }
    }
    return 0;
}

void list_release(text_list *released) {
    for (size_t at = 0; at < released->count; at++) {
        free(released->items[at]);
    }
    free(released->items);
    memset(released, 0, sizeof *released);
}

text_list line_words(const char *line) {
    text_list words = {0};
    line += strspn(line, " \t\r");
    if (*line == '#') {
        return words;
    }
    while (*line != '\0') {
        size_t length = strcspn(line, " \t\r");
        list_append(&words, line, length);
        line += length;
        line += strspn(line, " \t\r");
    }
    return words;
}

char *words_joined(const text_list *words, size_t first, size_t end, const char *between) {
    text joined = {0};
    text_append(&joined, "", 0);
    for (size_t at = first; at < end; at++) {
        if (at > first) {
            text_append(&joined, between, strlen(between));
        }
        text_append(&joined, words->items[at], strlen(words->items[at]));
    }
    return joined.bytes;
}

text_list text_lines(const char *bytes) {
    text_list lines = {0};
    while (*bytes != '\0') {
        size_t length = strcspn(bytes, "\n");
        size_t shown = length > 0 && bytes[length - 1] == '\r' ? length - 1 : length;
        list_append(&lines, bytes, shown);
        bytes += length;
        bytes += *bytes == '\n';
    }
    return lines;
}

#if defined(_WIN32)
static FILE *opened(const char *path) {
    static const wchar_t ANY_LENGTH[] = L"\\\\?\\";
    wchar_t wide[4096];
    wchar_t whole[4096 + 4];
    wcscpy(whole, ANY_LENGTH);
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, 4096) == 0 ||
        _wfullpath(whole + wcslen(ANY_LENGTH), wide, 4096) == NULL) {
        errno = EINVAL;
        return NULL;
    }
    return _wfopen(whole, L"rb");
}
#else
static FILE *opened(const char *path) {
    return fopen(path, "rb");
}
#endif

file_outcome file_read(const char *path, text *into) {
    char block[65536];
    size_t taken;
    FILE *file = opened(path);
    text_append(into, "", 0);
    if (file == NULL) {
        return errno == ENOENT || errno == ENOTDIR ? FILE_MISSING : FILE_UNREADABLE;
    }
    while ((taken = fread(block, 1, sizeof block, file)) > 0) {
        text_append(into, block, taken);
    }
    int failed = ferror(file);
    fclose(file);
    return failed ? FILE_UNREADABLE : FILE_READ;
}

int is_same_name(const char *one, const char *other) {
    while (*one != '\0' && tolower((unsigned char)*one) == tolower((unsigned char)*other)) {
        one++;
        other++;
    }
    return tolower((unsigned char)*one) == tolower((unsigned char)*other);
}

int is_plain_name(const char *name) {
    size_t length = strspn(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._/-");
    return length > 0 && name[length] == '\0' && name[0] != '-' && name[0] != '/' && strstr(name, "..") == NULL;
}

int is_repo_name(const char *name) {
    const char *slash = strchr(name, '/');
    return is_plain_name(name) && slash != NULL && slash[1] != '\0' && strchr(slash + 1, '/') == NULL;
}

int is_plain_path(const char *path) {
    for (const char *at = path; *at != '\0'; at++) {
        if ((unsigned char)*at <= ' ' || strchr("\"'`\\:*?<>|#+", *at) != NULL) {
            return 0;
        }
    }
    return path[0] != '\0' && path[0] != '/' && path[0] != '-' && strstr(path, "..") == NULL;
}

int text_holds_nul(const text *held) {
    return held->length > 0 && memchr(held->bytes, '\0', held->length) != NULL;
}

int starts_with(const char *whole, const char *start) {
    return strncmp(whole, start, strlen(start)) == 0;
}

int ends_with(const char *whole, const char *end) {
    size_t length = strlen(whole);
    size_t wanted = strlen(end);
    return length >= wanted && strcmp(whole + length - wanted, end) == 0;
}

int is_source_path(const char *path) {
    static const char *const ENDINGS[] = {".c",  ".h",    ".cpp",  ".rs",   ".java",  ".ts",   ".js",  ".mjs", ".lua",
                                          ".sh", ".json", ".toml", ".yml",  ".yaml",  ".cmake", ".md", ".txt", ".gradle", ".contracts", ".zig", ".go"};
    for (size_t at = 0; at < sizeof ENDINGS / sizeof ENDINGS[0]; at++) {
        if (ends_with(path, ENDINGS[at])) {
            return 1;
        }
    }
    return 0;
}
