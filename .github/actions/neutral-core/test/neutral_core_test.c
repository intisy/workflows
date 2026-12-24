#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "git.h"
#include "layers.h"
#include "names.h"
#include "offers.h"
#include "record.h"
#include "text.h"

#if defined(_WIN32)
#include <direct.h>
#define make_folder(path) _mkdir(path)
#else
#include <sys/stat.h>
#define make_folder(path) mkdir(path, 0777)
#endif

static const char *checker;
static const char *data_folder;
static const char *work_folder;
static int failures;
static int worlds;

static void expect(int holds, const char *what) {
    if (!holds) {
        fprintf(stderr, "FAILED: %s\n", what);
        failures++;
    }
}

/* The shipped list, on single lines. */

static name_list shipped_names(layer_map *layers) {
    name_list names = {0};
    char *layers_path = text_joined(data_folder, "/", "layers.txt");
    char *names_path = text_joined(data_folder, "/", "names.txt");
    if (!layers_read(layers_path, layers) || !names_read(names_path, &layers->names, &names)) {
        fprintf(stderr, "the shipped lists cannot be read\n");
        exit(1);
    }
    free(layers_path);
    free(names_path);
    return names;
}

static size_t layer_of(const layer_map *layers, const char *wanted) {
    size_t at = 0;
    while (at < layers->names.count && strcmp(layers->names.items[at], wanted) != 0) {
        at++;
    }
    return at;
}

static size_t hits_in(const name_list *names, size_t layer, const char *bytes, size_t length) {
    hit_list hits = {0};
    names_find(names, layer, bytes, length, &hits);
    size_t count = hits.count;
    hits_release(&hits);
    return count;
}

static void finds_names_in_every_spelling(const name_list *names, size_t layer) {
    const char *const named[] = {
        "/* as Claude Code wants it */", "CLAUDE_CONFIG_DIR", "myclaudehelper", "OpenAIFormat",  "open anthropic.h",
        "toGptModel()",                  "gpt-4o",            "GPT4",           "gemini_format", "GeminiReply",
        "a GEMINI key",                  "\"opus\", 3",       "cursor-agent",   "CursorIde",     "x.ai",
        "\"cache_control\"",             "/v1/messages",      "llama.cpp",      "config-ledger",
    };
    for (size_t at = 0; at < sizeof named / sizeof named[0]; at++) {
        expect(hits_in(names, layer, named[at], strlen(named[at])) > 0, named[at]);
    }
}

static void leaves_ordinary_words(const name_list *names, size_t layer) {
    const char *const ordinary[] = {
        "move the cursor to the editor's end",
        "cursor, identifier",
        "TAURUS,\nGEMINI,\nCANCER,",
        "the zodiac sign Gemini",
        "opus_encode(encoder, pcm)",
        "a GPT partition on the disk",
        "Claude Shannon's entropy",
        "openCloseAll",
        "max AI-free text",
        "a haiku has three lines of syllables",
        "coherent, grouped, maximal",
    };
    for (size_t at = 0; at < sizeof ordinary / sizeof ordinary[0]; at++) {
        expect(hits_in(names, layer, ordinary[at], strlen(ordinary[at])) == 0, ordinary[at]);
    }
}

static void reads_wide_text_and_no_words_in_binaries(const name_list *names, size_t layer) {
    static const char wide[] = {'C', 0, 'l', 0, 'a', 0, 'u', 0, 'd', 0, 'e', 0};
    static const char binary[] = {0, 1, 'g', 'p', 't', 2};
    expect(hits_in(names, layer, wide, sizeof wide) == 1, "a name in a text of two bytes a letter");
    expect(hits_in(names, layer, binary, sizeof binary) == 0, "three letters in a binary are no name");
}

static void names_a_layer_only_below_it(const name_list *names, const layer_map *layers) {
    const char *line = "forebay and spisor";
    expect(hits_in(names, layer_of(layers, "weivel"), line, strlen(line)) == 2, "weivel names neither");
    expect(hits_in(names, layer_of(layers, "spisor"), line, strlen(line)) == 1, "spisor names itself, not forebay");
    expect(hits_in(names, layer_of(layers, "forebay"), line, strlen(line)) == 0, "forebay names both");
}

