#include "version.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#define DIGITS "0123456789"
#define BLANKS " \t"

static size_t number_length(const char *bytes) {
    size_t length = strspn(bytes, DIGITS ".");
    size_t joined = strspn(bytes + length, "-+_ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz");
    return joined == 0 ? length : 0;
}

int version_read(const char *written, version *into) {
    for (size_t part = 0; part < 3; part++) {
        size_t length = strspn(written, DIGITS);
        errno = 0;
        into->parts[part] = strtoul(written, NULL, 10);
        int is_number = length == 1 || (length > 1 && written[0] != '0');
        if (!is_number || errno != 0 || written[length] != (part < 2 ? '.' : '\0')) {
            return 0;
        }
        written += length + 1;
    }
    return 1;
}

int version_compared(const version *first, const version *second) {
    for (size_t part = 0; part < 3; part++) {
        if (first->parts[part] != second->parts[part]) {
            return first->parts[part] < second->parts[part] ? -1 : 1;
        }
    }
    return 0;
}

number_outcome number_find(const char *bytes, const char *before, number_place *into) {
    size_t found = 0;
    for (const char *line = bytes; line != NULL; line = strchr(line, '\n')) {
        line += *line == '\n';
        const char *start = line + strspn(line, BLANKS);
        if (strncmp(start, before, strlen(before)) != 0) {
            continue;
        }
        start += strlen(before);
        start += strspn(start, BLANKS);
        start += *start == '"';
        size_t length = number_length(start);
        if (length > 0) {
            into->at = (size_t)(start - bytes);
            into->length = length;
            found++;
        }
    }
    return found == 0 ? NUMBER_MISSING : found == 1 ? NUMBER_FOUND : NUMBER_TWICE;
}
