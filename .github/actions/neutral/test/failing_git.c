#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "failing_git.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "git.h"
#include "text.h"

#define FAILURE "NEUTRAL_TEST_FAILURE"
#define REAL_PATH "NEUTRAL_TEST_PATH"

#if defined(_WIN32)
#include <windows.h>
#include <direct.h>
#include <io.h>
#define make_folder(path) _mkdir(path)
#define make_runnable(path) 0
#define rewind_input() _lseek(0, 0, SEEK_SET)
#define read_input(into, length) _read(0, into, length)
#define BETWEEN_PATHS ";"
#define GIT "git.exe"
#else
#include <sys/stat.h>
#include <unistd.h>
#define make_folder(path) mkdir(path, 0777)
#define make_runnable(path) chmod(path, 0777)
#define rewind_input() lseek(0, 0, SEEK_SET)
#define read_input(into, length) read(0, into, length)
#define BETWEEN_PATHS ":"
#define GIT "git"
#endif

static const char *this_program;
static char *stand_in_folder;
static char *real_path;

static void set_variable(const char *name, const char *value) {
#if defined(_WIN32)
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

static void copy_program(const char *from, const char *to) {
    text bytes = {0};
    FILE *copy = file_read(from, &bytes) == FILE_READ ? fopen(to, "wb") : NULL;
    if (copy == NULL || fwrite(bytes.bytes, 1, bytes.length, copy) != bytes.length || fclose(copy) != 0 || make_runnable(to) != 0) {
        fprintf(stderr, "cannot copy %s\n", from);
        exit(1);
    }
    text_release(&bytes);
}

void failing_git_begin(const char *program, const char *work_folder) {
    this_program = program;
    stand_in_folder = text_joined(work_folder, "/", "failing");
}

void git_fails_at(git_failure failure) {
    if (real_path == NULL) {
        const char *path = getenv("PATH");
        char *stand_in = text_joined(stand_in_folder, "/", GIT);
        real_path = text_copy(path, strlen(path));
        make_folder(stand_in_folder);
        copy_program(this_program, stand_in);
        free(stand_in);
    }
    char written[2] = {(char)('0' + failure), '\0'};
    char *first = text_joined(stand_in_folder, BETWEEN_PATHS, real_path);
    set_variable(REAL_PATH, real_path);
    set_variable(FAILURE, failure == FAILS_NOWHERE ? "" : written);
    set_variable("PATH", failure == FAILS_NOWHERE ? real_path : first);
    free(first);
}

static git_failure wanted_failure(void) {
    const char *written = getenv(FAILURE);
    return written == NULL || *written == '\0' ? FAILS_NOWHERE : (git_failure)(*written - '0');
}

int is_failing_git(void) {
    return wanted_failure() != FAILS_NOWHERE;
}

static int is_asked_for(int argument_count, char **arguments, const char *command) {
    for (int at = 1; at < argument_count; at++) {
        if (strcmp(arguments[at], command) == 0) {
            return 1;
        }
    }
    return 0;
}

/** Whether git is asked for the one file repo.json, of a commit that is named by its id. */
static int is_asked_for_pins_before(void) {
    char asked[128] = "";
    int length = (int)read_input(asked, sizeof asked - 1);
    rewind_input();
    return length > 0 && strncmp(asked, "HEAD:", 5) != 0 && ends_with(asked, ":repo.json\n") && strchr(asked, '\n')[1] == '\0';
}

static int fails_here(int argument_count, char **arguments) {
    return wanted_failure() == FAILS_AT_HISTORIES ? is_asked_for(argument_count, arguments, "log")
                                                  : is_asked_for(argument_count, arguments, "cat-file") && is_asked_for_pins_before();
}

#if defined(_WIN32)
/** @implNote The words go on as they were written, since those of `arguments` have lost their quotes. */
static int real_git(char **arguments) {
    const char *behind = GetCommandLineA();
    int is_quoted = 0;
    (void)arguments;
    for (; *behind != '\0' && (is_quoted || *behind != ' '); behind++) {
        is_quoted ^= *behind == '"';
    }
    char *command = text_joined("git", " ", behind);
    int code = system(command);
    free(command);
    return code;
}
#else
static int real_git(char **arguments) {
    execvp(GIT, arguments);
    return 127;
}
#endif

int failing_git(int argument_count, char **arguments) {
    if (fails_here(argument_count, arguments)) {
        return 128;
    }
    set_variable("PATH", getenv(REAL_PATH));
    set_variable(FAILURE, "");
    return real_git(arguments);
}