static void reads_what_is_offered(void) {
    text_list offered = {0};
    offers_of_header("#define CALL(x) f(x);\n/* old(int); */\ntypedef struct t {\n  int (*read)(void *c, int (*each)(int));\n"
                     "  void (* const close)(void);\n  int size;\n} t;\nAPI const void *t_of(void);\n"
                     "static int body(void) { return 1; }\n",
                     &offered);
    expect(offered.count == 3 && list_holds(&offered, "read") && list_holds(&offered, "each") &&
               list_holds(&offered, "t_of"),
           "a header offers its prototypes and function pointers");
    list_release(&offered);
    offers_of_reader("#include \"some.h\"\n// \"gone\"\nget(x, \"tierModel\"); say(\"not a member\"); get(x, \"Big\");",
                     &offered);
    expect(offered.count == 1 && list_holds(&offered, "tierModel"), "a reader's members are its one word literals");
    list_release(&offered);
}

/* Whole checkouts, judged by the program itself with a list of its own. */

typedef struct {
    char *folder;
    char *repository;
    char *lists;
} world;

static void run_or_stop(const char *command) {
    if (system(command) != 0) {
        fprintf(stderr, "cannot run %s\n", command);
        exit(1);
    }
}

static char *formatted(const char *format, ...) {
    char written[4096];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(written, sizeof written, format, arguments);
    va_end(arguments);
    return text_copy(written, strlen(written));
}

static void git(const world *held, const char *arguments) {
    char *command = formatted("git -C \"%s\" -c user.name=test -c user.email=test@example.invalid "
                              "-c core.hooksPath=none -c core.autocrlf=false -c commit.gpgsign=false %s",
                              held->repository, arguments);
    run_or_stop(command);
    free(command);
}

static void write_to(const char *folder, const char *name, const char *bytes) {
    char *path = text_joined(folder, "/", name);
    FILE *file = fopen(path, "wb");
    if (file == NULL || fwrite(bytes, 1, strlen(bytes), file) != strlen(bytes) || fclose(file) != 0) {
        fprintf(stderr, "cannot write %s\n", path);
        exit(1);
    }
    free(path);
}

static void put(const world *held, const char *name, const char *bytes) {
    write_to(held->repository, name, bytes);
}

static void commit(const world *held) {
    git(held, "add -A");
    git(held, "commit -q --allow-empty -m change");
}

static const char WIRED[] =
    "jobs:\n  neutral:\n    uses: x/y/.github/workflows/neutral-core.yml@abc\n    with:\n      commit: abc\n"
    "  promote:\n    needs: [test, neutral]\n";

static void write_lists(const world *held, int version) {
    text_list roots = {0};
    git_identities(held->repository, &roots);
    char *layers = formatted("layer low\nlayer core\nlayer high\nrepo low git:1111 other/low\n"
                             "repo high git:2222 other/high\nrepo core %s acme/core core\nfunctions acme/core include/\n",
                             roots.items[0]);
    char *names = formatted("version %d\ncore letters acmebot\n%s", version, version > 1 ? "core words zed\n" : "");
    write_to(held->lists, "layers.txt", layers);
    write_to(held->lists, "names.txt", names);
    free(layers);
    free(names);
    list_release(&roots);
}

