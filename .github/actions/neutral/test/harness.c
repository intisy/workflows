#include "harness.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "git.h"

#if defined(_WIN32)
#include <direct.h>
#define make_folder(path) _mkdir(path)
#define QUOTED(command) "\"" command "\""
#else
#include <sys/stat.h>
#define make_folder(path) mkdir(path, 0777)
#define QUOTED(command) command
#endif

static const char *checker;
static const char *work_folder;
static int failures;
static int worlds;
static int runs;

void expect(int holds, const char *what) {
    if (!holds) {
        fprintf(stderr, "FAILED: %s\n", what);
        failures++;
    }
}

int failures_counted(void) {
    return failures;
}

void harness_begin(const char *program, const char *folder) {
    checker = program;
    work_folder = folder;
}

char *formatted(const char *format, ...) {
    char written[8192];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(written, sizeof written, format, arguments);
    va_end(arguments);
    return text_copy(written, strlen(written));
}

static void run_or_stop(const char *command) {
    if (system(command) != 0) {
        fprintf(stderr, "cannot run %s\n", command);
        exit(1);
    }
}

void make_folder_for(const char *folder, const char *name) {
    for (const char *slash = strchr(name, '/'); slash != NULL; slash = strchr(slash + 1, '/')) {
        char *part = text_copy(name, (size_t)(slash - name));
        char *path = text_joined(folder, "/", part);
        make_folder(path);
        free(path);
        free(part);
    }
}

void write_to(const char *folder, const char *name, const char *bytes) {
    char *path = text_joined(folder, "/", name);
    make_folder_for(folder, name);
    FILE *file = fopen(path, "wb");
    if (file == NULL || fwrite(bytes, 1, strlen(bytes), file) != strlen(bytes) || fclose(file) != 0) {
        fprintf(stderr, "cannot write %s\n", path);
        exit(1);
    }
    free(path);
}

static void git_in(const char *repository, const char *arguments) {
    char *command = formatted("git -C \"%s\" -c user.name=test -c user.email=test@example.invalid "
                              "-c core.hooksPath=none -c core.autocrlf=false -c commit.gpgsign=false %s",
                              repository, arguments);
    run_or_stop(command);
    free(command);
}

void git(const world *held, const char *arguments) {
    git_in(held->repository, arguments);
}

void put(const world *held, const char *name, const char *bytes) {
    write_to(held->repository, name, bytes);
}

void taken_out(const world *held, const char *name) {
    char *path = text_joined(held->repository, "/", name);
    remove(path);
    free(path);
}

static void commit_in(const char *repository) {
    git_in(repository, "add -A");
    git_in(repository, "commit -q --allow-empty -m change");
}

void commit(const world *held) {
    commit_in(held->repository);
}

void promote(const world *held) {
    commit(held);
    git(held, "update-ref refs/remotes/origin/main HEAD");
}

void write_lists(const world *held, const char *more_names, const char *more_layers) {
    text_list roots = {0};
    git_identities(held->repository, &roots);
    char *layers = formatted("layer low\nlayer core\nlayer high\nrepo low git:1111 other/low\nrepo high git:2222 other/high\n"
                             "repo core %s acme/core core\nfunctions acme/core include/\nlook one\nlook two\n%s",
                             roots.items[0], more_layers);
    char *names = text_joined("core letters acmebot\ncore letters rival\ncore letters helper\nsame acmebot helper\nsame rival\n", "", more_names);
    write_to(held->lists, "layers.txt", layers);
    write_to(held->lists, "names.txt", names);
    free(layers);
    free(names);
    list_release(&roots);
}

world world_begun(void) {
    world held;
    held.folder = formatted("%s/%d", work_folder, ++worlds);
    held.repository = text_joined(held.folder, "/", "repository");
    held.lists = text_joined(held.folder, "/", "lists");
    held.server = text_joined(held.folder, "/", "server");
    held.listing = text_joined("one/old\ttrue\tfalse\ntwo/fork\tfalse\ttrue\n", "", "");
    make_folder(held.folder);
    make_folder(held.repository);
    make_folder(held.lists);
    make_folder(held.server);
    git(&held, "init -q -b development");
    put(&held, "repo.json", "{\"dependencies\": [{\"id\": \"git:1111\"}]}");
    put(&held, "include/core.h", "int core_read(void);\n");
    put(&held, "old.c", "// AcmeBot\n// acmebot\n");
    promote(&held);
    write_lists(&held, "", "");
    return held;
}

void world_end(world *held) {
    free(held->folder);
    free(held->repository);
    free(held->lists);
    free(held->server);
    free(held->listing);
}

static char *user_folder(const world *held, const char *place) {
    return formatted("%s/%s.git", held->server, place);
}

