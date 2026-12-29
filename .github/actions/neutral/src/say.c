#include "say.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *formatted(const char *format, va_list arguments) {
    va_list again;
    va_copy(again, arguments);
    int length = vsnprintf(NULL, 0, format, arguments);
    size_t size = length < 0 ? 1 : (size_t)length + 1;
    char *written = memory_grown(NULL, size, 1);
    written[0] = '\0';
    vsnprintf(written, size, format, again);
    va_end(again);
    return written;
}

void say_cleaned(char *line) {
    for (char *at = line; *at != '\0'; at++) {
        int is_command = strncmp(at, "##[", 3) == 0;
        *at = (unsigned char)*at < ' ' || is_command ? '?' : *at;
    }
}

static void write_line(FILE *into, char *line) {
    say_cleaned(line);
    fprintf(into, "neutral: %s\n", line);
    fflush(into);
    free(line);
}

void say(const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    write_line(stderr, formatted(format, arguments));
    va_end(arguments);
}

void tell(const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    write_line(stdout, formatted(format, arguments));
    va_end(arguments);
}

char *text_formatted(const char *format, ...) {
    va_list arguments;
    va_start(arguments, format);
    char *written = formatted(format, arguments);
    va_end(arguments);
    return written;
}