/** A checkout with one place known, one function offered and its first record committed. */
static world world_begun(void) {
    world held;
    held.folder = formatted("%s/%d", work_folder, ++worlds);
    held.repository = text_joined(held.folder, "/", "repository");
    held.lists = text_joined(held.folder, "/", "lists");
    make_folder(held.folder);
    make_folder(held.repository);
    make_folder(held.lists);
    git(&held, "init -q -b development");
    const char *folders[] = {"include", ".github", ".github/workflows"};
    for (size_t at = 0; at < sizeof folders / sizeof folders[0]; at++) {
        char *folder = text_joined(held.repository, "/", folders[at]);
        make_folder(folder);
        free(folder);
    }
    put(&held, ".github/workflows/test.yml", WIRED);
    put(&held, "repo.json", "{\"dependencies\": [{\"id\": \"git:1111\"}]}");
    put(&held, "include/core.h", "int core_read(void);\n");
    put(&held, "old.c", "// AcmeBot\n// acmebot\n");
    commit(&held);
    write_lists(&held, 1);
    put(&held, RECORD_PATH, "names 1\nknown 2 old.c\nopen include/core.h core_read\n");
    commit(&held);
    return held;
}

static void world_end(world *held) {
    free(held->folder);
    free(held->repository);
    free(held->lists);
}

/** Runs the check and expects its exit code to be 0 exactly when `wanted` is NULL, and else its words among them. */
static void judged(const world *held, const char *wanted, const char *what) {
    text said = {0};
    char *output = text_joined(held->folder, "/", "said.txt");
    char *command = formatted(
#if defined(_WIN32)
        "\"\"%s\" \"%s\" \"%s\" > \"%s\" 2>&1\"",
#else
        "\"%s\" \"%s\" \"%s\" > \"%s\" 2>&1",
#endif
        checker, held->repository, held->lists, output);
    int is_green = system(command) == 0;
    file_read(output, &said);
    int is_as_wanted = wanted == NULL ? is_green : !is_green && strstr(said.bytes, wanted) != NULL;
    expect(is_as_wanted, what);
    if (!is_as_wanted) {
        fprintf(stderr, "it said:\n%s", said.bytes);
    }
    text_release(&said);
    free(command);
    free(output);
}

static void refuses_every_new_name(void) {
    world held = world_begun();
    judged(&held, NULL, "the recorded tree is green");
    put(&held, "new.c", "/* what AcmeBot wants */\n");
    judged(&held, "new.c:1: names 'acmebot'", "a name in a comment of a new, uncommitted file");
    put(&held, "new.c", "\n");
    put(&held, "acmebot_test.c", "\n");
    judged(&held, "acmebot_test.c: its path holds 'acmebot'", "a name in a path");
    remove(formatted("%s/acmebot_test.c", held.repository));
    put(&held, "old.c", "// AcmeBot\n// acmebot\n// acmebot\n");
    judged(&held, "old.c: 3 names, and 2 are recorded", "a listed file that grew");
    put(&held, "old.c", "// AcmeBot\n// acmebot\n");
    judged(&held, NULL, "green again once it is taken out");
    world_end(&held);
}

static void lets_the_record_only_shrink(void) {
    world held = world_begun();
    put(&held, "old.c", "// acmebot\n");
    judged(&held, "is recorded 2 times and stands 1 times", "fewer names than recorded");
    put(&held, RECORD_PATH, "names 1\nknown 1 old.c\nopen include/core.h core_read\n");
    judged(&held, NULL, "the lowered record");
    commit(&held);
    put(&held, "old.c", "// acmebot\n// acmebot\n");
    put(&held, RECORD_PATH, "names 1\nknown 2 old.c\nopen include/core.h core_read\n");
    commit(&held);
    judged(&held, "was raised to 2", "a record raised with its file");
    put(&held, "later.c", "\n");
    commit(&held);
    judged(&held, "was raised to 2", "a raise that a later commit buries");
    git(&held, "rm -q " RECORD_PATH);
    commit(&held);
    put(&held, RECORD_PATH, "names 1\nknown 2 old.c\nopen include/core.h core_read\n");
    commit(&held);
    judged(&held, "was raised to 2", "a record deleted and begun anew");
    world_end(&held);
}

static void sees_a_lowering_a_merge_threw_away(void) {
    world held = world_begun();
    git(&held, "branch side");
    put(&held, "old.c", "// acmebot\n");
    put(&held, RECORD_PATH, "names 1\nknown 1 old.c\nopen include/core.h core_read\n");
    commit(&held);
    git(&held, "checkout -q side");
    commit(&held);
    git(&held, "merge -q -s ours -m merge development");
    judged(&held, "was raised to 2", "a merge that keeps the older, higher record");
    world_end(&held);
}