/** @implNote A git server hands out a part of a repo only when told so, as GitHub is. */
static void begin_user(world *held, const char *place) {
    char *folder = user_folder(held, place);
    char *inside = text_joined(place, ".git", "/");
    char *config = text_joined(folder, "/.git/", "config");
    text settings = {0};
    make_folder_for(held->server, inside);
    git_in(folder, "init -q -b development");
    file_read(config, &settings);
    char *more = text_joined(settings.bytes, "", "[uploadpack]\n\tallowFilter = true\n\tallowAnySHA1InWant = true\n");
    write_to(folder, ".git/config", more);
    char *listing = formatted("%s%s\tfalse\tfalse\n", held->listing, place);
    free(held->listing);
    held->listing = listing;
    free(more);
    text_release(&settings);
    free(config);
    free(inside);
    free(folder);
}

void user_put(world *held, const char *place, const char *name, const char *bytes) {
    char *line = text_joined(place, "\t", "");
    if (strstr(held->listing, line) == NULL) {
        begin_user(held, place);
    }
    char *folder = user_folder(held, place);
    write_to(folder, name, bytes);
    commit_in(folder);
    free(folder);
    free(line);
}

void user_git(const world *held, const char *place, const char *arguments) {
    char *folder = user_folder(held, place);
    git_in(folder, arguments);
    free(folder);
}

void user_says(world *held, const char *place, const char *lines) {
    user_put(held, place, ".github/uses.txt", lines);
}

void two_users_of(world *held, const char *used, const char *bytes) {
    char *one = formatted("serves acmebot\nused %s use.c\n", used);
    char *other = formatted("serves rival\nused %s use.c\n", used);
    user_put(held, "one/loader", "use.c", bytes);
    user_put(held, "two/chat", "use.c", bytes);
    user_says(held, "one/loader", one);
    user_says(held, "two/chat", other);
    free(one);
    free(other);
}

void core_served(const world *held) {
    char *folder = user_folder(held, "acme/core");
    make_folder_for(held->server, "acme/");
    char *clone = formatted("clone -q --bare . \"%s\"", folder);
    git(held, clone);
    git_in(folder, "update-ref refs/heads/main refs/heads/development");
    git_in(folder, "symbolic-ref HEAD refs/heads/main");
    free(clone);
    free(folder);
}

static char *said_by(const world *held, const char *arguments, int *is_green) {
    text said = {0};
    char *output = text_joined(held->folder, "/", "said.txt");
    char *command = formatted(QUOTED("\"%s\" %s > \"%s\" 2>&1"), checker, arguments, output);
    *is_green = system(command) == 0;
    file_read(output, &said);
    char *words = text_copy(said.bytes, said.length);
    text_release(&said);
    free(command);
    free(output);
    return words;
}

static void expect_said(int is_as_wanted, const char *said, const char *what) {
    expect(is_as_wanted, what);
    if (!is_as_wanted) {
        fprintf(stderr, "it said:\n%s", said);
    }
}

void ran(const world *held, const char *arguments, const char *wanted, const char *what) {
    int is_green = 0;
    char *said = said_by(held, arguments, &is_green);
    expect_said(wanted == NULL ? is_green : !is_green && strstr(said, wanted) != NULL, said, what);
    free(said);
}

void ran_saying(const world *held, const char *arguments, const char *wanted, int is_said, const char *what) {
    int is_green = 0;
    char *said = said_by(held, arguments, &is_green);
    expect_said(is_green && (strstr(said, wanted) != NULL) == is_said, said, what);
    free(said);
}

/** What every command ends with: the listing, the server and a new folder to fetch the users to. */
static char *places(const world *held) {
    write_to(held->folder, "listing.txt", held->listing);
    return formatted("\"%s/listing.txt\" \"file://%s%s\" \"%s/run%d\"", held->folder, held->server[0] == '/' ? "" : "/", held->server,
                     held->folder, ++runs);
}

static char *check_of(const world *held, const char *mode) {
    char *where = places(held);
    char *arguments = formatted("check \"%s\" \"%s\" %s %s", held->repository, held->lists, where, mode);
    free(where);
    return arguments;
}

void judged(const world *held, const char *wanted, const char *what) {
    char *arguments = check_of(held, "");
    ran(held, arguments, wanted, what);
    free(arguments);
}

void judged_strictly(const world *held, const char *wanted, const char *what) {
    char *arguments = check_of(held, "--main");
    ran(held, arguments, wanted, what);
    free(arguments);
}

void judged_saying(const world *held, const char *said, const char *what) {
    char *arguments = check_of(held, "");
    ran_saying(held, arguments, said, 1, what);
    free(arguments);
}

char *daily(const world *held, const char *command, const char *more) {
    char *where = places(held);
    char *arguments = formatted("%s \"%s\" %s %s", command, held->lists, where, more);
    free(where);
    return arguments;
}