static void asks_who_uses_what_is_offered_anew(void) {
    world held = world_begun();
    put(&held, "include/core.h", "int core_read(void);\nint core_tiers(void);\n");
    judged(&held, "include/core.h: offers 'core_tiers'", "behaviour under a neutral name");
    put(&held, RECORD_PATH, "names 1\nknown 2 old.c\nopen include/core.h core_read core_tiers\n");
    judged(&held, "core_tiers was raised to 1", "a new function passed off as an old one");
    put(&held, RECORD_PATH,
        "names 1\nknown 2 old.c\nopen include/core.h core_read\nused include/core.h core_tiers | a chat | A chat\n");
    judged(&held, "without two different users", "one user named twice");
    put(&held, RECORD_PATH,
        "names 1\nknown 2 old.c\nopen include/core.h core_read\nused include/core.h core_tiers | a chat | AcmeBot x\n");
    judged(&held, RECORD_PATH ":4: names 'acmebot'", "an answer that names a product");
    put(&held, RECORD_PATH,
        "names 1\nknown 2 old.c\nopen include/core.h core_read\nused include/core.h core_tiers | a chat | an editor\n");
    judged(&held, NULL, "two users named");
    world_end(&held);
}

static void refuses_a_dependency_above(void) {
    world held = world_begun();
    put(&held, "repo.json", "{\"dependencies\": [{\"id\": \"git:2222\"}]}");
    judged(&held, "repo.json: holds git:2222, other/high", "a repo of a layer above");
    put(&held, "repo.json", "{\"dependencies\": [{\"id\": \"git:3333\"}]}");
    judged(&held, "places nowhere", "a repo no layer lists");
    put(&held, "repo.json", "{\"dependencies\": [{\"url\": \"https://example.invalid/x\"}]}");
    judged(&held, "by url tells no layer", "a dependency by url");
    world_end(&held);
}

static void refuses_a_promotion_that_does_not_wait(void) {
    world held = world_begun();
    put(&held, ".github/workflows/test.yml", "jobs:\n  promote:\n    needs: [test]\n");
    judged(&held, "its promotion does not wait", "a workflow without the check");
    put(&held, ".github/workflows/test.yml",
        "jobs:\n  neutral:\n    uses: x/y/.github/workflows/neutral-core.yml@abc\n    with:\n      commit: old\n"
        "  promote:\n    needs: [test, neutral]\n");
    judged(&held, "its promotion does not wait", "a check whose lists are of another commit");
    world_end(&held);
}

static void takes_a_new_list_of_names(void) {
    world held = world_begun();
    put(&held, "new.c", "zed\n");
    write_lists(&held, 2);
    judged(&held, "made with list 1, and this is 2", "a record of an older list");
    put(&held, RECORD_PATH, "names 2\nknown 1 new.c\nknown 2 old.c\nopen include/core.h core_read\n");
    judged(&held, NULL, "the record written again for the new list");
    world_end(&held);
}

int main(int argument_count, char **arguments) {
    if (argument_count != 4) {
        return 2;
    }
    checker = arguments[1];
    data_folder = arguments[2];
    work_folder = arguments[3];
    layer_map layers = {0};
    name_list names = shipped_names(&layers);
    size_t forebay = layer_of(&layers, "forebay");
    finds_names_in_every_spelling(&names, forebay);
    leaves_ordinary_words(&names, forebay);
    reads_wide_text_and_no_words_in_binaries(&names, forebay);
    names_a_layer_only_below_it(&names, &layers);
    names_release(&names);
    layers_release(&layers);
    reads_what_is_offered();
    refuses_every_new_name();
    lets_the_record_only_shrink();
    sees_a_lowering_a_merge_threw_away();
    asks_who_uses_what_is_offered_anew();
    refuses_a_dependency_above();
    refuses_a_promotion_that_does_not_wait();
    takes_a_new_list_of_names();
    printf("%d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
