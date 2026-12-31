#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "code.h"
#include "git.h"
#include "layers.h"
#include "names.h"
#include "novelty.h"
#include "text.h"
#include "users.h"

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
    names_find(names, layer, "some.c", bytes, length, &hits);
    size_t count = hits.count;
    hits_release(&hits);
    return count;
}

static void finds_names_in_every_spelling(const name_list *names, size_t layer) {
    const char *const named[] = {
        "/* as Claude Code wants it */", "CLAUDE_CONFIG_DIR", "myclaudehelper", "OpenAIFormat", "open_ai", "Open AI",
        "OPEN_CODE_HOME", "deep-seek", "wind_surf", "toGptModel()", "gpt-4o", "GPT4", "gptoss", "geminiapi",
        "groqcloud", "LLaMA", "a GEMINI key", "\"opus\", 3", "/* audio */ int opus_model;", "cursor-agent",
        "CursorIde", "cursor.com", "x.ai", "\"cache_control\"", "\\\"usageMetadata\\\"", "/v1/messages", "llama.cpp",
        "MiniMax-M2", "metric-dashboard", "GLM-6", "config-ledger",
        "custom_provider", "customProvider", "CustomProvider", "proxyPool", "PLUGIN_UPDATER", "Sync Bridge", "Codex",
        "toCodexReply", "t3code", "OpenAI's", "DeepSeekv4", "DEEP_SEEKV3",
        "OpenAISDK", "OpenAIAPI", "OpenAIURL", "OpenAIAPIKey", "OPEN_AIKEY",
    };
    for (size_t at = 0; at < sizeof named / sizeof named[0]; at++) {
        expect(hits_in(names, layer, named[at], strlen(named[at])) > 0, named[at]);
    }
}

static void leaves_ordinary_words(const name_list *names, size_t layer) {
    const char *const ordinary[] = {
        "move the cursor to the editor's end", "cursor, identifier", "TAURUS,\nGEMINI,\nCANCER,", "opus_encode(pcm)",
        "a GPT partition on the disk", "Claude Shannon's entropy", "Claude Monet", "an open AI model", "the open code",
        "max AI-free text", "coherent, grouped, maximal", "a minimax search", "Cache-Control: no-store", "inlineData",
        "content_block_size", "generateContent()",
        "code_x", "codeX", "Code XML", "code-x86", "open_aio", "open_air", "open_codec", "OpenCodec", "OPEN_AIR",
        "\"integrity\": \"sha512-abcdefghij/gpt+opus/GEMMA+xai/0123456789abcdefghijklmnop==\"",
    };
    for (size_t at = 0; at < sizeof ordinary / sizeof ordinary[0]; at++) {
        expect(hits_in(names, layer, ordinary[at], strlen(ordinary[at])) == 0, ordinary[at]);
    }
}

static void reads_wide_text_and_looks_for_no_words_in_binaries(const name_list *names, size_t layer) {
    static const char wide[] = {'C', 0, 'l', 0, 'a', 0, 'u', 0, 'd', 0, 'e', 0};
    static const char mixed[] = {0, 1, 'g', 'p', 't', 2};
    hit_list hits = {0};
    expect(hits_in(names, layer, wide, sizeof wide) == 1, "a name in a text of two bytes a letter");
    expect(hits_in(names, layer, mixed, sizeof mixed) == 1, "a NUL byte in a source hides no name");
    names_find(names, layer, "some.png", mixed, sizeof mixed, &hits);
    expect(hits.count == 0, "three letters in a binary are no name");
    hits_release(&hits);
}

static void names_a_layer_only_below_it(const name_list *names, const layer_map *layers) {
    const char *line = "forebay and spisor";
    expect(hits_in(names, layer_of(layers, "weivel"), line, strlen(line)) == 2, "weivel names neither");
    expect(hits_in(names, layer_of(layers, "spisor"), line, strlen(line)) == 1, "spisor names itself, not forebay");
    expect(hits_in(names, layer_of(layers, "forebay"), line, strlen(line)) == 0, "forebay names both");
}

static int is_offered(const offer_set *offered, offer_kind kind, const char *key, int is_asked) {
    for (size_t at = 0; at < offered->count; at++) {
        const offer *held = &offered->items[at];
        if (held->kind == kind && strcmp(held->key, key) == 0) {
            return held->is_asked == is_asked;
        }
    }
    return 0;
}

static void reads_a_header(void) {
    offer_set offered = {0};
    offers_of_header("#define CALL(x) f(x);\n/* old(int); */\ntypedef struct t {\n  int (*read)(void *c, int (*each)(int));\n"
                     "  void (* const close)(void);\n  int (CALL *open)(void);\n  int (__attribute__((x)) *near)(void);\n  int size;\n} t;\nAPI const void *t_of(void);\n"
                     "static inline int body(void) { if (x) { y(); } return 1; }\n",
                     "t.h", &offered);
    expect(is_offered(&offered, OFFER_FUNCTION, "body", 1) && is_offered(&offered, OFFER_FUNCTION, "t_of", 1),
           "prototypes and inline functions");
    expect(is_offered(&offered, OFFER_SHAPE, "t", 1) && is_offered(&offered, OFFER_PART, "t.read", 1) &&
               is_offered(&offered, OFFER_PART, "t.close", 1) && is_offered(&offered, OFFER_PART, "t.open", 1) &&
               is_offered(&offered, OFFER_PART, "t.near", 1),
           "a table and its operations");
    expect(is_offered(&offered, OFFER_PART, "t.size", 0), "a member of a struct is known, not asked");
    expect(offered.count == 8, "and nothing else of a header");
    offers_release(&offered);
}

typedef struct {
    const char *what;
    const char *source;
    int is_offered;
} line_case;

static const line_case LINES[] = {
    {"below a comment that ends in a backslash and a blank", "// see C:\\dir\\ \nint zed(void);\n", 1},
    {"below one that ends in a backslash and a tab", "// see C:\\dir\\\t\r\nint zed(void);\n", 1},
    {"below a define that ends so", "#define X 1 \\ \nint zed(void);\n", 1},
    {"in a comment a backslash continues", "// see \\\nint zed(void);\n", 0},
    {"in one with the line ends of Windows", "// see \\\r\nint zed(void);\r\n", 0},
    {"in a define a backslash continues", "#define X \\\r\nint zed(void);\r\n", 0},
    {"below a header whose name looks like a comment", "#include <a/*b.h>\nint zed(void);\n/* */\n", 1},
    {"below one with blanks", " # include  <a/*.h>\nint zed(void);\n/* */\n", 1},
    {"in a comment behind a header", "#include <a.h> /*\nint zed(void);\n*/\n", 0},
    {"in a comment behind a comparison", "enum { X = 1 < 2 }; /* >\nint zed(void);\n*/\n", 0},
};

static void reads_a_line_as_far_as_it_goes(void) {
    for (size_t at = 0; at < sizeof LINES / sizeof LINES[0]; at++) {
        offer_set offered = {0};
        offers_of_header(LINES[at].source, "z.h", &offered);
        expect(is_offered(&offered, OFFER_FUNCTION, "zed", 1) == LINES[at].is_offered, LINES[at].what);
        offers_release(&offered);
    }
}

static void reads_a_header_with_conditions(void) {
    const char *const halves[] = {
        "static inline int a(void) {\n#ifdef X\n  if (x) {\n#else\n  if (y) {\n#endif\n  }\n}\nint after(void);\n",
        "#ifdef X\ntypedef struct t { int (*a)(void);\n#else\ntypedef struct t { int (*b)(void);\n#endif\n} t;\nint after(void);\n",
        "extern \"C\" {\n# if X\ntypedef struct t { int (*a)(void);\n# elif Y\ntypedef struct t { int (*b)(void);\n# endif\n"
        "} t;\nint after(void);\n}\n",
        "typedef struct t {\n#ifdef X\n  struct { int a;\n#else\n  struct { int b;\n#endif\n  } in; } t;\nint after(void);\n",
        "#ifdef X\nstruct t {\n#endif\nint after(void);\n",
        "static inline int a(int x) {\n#if A\n  if (x) {\n#else\n  x = 1;\n#endif\n  g(x);\n#if A\n  }\n#endif\n  stray(x);\n}\n"
        "int after(void);\n",
    };
    for (size_t at = 0; at < sizeof halves / sizeof halves[0]; at++) {
        offer_set offered = {0};
        offers_of_header(halves[at], "t.h", &offered);
        expect(is_offered(&offered, OFFER_FUNCTION, "after", 1), halves[at]);
        offers_release(&offered);
    }
    offer_set offered = {0};
    offers_of_header(halves[5], "t.h", &offered);
    expect(offered.count == 2, "a call after a condition in a body is no offer");
    offers_release(&offered);
    offers_of_header(halves[2], "t.h", &offered);
    expect(is_offered(&offered, OFFER_PART, "t.a", 1) && is_offered(&offered, OFFER_PART, "t.b", 1), "both halves of a table");
    offers_release(&offered);
}

static void reads_a_reader(void) {
    offer_set offered = {0};
    offers_of_reader("#include \"some.h\"\n// \"gone\"\nget(x, \"tierModel\"); say(\"not a member\"); get(x, \"Big\");",
                     "r.c", &offered);
    expect(offered.count == 1 && is_offered(&offered, OFFER_FUNCTION, "tierModel", 1),
           "a reader's members are its one word literals");
    offers_release(&offered);
}

static void reads_a_text_of_contracts(void) {
    offer_set offered = {0};
    offers_of_contracts("weivel-contracts 1\r\ncontract a.words 1\r\n  answered-by words_table\r\ndefinition words 3\r\n"
                        "operation words count status\r\n  parameter size size input none - - -\r\n"
                        "struct words word sized 1\r\n  member text text none - - -\r\nenum words kind\r\n  entry KIND_A 0\r\n"
                        "definition other 1\r\n  of b.other 1\r\noperation other run status\r\n? unknown thing\r\n"
                        "contract a.facts 1\r\nfunction facts bytes 0\r\nend 16\r\n",
                        "words.contracts", &offered);
    expect(is_offered(&offered, OFFER_CONTRACT, "a.words", 1) && is_offered(&offered, OFFER_SHAPE, "words", 1),
           "a contract and its table");
    expect(strcmp(offered.items[0].table, "words") == 0, "a contract knows its own table");
    expect(is_offered(&offered, OFFER_PART, "words.count", 1) && is_offered(&offered, OFFER_PART, "word.text", 1) &&
               is_offered(&offered, OFFER_PART, "kind.KIND_A", 1) && is_offered(&offered, OFFER_PART, "a.facts/facts", 1),
           "operations, members, entries and functions");
    expect(offered.count == 11, "a parameter is no offer of its own");
    offers_release(&offered);
    offers_of_contracts("weivel-contracts 1\nmember lost\noperation\nof\nentry lost\nfunction lost\n", "cut.contracts", &offered);
    offers_release(&offered);
}

static void reads_a_declaration(void) {
    offer_set offered = {0};
    offers_of_declaration("{\"contracts\": [{\"capability\": \"a.one\"}], \"services\": [{ \"id\" : \"a.two\" }],\n"
                          "\"madeAtRunTime\": [{\"id\": \"a.three\", \"revision\": 1}]}",
                          &offered);
    expect(offered.declared.count == 3 && list_holds(&offered.declared, "a.three"), "each list of library.json");
    offers_release(&offered);
}

/* What is new between two states of a repo, each a header, the lines of a text of contracts, and one id declared. */

typedef struct {
    const char *header;
    const char *lines;
    const char *declared;
} state;

static offer_set offers_in(const state *held) {
    offer_set offered = {0};
    offers_of_header(held->header, "a.h", &offered);
    offers_of_contracts(held->lines, "a.contracts", &offered);
    offers_of_declaration(held->declared, &offered);
    return offered;
}

#define TABLE(name, operations) "typedef struct { " operations " } " name ";\n"
#define COUNT "int (*count)(void);"
#define WORDS "contract a.words 1\ndefinition words 1\noperation words count status\n"
#define WORD "struct words word sized 1\nmember text text none - - -\n"
#define BRAIN "contract v.brain 1\ndefinition brain 1\n"

typedef struct {
    const char *what;
    state before;
    state now;
    /** The keys that are new, each with a blank after it. */
    const char *wanted;
} change;

#define ID(id, symbol) "{\"id\": \"" id "\", \"description\": \"" symbol "\"},"

static const change CHANGES[] = {
    {"a header described in a text", {TABLE("words", COUNT), "", ID("a.words", "")}, {TABLE("words", COUNT), WORDS WORD, ID("a.words", "")}, ""},
    {"a header replaced by a text", {TABLE("words", COUNT), "", ""}, {"", WORDS WORD, ID("a.words", "")}, ""},
    {"a new contract", {"", "", ""}, {"", WORDS WORD, ID("a.words", "")}, "a.words "},
    {"an id beside another new thing", {"", "", ""}, {"int one(void);", "", ID("v.brain", "")}, "one v.brain "},
    {"the text of an id that nobody described", {"", "", ID("v.brain", "")}, {"", BRAIN "operation brain think status\n", ID("v.brain", "")},
     "brain "},
    {"a second table in the first text", {TABLE("words", COUNT), "", ID("a.words", "")},
     {TABLE("words", COUNT), WORDS "definition brain 1\noperation brain think status\n", ID("a.words", "")}, "brain "},
    {"the same in the header too", {TABLE("words", COUNT), "", ID("a.words", "")},
     {TABLE("words", COUNT) TABLE("brain", "int (*think)(void);"), WORDS "definition brain 1\noperation brain think status\n",
      ID("a.words", "")}, "brain "},
    {"the only table of a known id replaced", {"", WORDS, ID("a.words", "")},
     {"", "contract a.words 1\ndefinition brain 1\noperation brain think status\n", ID("a.words", "")}, "brain "},
    {"an id more for a known table", {"", WORDS, ""}, {"", WORDS "contract v.brain 1\ndefinition words 1\noperation words count status\n", ""},
     "v.brain "},
    {"the same where a header told of the table", {TABLE("words", COUNT), "", ID("a.words", "")},
     {TABLE("words", COUNT), WORDS "contract v.brain 1\ndefinition words 1\noperation words count status\n", ""}, "v.brain "},
    {"a copy that becomes an own table", {"", WORDS "definition log 1\nof b.log 1\noperation log put status\n", ""},
     {"", WORDS "contract v.brain 1\ndefinition log 1\noperation log put status\n", ""}, "v.brain "},
    {"a small table gone and a contract like it", {"", WORDS "definition old 1\noperation old free nothing\n", ""},
     {"", WORDS BRAIN "operation brain free nothing\n", ""}, "v.brain "},
    {"one contract gone and two like it", {"", WORDS, ""},
     {"", "contract a.terms 1\ndefinition terms 1\noperation terms count status\n" BRAIN "operation brain count status\n", ""},
     "v.brain "},
    {"a contract that is much like one gone", {"", WORDS "struct words words sized 1\nmember size u32\nmember context context\n", ""},
     {"", BRAIN "operation brain think status\nstruct brain brain sized 1\nmember size u32\nmember context context\n", ""}, "v.brain "},
    {"a contract renamed", {"", WORDS, ""}, {"", "contract a.terms 1\ndefinition words 1\noperation words count status\n", ""}, ""},
    {"a contract and its table renamed", {"", WORDS WORD, ""},
     {"", "contract a.terms 1\ndefinition terms 1\noperation terms count status\nstruct terms word sized 1\nmember text text\n", ""}, ""},
    {"a table renamed that has many structs", {"", WORDS WORD "struct words b sized 0\nmember b u32\nstruct words c sized 0\nmember c u32\n"
                                                         "struct words d sized 0\nmember d u32\n", ""},
     {"", "contract a.words 1\ndefinition terms 1\noperation terms count status\nstruct terms word sized 1\nmember text text\n"
          "struct terms b sized 0\nmember b u32\nstruct terms c sized 0\nmember c u32\nstruct terms d sized 0\nmember d u32\n", ""}, ""},
    {"a table renamed and widened", {"", WORDS, ""},
     {"", "contract a.words 1\ndefinition terms 1\noperation terms count status\noperation terms tier status\n", ""}, "terms "},
    {"a struct renamed", {"", WORDS WORD, ""}, {"", WORDS "struct words term sized 1\nmember text text\n", ""}, ""},
    {"an operation, a member and an entry more", {"", WORDS WORD "enum words kind\nentry A 0\n", ""},
     {"", WORDS "operation words tier status\n" WORD "member tier text\nenum words kind\nentry A 0\nentry B 1\n", ""},
     "words.tier word.tier kind.B "},
    {"a struct and an enum more", {"", WORDS, ""}, {"", WORDS WORD "enum words kind\nentry A 0\n", ""}, "word kind "},
    {"a member more in a new contract, of a known struct", {"", WORDS WORD, ""},
     {"", WORDS WORD BRAIN "struct brain word sized 1\nmember tier text\n", ""}, "v.brain word.tier "},
    {"a table copied from elsewhere", {"", WORDS, ""}, {"", WORDS "definition log 1\nof b.log 1\noperation log put status\n", ""}, ""},
    {"a table copied from its own contract", {"", WORDS, ""},
     {"", WORDS "definition brain 1\nof a.words 1\noperation brain think status\n", ""}, "brain "},
    {"a table copied from a contract beside it that lacks it", {"", WORDS "contract a.log 1\ndefinition log 1\noperation log put status\n", ""},
     {"", WORDS "definition brain 1\nof a.log 1\noperation brain think status\ncontract a.log 1\ndefinition log 1\noperation log put status\n",
      ""}, "brain "},
    {"the first record of a known id", {"", "", ID("a.facts", "")}, {"", "contract a.facts 1\nfunction facts bytes 0\n", ID("a.facts", "")}, ""},
    {"a function more in a record", {"", "contract a.facts 1\nfunction facts bytes 0\n", ""},
     {"", "contract a.facts 1\nfunction facts bytes 0\nfunction tiers bytes 0\n", ""}, "a.facts/tiers "},
    {"an operation more in a header", {TABLE("words", COUNT), "", ""}, {TABLE("words", COUNT "int (*tier)(void);"), "", ""}, "words.tier "},
    {"a function named as a contract is", {"", "", ID("paths", "")}, {"int paths(void);", "", ID("paths", "")}, "paths "},
    {"an id renamed", {"", "", ID("words", "words_of")}, {"", "", ID("a.words", "words_of")}, ""},
    {"an id renamed and one more for the same", {"", "", ID("words", "words_of")},
     {"", "", ID("a.words", "words_of") ID("v.brain", "words_of")}, "v.brain "},
    {"an id gone and another one new", {"", "", ID("words", "words_of")}, {"", "", ID("v.brain", "brain_of")}, "v.brain "},
    {"an id more for a table library.json gave to another", {TABLE("words", COUNT), "", ID("a.words", "words_description")},
     {TABLE("words", COUNT), "contract v.brain 1\ndefinition words 1\noperation words count status\n",
      ID("a.words", "words_description")}, "v.brain "},
    {"a table library.json did not know described first", {TABLE("log", COUNT), "", ID("a.words", "words_description")},
     {TABLE("log", COUNT), "contract a.log 1\ndefinition log 1\noperation log count status\n",
      ID("a.words", "words_description")}, ""},
    {"a new id and its table in a header", {"", "", ""}, {TABLE("words", COUNT), "", ID("a.words", "words_description")}, "a.words "},
    {"a new id and another table", {"", "", ""}, {TABLE("words", COUNT), "", ID("a.words", "word_description")}, "words a.words "},
    {"an id gone where only the library is described", {"", "", ID("a.words", "") "\"description\": \"Words\""},
     {"", "", ID("v.brain", "") "\"description\": \"Words\""}, "v.brain "},
    {"a function renamed", {"int one(void);", "", ""}, {"int two(void);", "", ""}, "two "},
};

static void tells_what_is_new(void) {
    for (size_t at = 0; at < sizeof CHANGES / sizeof CHANGES[0]; at++) {
        offer_set before = offers_in(&CHANGES[at].before);
        offer_set now = offers_in(&CHANGES[at].now);
        new_offer_list found = novelty_between(&before, &now);
        text said = {0};
        text_append(&said, "", 0);
        for (size_t item = 0; item < found.count; item++) {
            text_append(&said, found.items[item].key, strlen(found.items[item].key));
            text_append(&said, " ", 1);
        }
        expect(strcmp(said.bytes, CHANGES[at].wanted) == 0, CHANGES[at].what);
        if (strcmp(said.bytes, CHANGES[at].wanted) != 0) {
            fprintf(stderr, "  wanted '%s', found '%s'\n", CHANGES[at].wanted, said.bytes);
        }
        text_release(&said);
        free(found.items);
        offers_release(&before);
        offers_release(&now);
    }
}

#if defined(_WIN32)
#define QUOTED(command) "\"" command "\""
#else
#define QUOTED(command) command
#endif

static char *without_returns(const char *bytes) {
    char *kept = text_copy(bytes, strlen(bytes));
    size_t end = 0;
    for (const char *at = bytes; *at != '\0'; at++) {
        kept[end] = *at;
        end += *at != '\r';
    }
    kept[end] = '\0';
    return kept;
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

#define SERVING                                                                             \
    "serves one/loader nothing because made up\nserves two/chat nothing because made up\n" \
    "serves one/x nothing because made up\nserves two/y nothing because made up\n"

static void write_lists(const world *held, const char *more_names, const char *answers) {
    text_list roots = {0};
    git_identities(held->repository, &roots);
    char *layers = formatted("layer low\nlayer core\nlayer high\nrepo low git:1111 other/low\n"
                             "repo high git:2222 other/high\nrepo core %s acme/core core\nfunctions acme/core include/\n",
                             roots.items[0]);
    char *names = text_joined("core letters acmebot\ncore letters rival\n", "", more_names);
    write_to(held->lists, "layers.txt", layers);
    write_to(held->lists, "names.txt", names);
    write_to(held->lists, "users.txt",
             SERVING "serves one/acmebot-loader nothing because made up\nserves two/acmebot-proxy nothing because made up\nserves acme/core nothing because made up\n");
    write_to(held->lists, "answers.txt", answers);
    write_to(held->lists, "through.txt", "");
    free(layers);
    free(names);
    list_release(&roots);
}

/** Makes the checkout's commit the repo's main, as a promotion does. */
static void promote(const world *held) {
    commit(held);
    git(held, "update-ref refs/remotes/origin/main HEAD");
}

/** A checkout whose main holds two names in one file and offers one function. */
static world world_begun(void) {
    world held;
    held.folder = formatted("%s/%d", work_folder, ++worlds);
    held.repository = text_joined(held.folder, "/", "repository");
    held.lists = text_joined(held.folder, "/", "lists");
    make_folder(held.folder);
    make_folder(held.repository);
    make_folder(held.lists);
    git(&held, "init -q -b development");
    char *headers = text_joined(held.repository, "/", "include");
    make_folder(headers);
    free(headers);
    put(&held, "repo.json", "{\"dependencies\": [{\"id\": \"git:1111\"}]}");
    put(&held, "include/core.h", "int core_read(void);\n");
    put(&held, "old.c", "// AcmeBot\n// acmebot\n");
    promote(&held);
    write_lists(&held, "", "");
    return held;
}

static void world_end(world *held) {
    free(held->folder);
    free(held->repository);
    free(held->lists);
}

/** Runs the check and expects its exit code to be 0 exactly when `wanted` is NULL, and else its words among them. */
static void judged_with(const world *held, const char *mode, const char *option, const char *wanted, const char *what) {
    text said = {0};
    char *output = text_joined(held->folder, "/", "said.txt");
    char *command = formatted(
#if defined(_WIN32)
        "\"\"%s\" %s \"%s\" \"%s\" %s > \"%s\" 2>&1\"",
#else
        "\"%s\" %s \"%s\" \"%s\" %s > \"%s\" 2>&1",
#endif
        checker, mode, held->repository, held->lists, option, output);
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

static void judged(const world *held, const char *wanted, const char *what) {
    judged_with(held, "check", "", wanted, what);
}

static void refuses_every_new_name(void) {
    world held = world_begun();
    judged(&held, NULL, "what main holds is no finding");
    put(&held, "new.c", "/* what AcmeBot wants */\n");
    judged(&held, "new.c:1 holds 'acmebot'", "a name in a comment of a new, uncommitted file");
    commit(&held);
    judged(&held, "new.c:1 holds 'acmebot'", "the same once committed");
    git(&held, "rm -q new.c");
    put(&held, "acme_bot_test.c", "\n");
    judged(&held, "acme_bot_test.c: its path holds 'acmebot'", "a name in a path");
    git(&held, "add -A");
    git(&held, "rm -q -f acme_bot_test.c");
    put(&held, "old.c", "// AcmeBot\n// acmebot\n// acmebot\n");
    judged(&held, "1 more 'acmebot' than on main", "a file that grew");
    put(&held, "old.c", "// AcmeBot\n// rival\n");
    judged(&held, "1 more 'rival' than on main", "one name swapped for another");
    world_end(&held);
}

static void lets_honest_work_pass(void) {
    world held = world_begun();
    git(&held, "mv old.c moved.c");
    judged(&held, NULL, "a file moved");
    put(&held, "moved.c", "// AcmeBot\n");
    put(&held, "split.c", "// acmebot\n");
    commit(&held);
    judged(&held, NULL, "a file split");
    git(&held, "rm -q split.c");
    commit(&held);
    git(&held, "revert --no-edit HEAD");
    judged(&held, NULL, "a cleanup taken back before it was on main");
    world_end(&held);
}

static void holds_main_to_what_it_reached(void) {
    world held = world_begun();
    git(&held, "branch late");
    put(&held, "old.c", "// acmebot\n");
    promote(&held);
    git(&held, "revert --no-edit HEAD");
    judged(&held, "1 more 'acmebot' than on main", "a cleanup taken back after it was on main");
    write_lists(&held, "", "allow acme/core 2 acmebot because the cleanup broke the start\n");
    judged(&held, NULL, "the same once somebody allowed it");
    promote(&held);
    put(&held, "new.c", "// acmebot\n");
    judged(&held, "1 more 'acmebot' than on main", "an allowance that is used up");
    git(&held, "reset -q --hard HEAD~1");
    remove(formatted("%s/new.c", held.repository));
    git(&held, "update-ref refs/remotes/origin/main HEAD~1");
    write_lists(&held, "", "");
    git(&held, "checkout -q late");
    judged(&held, NULL, "a branch cut before the cleanup brings nothing new");
    judged_with(&held, "check", "--main", "1 more 'acmebot' than on main", "but may not replace what main is now");
    world_end(&held);
}

static void judges_main_by_the_commit_before(void) {
    world held = world_begun();
    put(&held, "new.c", "// acmebot\n");
    promote(&held);
    judged_with(&held, "check", "--main", "1 more 'acmebot' than on main", "a push straight to main");
    world_end(&held);
}

static void asks_no_commit_for_a_newer_name(void) {
    world held = world_begun();
    put(&held, "zed.c", "zed\n");
    promote(&held);
    write_lists(&held, "core words zed\n", "");
    judged(&held, NULL, "a newer name that main holds already");
    put(&held, "new.c", "zed\n");
    judged(&held, "1 more 'zed' than on main", "one more of it");
    put(&held, "new.c", "acmebot\n");
    judged(&held, "1 more 'acmebot' than on main", "an older name brought in beside a newer list");
    world_end(&held);
}

static void asks_who_uses_what_is_offered_anew(void) {
    world held = world_begun();
    git(&held, "mv include/core.h include/moved.h");
    judged(&held, NULL, "a header moved offers nothing anew");
    put(&held, "include/moved.h", "int core_read(void);\nint core_tiers(void);\n");
    judged(&held, "include/moved.h offers 'core_tiers'", "behaviour under a neutral name");
    write_lists(&held, "", "used acme/core core_tiers one/loader:a.c one/loader:b.c\n");
    judged(&held, "answers.txt:1: neither", "two users in one repo");
    write_lists(&held, "", "used acme/core core_tiers one/loader:a.c One/Loader:b.c\n");
    judged(&held, "answers.txt:1: neither", "the same in other capitals");
    write_lists(&held, "", "used acme/core core_tiers one/acmebot-loader:a.c two/acmebot-proxy:b.c\n");
    judged(&held, "answers.txt:1: neither", "two users that serve one name");
    write_lists(&held, "", "used acme/core core_tiers one/loader:a.c two/chat@feature/x:b.c\n");
    judged(&held, NULL, "two users that serve different things");
    world_end(&held);
}

typedef enum { USERS_REFUSED, ALIKE_USERS, DIFFERENT_USERS } user_outcome;

/** How users.txt with `serving` in it counts two users of one offer; USERS_REFUSED for a file it cannot be. */
static user_outcome users_counted(const char *serving, const char *one, const char *other) {
    static const char *const listed[] = {"acmebot", "rival"};
    name items[2] = {{0}};
    name_list names = {items, 2};
    user_map known = {0};
    user_place users[2] = {{0}};
    char *path = text_joined(work_folder, "/", "users.txt");
    for (size_t at = 0; at < 2; at++) {
        items[at].shown = text_copy(listed[at], strlen(listed[at]));
        items[at].highest_layer = 1;
    }
    write_to(work_folder, "users.txt", serving);
    user_outcome outcome = USERS_REFUSED;
    if (users_read(path, &names, &known) && user_read(one, &users[0]) && user_read(other, &users[1])) {
        outcome = users_serve_different_things(&known, users) ? DIFFERENT_USERS : ALIKE_USERS;
    }
    user_release(&users[0]);
    user_release(&users[1]);
    users_release(&known);
    free(items[0].shown);
    free(items[1].shown);
    free(path);
    return outcome;
}

static void counts_users_by_what_they_serve(void) {
    static const struct {
        const char *what;
        const char *serving;
        const char *other;
        user_outcome wanted;
    } cases[] = {
        {"two that serve nothing", SERVING, "two/chat:b.c", DIFFERENT_USERS},
        {"one named in capitals", SERVING, "TWO/Chat:b.c", DIFFERENT_USERS},
        {"a repo that stands nowhere", SERVING, "two/unlisted:b.c", ALIKE_USERS},
        {"two files of one repo", SERVING, "One/Loader:b.c", ALIKE_USERS},
        {"two that serve one application",
         "application chatter acmebot\nserves one/loader chatter\nserves two/chat chatter\n", "two/chat:b.c", ALIKE_USERS},
        {"two that share one of several",
         "application a acmebot\napplication b rival\nserves one/loader a b\nserves two/chat b\n", "two/chat:b.c",
         ALIKE_USERS},
        {"two that serve different ones",
         "application a acmebot\napplication b rival\nserves one/loader a\nserves two/chat b\n", "two/chat:b.c",
         DIFFERENT_USERS},
        {"one named after the vendor of what the other serves",
         "application chatter acmebot rival\nserves one/loader chatter\nserves two/rival-translator nothing because made up\n",
         "two/rival-translator:b.c", ALIKE_USERS},
        {"a file named after what the other serves",
         "application chatter acmebot\nserves one/loader chatter\nserves two/chat nothing because made up\n", "two/chat:acmebot.c",
         ALIKE_USERS},
        {"an application no line tells of", "serves one/loader chatter\nserves two/chat nothing because made up\n", "two/chat:b.c",
         USERS_REFUSED},
        {"an application of no known name", SERVING "application chatter acmebto\n", "two/chat:b.c", USERS_REFUSED},
        {"an application told twice", SERVING "application a acmebot\napplication a rival\n", "two/chat:b.c",
         USERS_REFUSED},
        {"a repo told twice", SERVING "serves One/loader nothing because made up\n", "two/chat:b.c", USERS_REFUSED},
        {"a repo that serves nothing without a reason", SERVING "serves two/other nothing\n", "two/chat:b.c", USERS_REFUSED},
        {"or with an empty one", SERVING "serves two/other nothing because\n", "two/chat:b.c", USERS_REFUSED},
        {"a repo with a name a shell reads", SERVING "serves two/other|git nothing because made up\n", "two/chat:b.c",
         USERS_REFUSED},
        {"a user with one", SERVING, "two/chat$(git):b.c", USERS_REFUSED},
        {"a user at such a branch", SERVING, "two/chat@next;git:b.c", USERS_REFUSED},
        {"a user at a branch like an option", SERVING, "two/chat@-next:b.c", USERS_REFUSED},
        {"a user at a branch that leaves its folder", SERVING, "two/chat@../next:b.c", USERS_REFUSED},
        {"a user at a branch of its own", SERVING, "two/chat@feature/a_b-1.2:b.c", DIFFERENT_USERS},
        {"a repo that serves something and nothing",
         "application a acmebot\nserves one/loader a nothing\nserves two/chat nothing because made up\n", "two/chat:b.c", USERS_REFUSED},
    };
    for (size_t at = 0; at < sizeof cases / sizeof cases[0]; at++) {
        expect(users_counted(cases[at].serving, "one/loader:a.c", cases[at].other) == cases[at].wanted, cases[at].what);
    }
}

static void asks_what_the_users_of_an_offer_serve(void) {
    world held = world_begun();
    put(&held, "include/core.h", "int core_read(void);\nint core_tiers(void);\n");
    write_lists(&held, "", "used acme/core core_tiers one/loader:a.c two/unlisted:b.c\n");
    judged(&held, "users.txt does not say what two/unlisted serves", "a user that stands nowhere");
    remove(formatted("%s/users.txt", held.lists));
    judged(&held, "holds no usable", "lists without what the users serve");
    world_end(&held);
}

#define WORDS_TEXT "weivel-contracts 1\n" WORDS

static void asks_who_uses_what_a_text_offers(void) {
    world held = world_begun();
    char *tests = text_joined(held.repository, "/", "test");
    make_folder(tests);
    free(tests);
    put(&held, "words.contracts", WORDS_TEXT WORD "end 6\n");
    judged(&held, "words.contracts offers 'a.words'", "a new contract, not yet committed");
    judged(&held, "1 findings", "asked once for all in it");
    write_lists(&held, "", "used acme/core a.words one/loader:a.c two/chat:b.c\n");
    judged(&held, NULL, "a new contract two different ones use");
    promote(&held);
    git(&held, "mv words.contracts moved.txt");
    judged(&held, NULL, "a text moved, known by its first line");
    put(&held, "moved.txt", WORDS_TEXT WORD "member tier text none - - -\nend 7\n");
    judged(&held, "moved.txt offers 'word.tier'", "a member more");
    put(&held, ".gitignore", "*.txt\n");
    git(&held, "add -f moved.txt");
    judged(&held, "moved.txt offers 'word.tier'", "in a tracked file the ignore rules leave out");
    git(&held, "reset -q --hard");
    git(&held, "clean -q -f -d");
    make_folder(formatted("%s/test", held.repository));
    put(&held, "test/words.contracts", "weivel-contracts 1\n" BRAIN "end 3\n");
    judged(&held, NULL, "a text made up for a test");
    put(&held, "test/words.contracts", "weivel-contracts 1\n? acmebot\nend 2\n");
    judged(&held, "1 more 'acmebot' than on main", "whose names count all the same");
    git(&held, "clean -q -f -d");
    write_lists(&held, "", "used acme/core core_two one/loader:a.c two/chat:b.c\n");
    put(&held, "include/two.h", "int core_two(void);\n");
    put(&held, "library.json", "{\"madeAtRunTime\": [{\"id\": \"v.live\", \"revision\": 1}]}");
    judged(&held, "library.json offers 'v.live'", "a contract made at run time, beside a function that is answered");
    world_end(&held);
}

#define OWN_TYPES "typedef struct a_box a_box;\ntypedef struct a_set {\n  int size;\n} a_set;\n"
#define OPENS "  int (*open)(void *c, a_box **box);\n"
#define FREES "  void (*release_box)(void *c, a_box *box);\n"
#define TEXT_OPENS "operation a_t open status\n  parameter box handle answer none a_box - release_box\n"
#define TEXT_CONTEXT "\n  parameter context context input none - - -\n"
#define TEXT_TAKES TEXT_CONTEXT "  parameter box handle input none a_box - -\n"

typedef struct {
    const char *what;
    int is_text;
    /** What a table of main's gets, of which `open` alone has users. */
    const char *more;
    /** The release that is asked for, NULL for none. */
    const char *wanted;
} release_case;

static const release_case RELEASES[] = {
    {"what a used operation opens", 0, OPENS FREES, NULL},
    {"the struct it fills", 0, "  int (*open)(void *c, const a_set *from, a_set *set);\n  void (*release_set)(void *c, a_set *set);\n", NULL},
    {"what it answers", 0, "  a_box *(*open)(void *c);\n" FREES, NULL},
    {"an operation that is no release", 0, OPENS "  void (*shut)(void *c, a_box *box);\n", "shut"},
    {"what no used operation opens", 0, OPENS "  int (*sort)(void *c, a_set *set);\n  void (*release_set)(void *c, a_set *set);\n", "release_set"},
    {"a basic type", 0, "  int (*open)(void *c, char **name);\n  void (*release_name)(void *c, char *name);\n", "release_name"},
    {"a type of another library", 0, "  int (*open)(void *c, b_box **box);\n  void (*release_box)(void *c, b_box *box);\n", "release_box"},
    {"a parameter more", 0, OPENS "  void (*release_box)(void *c, a_box *box, int why);\n", "release_box"},
    {"a pointer more", 0, OPENS "  void (*release_box)(void *c, a_box *box, a_set *set);\n", "release_box"},
    {"a parameter between", 0, OPENS "  void (*release_box)(void *c, int why, a_box *box);\n", "release_box"},
    {"no context", 0, OPENS "  void (*release_box)(a_box *box);\n", "release_box"},
    {"an answer", 0, OPENS "  int (*release_box)(void *c, a_box *box);\n", "release_box"},
    {"a pointer as its answer", 0, OPENS "  void *(*release_box)(void *c, a_box *box);\n", "release_box"},
    {"a second one for the type", 0, OPENS FREES "  void (*release_all)(void *c, a_box *box);\n", "release_all"},
    {"a value", 0, OPENS "  void (*release_box)(void *c, a_box box);\n", "release_box"},
    {"a pointer it may only read through", 0, OPENS "  void (*release_box)(void *c, const a_box *box);\n", "release_box"},
    {"no name behind the word", 0, OPENS "  void (*release_)(void *c, a_box *box);\n", "release_"},
    {"a handle the used one only takes", 0, "  int (*open)(void *c, a_box *box);\n" FREES, "release_box"},
    {"a struct the used one only reads", 0, "  int (*open)(void *c, const a_set *set);\n  void (*release_set)(void *c, a_set *set);\n", "release_set"},
    {"the same in a text", 1, TEXT_OPENS "operation a_t release_box nothing" TEXT_TAKES, NULL},
    {"one the text does not name", 1, TEXT_OPENS "operation a_t release_all nothing" TEXT_TAKES, "release_all"},
    {"a struct in a text", 1,
     "operation a_t open status\n  parameter set pointer answer struct a_set - release_set\noperation a_t release_set nothing" TEXT_CONTEXT
     "  parameter set pointer answer struct a_set - -\n", NULL},
    {"one of the text with a parameter more", 1, TEXT_OPENS "operation a_t release_box nothing" TEXT_TAKES "  parameter why value input none int - -\n",
     "release_box"},
    {"one of the text without the context", 1, TEXT_OPENS "operation a_t release_box nothing\n  parameter box handle input none a_box - -\n", "release_box"},
    {"one of the text with the context alone", 1, TEXT_OPENS "operation a_t release_box nothing" TEXT_CONTEXT, "release_box"},
    {"one of the text with something for the context", 1,
     TEXT_OPENS "operation a_t release_box nothing\n  parameter why value input none int - -\n  parameter box handle input none a_box - -\n", "release_box"},
    {"one of the text of another type", 1, TEXT_OPENS "operation a_t release_box nothing" TEXT_CONTEXT "  parameter set handle input none a_set - -\n",
     "release_box"},
    {"one of the text that takes a struct for the handle", 1,
     TEXT_OPENS "operation a_t release_box nothing" TEXT_CONTEXT "  parameter box pointer input struct a_box - -\n", "release_box"},
    {"another name in the text", 1,
     "operation a_t open status\n  parameter box handle answer none a_box - shut\noperation a_t shut nothing" TEXT_TAKES, "shut"},
    {"no name behind the word in the text", 1,
     "operation a_t open status\n  parameter box handle answer none a_box - release_\noperation a_t release_ nothing" TEXT_TAKES, "release_"},
    {"one of the text that answers", 1, TEXT_OPENS "operation a_t release_box status" TEXT_TAKES, "release_box"},
    {"one the text names for what is handed in", 1,
     "operation a_t open status\n  parameter box handle input none a_box - release_box\noperation a_t release_box nothing" TEXT_TAKES, "release_box"},
};

static void judge_release(const release_case *judged_case) {
    world held = world_begun();
    const char *file = judged_case->is_text ? "a.contracts" : "include/core.h";
    const char *form = judged_case->is_text
                           ? "weivel-contracts 1\ncontract a.t 1\ndefinition a_t 1\noperation a_t read status\n%send 1\n"
                           : OWN_TYPES "typedef struct a_t {\n  int (*read)(void *c, int size);\n%s} a_t;\n";
    put(&held, file, formatted(form, ""));
    promote(&held);
    put(&held, file, formatted(form, judged_case->more));
    write_lists(&held, "", "used acme/core a_t.open one/loader:a.c two/chat:b.c\n");
    const char *wanted = judged_case->wanted == NULL ? NULL : formatted("offers 'a_t.%s'", judged_case->wanted);
    judged(&held, wanted, judged_case->what);
    world_end(&held);
}

static void takes_the_one_release_of_what_a_used_operation_hands_out(void) {
    for (size_t at = 0; at < sizeof RELEASES / sizeof RELEASES[0]; at++) {
        judge_release(&RELEASES[at]);
    }
}

static void allows_a_name_in_some_files_only(void) {
    world held = world_begun();
    char *tests = text_joined(held.repository, "/", "test");
    make_folder(tests);
    free(tests);
    write_lists(&held, "", "allow acme/core 1 acmebot in test/form because its format leaves later\n");
    put(&held, "test/form.c", "// acmebot\n");
    judged(&held, NULL, "an allowed name in the file it is allowed in");
    put(&held, "test/form.c", "// acmebot acmebot\n");
    judged(&held, "2 more 'acmebot' than on main", "more often than allowed there");
    put(&held, "test/form.c", "// acmebot\n");
    put(&held, "new.c", "// acmebot\n");
    judged(&held, "2 more 'acmebot' than on main", "and in another file beside it");
    remove(formatted("%s/test/form.c", held.repository));
    judged(&held, "1 more 'acmebot' than on main", "or only in another file");
    remove(formatted("%s/new.c", held.repository));
    git(&held, "mv old.c test/form.c");
    write_lists(&held, "", "allow acme/core 2 acmebot in test/form because its format leaves later\n");
    promote(&held);
    git(&held, "mv test/form.c old.c");
    judged(&held, "2 more 'acmebot' than on main", "or moved out of the files it is allowed in");
    promote(&held);
    write_lists(&held, "", "allow acme/core 1 acmebot in test/form because its format leaves later\n");
    git(&held, "mv old.c test/form.c");
    judged(&held, "'acmebot' stands more often in the files", "or moved into them past the bound");
    world_end(&held);
}

#define THROUGH "through acme/core a_table.settle "
#define FRAME "program/frame.c frame_register "
#define TWO_USERS "one/loader:a.c two/chat@next:b.c\n"
#define GIVEN "given acme/core program/frame.h one/loader:main.c two/chat:main.c\n"
#define REGISTERING "int frame_register(void) {\n    return settled(table());\n}\n"
#define IDLE "int frame_register(void) {\n    return 1;\n}\n"
#define SETTLING "static int settled(const a_table *held) {\n    return held->settle();\n}\n"

/** A checkout whose frame alone calls the operation its table has more, and gives a function to whoever links it. */
static world framed_world(void) {
    world held = world_begun();
    make_folder(formatted("%s/program", held.repository));
    make_folder(formatted("%s/test", held.repository));
    put(&held, "include/table.h", "typedef struct a_table {\n  int (*get)(void);\n} a_table;\n");
    put(&held, "program/frame.h", "int frame_register(void);\n");
    promote(&held);
    put(&held, "include/table.h",
        "typedef struct a_table {\n  int (*get)(void);\n  int (*settle)(void);\n} a_table;\n");
    put(&held, "program/frame.c", SETTLING REGISTERING);
    return held;
}

static void judged_through(const world *held, const char *through, const char *wanted, const char *what) {
    write_to(held->lists, "through.txt", through);
    judged(held, wanted, what);
}

static void takes_an_offer_two_use_through_a_file_of_the_core(void) {
    world held = framed_world();
    judged(&held, "nothing says who uses it", "an operation only the core repo calls");
    judged_through(&held, GIVEN THROUGH FRAME TWO_USERS, NULL, "the same, used by two through a function");
    commit(&held);
    judged(&held, NULL, "and once committed");
    put(&held, "include/table.h", "typedef struct a_table {\n  int (*get)(void);\n  int (*settle)(void);\n"
                                  "  int (*look)(void);\n} a_table;\n");
    judged(&held, "1 findings", "which answers for that operation alone");
    judged(&held, "offers 'a_table.look'", "and not for the one beside it");
    world_end(&held);
}

static void refuses_a_way_through_that_is_not_there(void) {
    world held = framed_world();
    judged_through(&held, THROUGH FRAME TWO_USERS, "no header through.txt says is given declares", "a function no header gives");
    judged_through(&held, GIVEN THROUGH "program/gone.c frame_register " TWO_USERS,
                   "program/gone.c: through.txt says it uses 'a_table.settle' for 'frame_register', but it is no source",
                   "a file that is not there");
    put(&held, "../lists/outside.c", SETTLING REGISTERING);
    judged_through(&held, GIVEN THROUGH "../lists/outside.c frame_register " TWO_USERS, "is no source",
                   "a file outside of the repo");
    put(&held, "program/other.c", IDLE "int for_one_vendor(a_table *held) {\n    return held->settle();\n}\n");
    judged_through(&held, GIVEN THROUGH "program/other.c frame_register " TWO_USERS, "comes to names the offer",
                   "a function of the file that it never comes to");
    judged_through(&held, GIVEN THROUGH "program/frame.c frame_other " TWO_USERS, "does not hold the body",
                   "a function the file does not have");
    put(&held, "program/frame.c", SETTLING "int frame_register(void);\nint other(void) {\n    return frame_register();\n}\n");
    judged_through(&held, GIVEN THROUGH FRAME TWO_USERS, "does not hold the body",
                   "a file that only calls the function");
    put(&held, "test/frame.c", SETTLING REGISTERING);
    put(&held, "program/frame.cpp", SETTLING REGISTERING);
    judged_through(&held, GIVEN THROUGH "test/frame.c frame_register " TWO_USERS, "is no source", "a file of the tests");
    judged_through(&held, GIVEN THROUGH "program/frame.cpp frame_register " TWO_USERS, "through.txt:2: neither", "no C file");
    world_end(&held);
}

static code_use use_of(const char *source) {
    return code_uses(source, "frame_register", "a_table", "settle");
}

/** Each file has the call somewhere, and the function never comes to it. */
static void looks_for_the_offer_only_where_the_function_comes_to(void) {
    static const char *const files[] = {
        IDLE "int for_one_vendor(a_table *held) {\n    return held->settle();\n}\n",
        SETTLING IDLE,
        SETTLING "int frame_register(void) {\n    return other()->settled;\n}\n",
        SETTLING "int frame_register(void) {\n    return other()-> settled(1) + here.settled(2);\n}\n",
        SETTLING "int frame_register(void) {\n#if 0\n    return settled(table());\n#endif\n    return 1;\n}\n",
        SETTLING "int frame_register(void) {\n#if 1\n    return 1;\n#else\n    return settled(table());\n#endif\n}\n",
        SETTLING "int frame_register(void) {\n    return 1; /* settled(table()) */\n}\n",
        SETTLING "int frame_register(void) {\n    return 1; // \\\n    settled(table());\n}\n",
        SETTLING "int frame_register(void) {\n%:if 0\n    return settled(table());\n%:endif\n    return 1;\n}\n",
        "static a_table *settle;\n" IDLE,
        "// held->settle() of a_table\n" IDLE,
    };
    static const char TWO_STEPS[] =
        "static int settled(const a_table *held);\nstatic int step(void) {\n    return settled(table());\n}\n"
        "#if defined(X)\nint frame_register(void) {\n    return 1;\n}\n#else\n"
        "int frame_register(void) {\n    return step();\n}\n#endif\n" SETTLING;
    for (size_t at = 0; at < sizeof files / sizeof files[0]; at++) {
        expect(use_of(files[at]) == USE_NONE, files[at]);
    }
    expect(use_of("#if 0\n" SETTLING REGISTERING "#endif\n") == USE_NO_BODY, "a function that is never compiled");
    expect(use_of(SETTLING REGISTERING) == USE_FOUND, "one step in the file");
    expect(use_of(TWO_STEPS) == USE_FOUND, "two steps in the file, on the one of two systems");
}

static void reads_which_header_gives_a_function(void) {
    static const char *const headers[] = {"static int frame_register(void);\n",
                                          "static inline int frame_register(void) {\n    return 1;\n}\n",
                                          "#if 0\nint frame_register(void);\n#endif\n",
                                          "// C:\\ \nint frame_register(void);\n",
                                          "/* int frame_register(void); */\n"};
    for (size_t at = 0; at < sizeof headers / sizeof headers[0]; at++) {
        expect(!code_declares(headers[at], "frame_register"), headers[at]);
    }
    expect(code_declares("int frame_register(void);\n", "frame_register"), "a header that gives it");
}

static void takes_no_header_without_two_who_include_it(void) {
    world held = framed_world();
    judged_through(&held, "given acme/core program/frame.h\n", "through.txt:1: neither",
                   "a header nobody is said to include");
    judged_through(&held, "given acme/core program/frame.h one/loader:a.c Acme/Core:b.c\n", "through.txt:1: neither",
                   "or one the repo itself does");
    world_end(&held);
}

static void asks_what_the_users_of_a_way_through_serve(void) {
    world held = framed_world();
    judged_through(&held, GIVEN THROUGH FRAME "one/loader:a.c two/unlisted:b.c\n",
                   "users.txt does not say what two/unlisted serves", "a way through for a repo that stands nowhere");
    judged_through(&held, "given acme/core program/frame.h one/unlisted:main.c two/chat:main.c\n",
                   "users.txt does not say what one/unlisted serves", "a header given to one");
    world_end(&held);
}

static void searched(const world *held, const char *through, const char *wanted, const char *what) {
    write_to(held->lists, "through.txt", through);
    judged_with(held, "outlived", "", wanted, what);
}

/** Makes what the checkout holds the tip of a branch on the server. */
static void pushed(const world *held, const char *branch) {
    commit(held);
    char *arguments = text_joined("update-ref refs/remotes/origin", "/", branch);
    char *whole = text_joined(arguments, " ", "HEAD");
    git(held, whole);
    free(whole);
    free(arguments);
}

#define WAYS GIVEN THROUGH FRAME TWO_USERS

static void finds_an_answer_that_outlived_its_offer(void) {
    world held = world_begun();
    pushed(&held, "development");
    write_lists(&held, "", "used acme/core core_read one/loader:a.c two/chat:b.c\n");
    searched(&held, "", NULL, "an offer both branches hold");
    put(&held, "include/core.h", "int core_other(void);\n");
    pushed(&held, "development");
    searched(&held, "", NULL, "one main still holds");
    promote(&held);
    searched(&held, "", "acme/core offers 'core_read' no more", "one neither holds");
    put(&held, "library.json", "{\"madeAtRunTime\": [{\"id\": \"v.live\", \"revision\": 1}]}");
    pushed(&held, "development");
    write_lists(&held, "", "used acme/core v.live one/loader:a.c two/chat:b.c\n");
    searched(&held, "", NULL, "a contract library.json alone tells of");
    git(&held, "update-ref -d refs/remotes/origin/development");
    searched(&held, "", "tells not what its development and its main hold", "a checkout without development");
    world_end(&held);
}

static void finds_a_way_through_nothing_needs(void) {
    world held = framed_world();
    pushed(&held, "development");
    searched(&held, WAYS, NULL, "a way through development holds");
    searched(&held, WAYS "given acme/core include/core.h one/loader:main.c two/chat:main.c\n",
             "include/core.h of acme/core declares no function", "a header given for nothing");
    put(&held, "program/frame.c", SETTLING IDLE);
    pushed(&held, "development");
    searched(&held, WAYS, "acme/core needs 'a_table.settle' no more for 'frame_register' of program/frame.c",
             "a function that calls the offer no more");
    put(&held, "program/frame.c", SETTLING REGISTERING);
    promote(&held);
    put(&held, "program/frame.c", SETTLING IDLE);
    pushed(&held, "development");
    searched(&held, WAYS, NULL, "while main still does");
    put(&held, "program/frame.c", SETTLING REGISTERING);
    put(&held, "include/table.h", "typedef struct a_table {\n  int (*get)(void);\n} a_table;\n");
    promote(&held);
    pushed(&held, "development");
    searched(&held, WAYS, "acme/core needs 'a_table.settle' no more", "an offer that is gone");
    git(&held, "rm -q program/frame.h");
    promote(&held);
    pushed(&held, "development");
    searched(&held, WAYS, "program/frame.h of acme/core declares no function", "a header that is gone");
    world_end(&held);
}

static void looks_on_a_branch_that_has_not_landed(void) {
    world held = framed_world();
    git(&held, "update-ref refs/remotes/origin/development HEAD");
    pushed(&held, "feature/frame");
    searched(&held, WAYS, "acme/core needs 'a_table.settle' no more", "a way through only a branch holds");
    searched(&held, WAYS "awaited acme/core feature/frame\n", NULL, "the same once that branch is awaited");
    searched(&held, WAYS "awaited acme/core feature/frame\nawaited acme/core feature/gone\n",
             "no answer needs feature/gone of acme/core, which is gone", "a branch awaited that is gone");
    pushed(&held, "development");
    searched(&held, WAYS "awaited acme/core feature/frame\n",
             "no answer needs feature/frame of acme/core, as each is true", "a branch awaited after it landed");
    searched(&held, "awaited acme/core\n", "through.txt:1: neither", "an awaited line without a branch");
    world_end(&held);
}

#define DRAWN_TEXT "weivel-contracts 1\ncontract a.drawn.0 1\n  answered-by drawn_table\ndefinition drawn 1\noperation drawn run status\nend 4\n"
#define DRAWN_WAY GIVEN "through acme/core a.drawn.0 " FRAME TWO_USERS
#define CALLS_BY_ID "int frame_register(void) {\n    return drawn(\"a.drawn.0\");\n}\n"

typedef struct {
    const char *what;
    const char *source;
} drawing_case;

static const drawing_case DRAWN[] = {
    {"the id as the argument of a call", "int frame_register(void) {\n    return drawn(\"a.drawn.0\");\n}\n"},
    {"as the second one", "int frame_register(void) {\n    return drawn(1, \"a.drawn.0\", 2);\n}\n"},
    {"of a member", "int frame_register(void) {\n    return held->drawn(\"a.drawn.0\");\n}\n"},
    {"of a call in a condition", "int frame_register(void) {\n    if (!drawn(\"a.drawn.0\")) return 0;\n}\n"},
    {"of a call that is an argument itself", "int frame_register(void) {\n    return more(1, drawn(\"a.drawn.0\"));\n}\n"},
    {"beside a comment", "int frame_register(void) {\n    return drawn(/* it */ \"a.drawn.0\");\n}\n"},
    {"in a function of the file it comes to", "static int step(void) {\n    return drawn(\"a.drawn.0\");\n}\n" "int frame_register(void) {\n    return step();\n}\n"},
    {"over spliced lines", "int frame_register(void) {\n    return dra\\\nwn(\"a.dra\\\r\nwn.0\");\n}\n"},
    {"in a body of digraphs", "int frame_register(void) <%\n    return drawn(\"a.drawn.0\");\n%>\n"},
};

static const drawing_case NOT_DRAWN[] = {
    {"the start of a longer literal", "int frame_register(void) {\n    return drawn(\"a.drawn.01\");\n}\n"},
    {"the end of a longer literal", "int frame_register(void) {\n    return drawn(\"b.a.drawn.0\");\n}\n"},
    {"a word of a sentence", "int frame_register(void) {\n    return drawn(\"no a.drawn.0 here\");\n}\n"},
    {"another spelling", "int frame_register(void) {\n    return drawn(\"A.Drawn.0\");\n}\n"},
    {"a literal another one follows", "int frame_register(void) {\n    return drawn(\"a.drawn.0\" /* and */ \"1\");\n}\n"},
    {"a literal behind another one", "int frame_register(void) {\n    return drawn(\"b.\" \"a.drawn.0\");\n}\n"},
    {"a name behind it", "int frame_register(void) {\n    return drawn(\"a.drawn.0\" MORE);\n}\n"},
    {"a name before it", "int frame_register(void) {\n    return drawn(MORE \"a.drawn.0\");\n}\n"},
    {"a call of a macro before it", "int frame_register(void) {\n    return drawn(MORE() \"a.drawn.0\");\n}\n"},
    {"a wide literal", "int frame_register(void) {\n    return drawn(L\"a.drawn.0\");\n}\n"},
    {"a comment", "int frame_register(void) {\n    return drawn(1 /* \"a.drawn.0\" */);\n}\n"},
    {"a comment that a splice continues", "int frame_register(void) {\n    // \\\n    drawn(\"a.drawn.0\");\n}\n"},
    {"the same with a blank behind the splice", "int frame_register(void) {\n    // C:\\ \r\n    drawn(\"a.drawn.0\");\n}\n"},
    {"a comment a splice begins", "int frame_register(void) {\n    /\\\n/ drawn(\"a.drawn.0\");\n}\n"},
    {"a comment that begins in a preprocessor line", "int frame_register(void) {\n    \n#pragma once /*\n    drawn(\"a.drawn.0\") */;\n}\n"},
    {"a half never compiled", "int frame_register(void) {\n    \n#if 0\n    drawn(\"a.drawn.0\");\n#endif\n    return 1;\n}\n"},
    {"one a digraph begins", "int frame_register(void) {\n    \n%:if 0\n    drawn(\"a.drawn.0\");\n%:endif\n    return 1;\n}\n"},
    {"one behind a comment", "int frame_register(void) {\n    \n/* no */ #if 0\n    drawn(\"a.drawn.0\");\n#endif\n    return 1;\n}\n"},
    {"one a splice begins", "int frame_register(void) {\n    \n#i\\\nf 0\n    drawn(\"a.drawn.0\");\n#endif\n    return 1;\n}\n"},
    {"a half never compiled below a backslash and a blank", "int frame_register(void) {\n    // C:\\ \n#if 0\n    drawn(\"a.drawn.0\");\n#endif\n    return 1;\n}\n"},
    {"an assertion of what a call answers", "int frame_register(void) {\n    static_assert(1, drawn(\"a.drawn.0\"));\n}\n"},
    {"the type of what a call answers", "int frame_register(void) {\n    typeof(drawn(\"a.drawn.0\")) held;\n}\n"},
    {"the alignment of what a call answers", "int frame_register(void) {\n    return alignof(drawn(\"a.drawn.0\"));\n}\n"},
    {"a macro right in front of the call", "#define LEAVE (void)sizeof\n" "int frame_register(void) {\n    LEAVE drawn(\"a.drawn.0\");\n}\n"},
    {"a function it never comes to", IDLE "int other(void) {\n    return drawn(\"a.drawn.0\");\n}\n"},
    {"the same behind a brace that is a digraph", "int frame_register(void) {\n    return 1;\n%>\nint other(void) <%\n    return drawn(\"a.drawn.0\");\n}\n"},
    {"a constant of the file", "static const char drawing[] = \"a.drawn.0\";\n" "int frame_register(void) {\n    return drawn(drawing);\n}\n"},
    {"a table of the file", "static const char *const drawings[] = {\"a.drawn.0\"};\n" "int frame_register(void) {\n    return drawn(drawings[0]);\n}\n"},
    {"a constant of the function", "int frame_register(void) {\n    const char *drawing = \"a.drawn.0\";\n}\n"},
    {"a preprocessor line in the function", "int frame_register(void) {\n    \n#pragma message(\"a.drawn.0\")\n    return 1;\n}\n"},
    {"the same words as code", "int frame_register(void) {\n    return drawn(a.drawn);\n}\n"},
    {"a define", "#define DRAWING \"a.drawn.0\"\n" "int frame_register(void) {\n    return drawn(DRAWING);\n}\n"},
    {"a macro that drops it", "#define drawn(x) 0\n" "int frame_register(void) {\n    return drawn(\"a.drawn.0\");\n}\n"},
    {"a macro without parentheses", "#define drawn (void)\n" "int frame_register(void) {\n    return drawn(\"a.drawn.0\");\n}\n"},
    {"a macro a splice defines", "#def\\\nine drawn(x) 0\n" "int frame_register(void) {\n    return drawn(\"a.drawn.0\");\n}\n"},
    {"a macro a digraph defines", "%:define drawn(x) 0\n" "int frame_register(void) {\n    return drawn(\"a.drawn.0\");\n}\n"},
    {"a macro defined behind a comment", "/* no */ # /* no */ define /* no */ drawn(x) 0\n" "int frame_register(void) {\n    return drawn(\"a.drawn.0\");\n}\n"},
    {"a macro that joins it", "#define drawn(x) other(\"b.\" x)\n" "int frame_register(void) {\n    return drawn(\"a.drawn.0\");\n}\n"},
    {"a macro that writes it out", "#define drawn(x) other(#x)\n" "int frame_register(void) {\n    return drawn(\"a.drawn.0\");\n}\n"},
    {"a macro that makes it wide", "#define drawn(x) other(L##x)\n" "int frame_register(void) {\n    return drawn(\"a.drawn.0\");\n}\n"},
    {"a macro around the call", "#define LEAVE(x)\n" "int frame_register(void) {\n    LEAVE(drawn(\"a.drawn.0\"));\n}\n"},
    {"a macro around the call as a member", "#define drawn(x) 0\n" "int frame_register(void) {\n    return held->drawn(\"a.drawn.0\");\n}\n"},
    {"its size", "int frame_register(void) {\n    return sizeof(\"a.drawn.0\");\n}\n"},
    {"its size without parentheses", "int frame_register(void) {\n    return sizeof \"a.drawn.0\";\n}\n"},
    {"the size of what a call answers", "int frame_register(void) {\n    return sizeof(drawn(\"a.drawn.0\"));\n}\n"},
    {"the same without parentheses", "int frame_register(void) {\n    return sizeof drawn(\"a.drawn.0\");\n}\n"},
    {"an assertion of the compiler", "int frame_register(void) {\n    _Static_assert(1, \"a.drawn.0\");\n}\n"},
    {"the same in its other spelling", "int frame_register(void) {\n    static_assert(1, \"a.drawn.0\");\n}\n"},
    {"a value nobody takes", "int frame_register(void) {\n    (void)\"a.drawn.0\";\n}\n"},
    {"a statement of its own", "int frame_register(void) {\n    \"a.drawn.0\";\n}\n"},
    {"an answer", "int frame_register(void) {\n    return(\"a.drawn.0\");\n}\n"},
    {"a condition", "int frame_register(void) {\n    if (\"a.drawn.0\") return 1;\n}\n"},
    {"one of its letters", "int frame_register(void) {\n    return drawn(\"a.drawn.0\"[0]);\n}\n"},
    {"a choice", "int frame_register(void) {\n    return drawn(1 ? 0 : \"a.drawn.0\");\n}\n"},
    {"a cast", "int frame_register(void) {\n    return drawn((const char *)\"a.drawn.0\");\n}\n"},
    {"parentheses of its own", "int frame_register(void) {\n    return drawn((\"a.drawn.0\"));\n}\n"},
    {"a list", "int frame_register(void) {\n    return drawn((const char *[]){\"a.drawn.0\"});\n}\n"},
    {"an index", "int frame_register(void) {\n    return drawn(held[\"a.drawn.0\"]);\n}\n"},
    {"a call through a pointer", "int frame_register(void) {\n    return (*drawn)(\"a.drawn.0\");\n}\n"},
};

static void takes_a_contract_only_by_its_id_in_a_call(void) {
    for (size_t at = 0; at < sizeof DRAWN / sizeof DRAWN[0]; at++) {
        expect(code_uses_text(DRAWN[at].source, "frame_register", "a.drawn.0") == USE_FOUND, DRAWN[at].what);
    }
    for (size_t at = 0; at < sizeof NOT_DRAWN / sizeof NOT_DRAWN[0]; at++) {
        expect(code_uses_text(NOT_DRAWN[at].source, "frame_register", "a.drawn.0") == USE_NONE, NOT_DRAWN[at].what);
    }
}

static void takes_a_contract_two_use_through_a_file(void) {
    world held = framed_world();
    git(&held, "checkout -q -- include/table.h");
    put(&held, "drawn.contracts", DRAWN_TEXT);
    put(&held, "program/frame.c", CALLS_BY_ID);
    judged_through(&held, DRAWN_WAY, NULL, "a contract the function names by its id");
    pushed(&held, "development");
    searched(&held, DRAWN_WAY, NULL, "and development holds");
    put(&held, "program/frame.c", IDLE);
    judged_through(&held, DRAWN_WAY, "comes to names the offer", "one it does not name");
    world_end(&held);
    held = framed_world();
    put(&held, "program/frame.c", "int frame_register(void) {\n    return drawn(\"a_table.settle\");\n}\n");
    judged_through(&held, GIVEN THROUGH FRAME TWO_USERS, "comes to names the offer",
                   "an operation is no contract, so no literal names it");
    world_end(&held);
}

#define OTHER_TEXT "weivel-contracts 1\ncontract a.other 1\n  answered-by other_table\ndefinition other 1\noperation other run status\nend 4\n"

static void takes_the_getter_a_used_contract_names(void) {
    world held = world_begun();
    put(&held, "drawn.contracts", DRAWN_TEXT);
    put(&held, "other.contracts", OTHER_TEXT);
    put(&held, "include/core.h", "int core_read(void);\nconst void *drawn_table(void);\n");
    judged(&held, "offers 'drawn_table'", "the getter of a contract without users");
    write_lists(&held, "", "used acme/core a.other one/loader:a.c two/chat:b.c\n");
    judged(&held, "offers 'drawn_table'", "the getter another contract than the used one names");
    write_lists(&held, "", "used acme/core a.other one/loader:a.c two/chat:b.c\nused acme/core a.drawn.0 one/loader:a.c two/chat:b.c\n");
    judged(&held, NULL, "the getter of a contract two different ones use");
    put(&held, "include/core.h", "int core_read(void);\nconst void *drawn_table(void);\nconst void *drawn_table_of(void);\nconst void *a_drawn_0(void);\n");
    judged(&held, "offers 'drawn_table_of'", "a function whose name only begins like it");
    judged(&held, "offers 'a_drawn_0'", "a function called like the contract");
    judged(&held, "2 findings", "and the getter itself is none of them");
    put(&held, "include/core.h", "int core_read(void);\nconst void *drawn_table(void);\n");
    put(&held, "drawn.contracts", "weivel-contracts 1\ncontract a.drawn.0 1\n  provided-by-plugins\ndefinition drawn 1\noperation drawn run status\nend 4\n");
    judged(&held, "offers 'drawn_table'", "a contract that names no getter");
    put(&held, "drawn.contracts", "weivel-contracts 1\ncontract a.drawn.0 1\n  provided-by-plugins\ndefinition drawn 1\n  answered-by drawn_table\noperation drawn run status\nend 5\n");
    judged(&held, "offers 'drawn_table'", "a getter named elsewhere than right below the contract");
    make_folder(formatted("%s/test", held.repository));
    put(&held, "test/made_up.contracts", DRAWN_TEXT);
    judged(&held, "offers 'drawn_table'", "a getter only a text made up for a test names");
    world_end(&held);
}

typedef struct {
    const char *what;
    const char *header;
    int is_getter;
} getter_case;

static const getter_case GETTERS[] = {
    {"a prototype", "const void *drawn_table(void);\n", 1},
    {"one a macro exports", "#if defined(X)\n#define AN_API\n#endif\nAN_API const void *drawn_table(void);\n", 1},
    {"one among others in braces", "extern \"C\" {\nconst void * drawn_table ( void ) ;\n}\n", 1},
    {"a function that takes and answers something else", "int drawn_table(const char *key, int seat);\n", 0},
    {"one that takes something", "const void *drawn_table(int seat);\n", 0},
    {"one that takes something without a name", "const void *drawn_table(void *);\n", 0},
    {"one that does not say what it takes", "const void *drawn_table();\n", 0},
    {"one that answers what may be written", "void *drawn_table(void);\n", 0},
    {"one that answers a type", "const drawn *drawn_table(void);\n", 0},
    {"one that answers a pointer more", "const void **drawn_table(void);\n", 0},
    {"one that answers nothing", "void drawn_table(void);\n", 0},
    {"a pointer to a function", "const void *(*drawn_table)(void);\n", 0},
    {"one of the file alone", "static const void *drawn_table(void);\n", 0},
    {"one with a body", "inline const void *drawn_table(void) {\n    return 0;\n}\n", 0},
    {"a second declaration of another shape", "const void *drawn_table(void);\nint drawn_table(int seat);\n", 0},
};

static void takes_only_a_function_with_the_shape_of_a_getter(void) {
    world held = world_begun();
    put(&held, "drawn.contracts", DRAWN_TEXT);
    write_lists(&held, "", "used acme/core a.drawn.0 one/loader:a.c two/chat:b.c\n");
    for (size_t at = 0; at < sizeof GETTERS / sizeof GETTERS[0]; at++) {
        put(&held, "include/getter.h", GETTERS[at].header);
        judged(&held, GETTERS[at].is_getter ? NULL : "offers 'drawn_table'", GETTERS[at].what);
    }
    put(&held, "include/getter.h", GETTERS[0].header);
    put(&held, "again.contracts", DRAWN_TEXT);
    judged(&held, NULL, "a contract told in two texts alike");
    put(&held, "again.contracts", "weivel-contracts 1\ncontract a.drawn.0 1\n  answered-by other_table\ndefinition drawn 1\nend 4\n");
    judged(&held, "offers 'drawn_table'", "a contract told in two texts with different getters");
    put(&held, "again.contracts", "weivel-contracts 1\ncontract a.drawn.0 1\n  provided-by-plugins\ndefinition drawn 1\nend 4\n");
    judged(&held, "offers 'drawn_table'", "one the other text gives no getter");
    remove(formatted("%s/again.contracts", held.repository));
    put(&held, "drawn.contracts", "weivel-contracts 1\ncontract a.drawn.0 1\n  answered-by drawn_table\n  answered-by other_table\ndefinition drawn 1\nend 5\n");
    judged(&held, "offers 'drawn_table'", "a contract with two getters");
    put(&held, "drawn.contracts", "weivel-contracts 1\ncontract a.drawn.0 1\n  answered-by drawn_table other_table\ndefinition drawn 1\nend 4\n");
    judged(&held, "offers 'drawn_table'", "a line that names two");
    world_end(&held);
}

static void takes_the_getter_of_a_contract_used_through_a_file(void) {
    world held = framed_world();
    git(&held, "checkout -q -- include/table.h");
    put(&held, "drawn.contracts", DRAWN_TEXT);
    put(&held, "include/core.h", "int core_read(void);\nconst void *drawn_table(void);\n");
    put(&held, "program/frame.c", CALLS_BY_ID);
    judged_through(&held, DRAWN_WAY, NULL, "the getter of a contract used through a function");
    put(&held, "program/frame.c", IDLE);
    judged_through(&held, DRAWN_WAY, "offers 'drawn_table'", "but not where that way is not there");
    world_end(&held);
}

static void refuses_a_line_for_a_repo_that_is_no_core_repo(void) {
    static const struct {
        const char *answers;
        const char *through;
        const char *wanted;
    } cases[] = {
        {"used acme/other core_read one/loader:a.c two/chat:b.c\n", "", "answers.txt: acme/other is no core repo"},
        {"used other/high core_read one/loader:a.c two/chat:b.c\n", "", "answers.txt: other/high is no core repo"},
        {"allow acme/other 1 acmebot because its format leaves later\n", "", "answers.txt: acme/other is no core repo"},
        {"", "given acme/other program/frame.h one/loader:a.c two/chat:b.c\n", "through.txt: acme/other is no core repo"},
        {"", "through acme/other a.b program/frame.c f one/loader:a.c two/chat:b.c\n",
         "through.txt: acme/other is no core repo"},
        {"", "awaited acme/other feature/frame\n", "through.txt: acme/other is no core repo"},
    };
    world held = world_begun();
    pushed(&held, "development");
    for (size_t at = 0; at < sizeof cases / sizeof cases[0]; at++) {
        write_lists(&held, "", cases[at].answers);
        searched(&held, cases[at].through, cases[at].wanted, cases[at].wanted);
    }
    world_end(&held);
}

static void hands_no_branch_to_a_shell(void) {
    static const char *const branches[] = {"a>ran", "a|git", "a;git", "a&git", "`git`", "$(git)", "%PATH%", "a\"b", "-a", "a..b"};
    world held = world_begun();
    text ran = {0};
    pushed(&held, "development");
    remove("ran");
    for (size_t at = 0; at < sizeof branches / sizeof branches[0]; at++) {
        char *through = formatted("awaited acme/core %s\n", branches[at]);
        searched(&held, through, "through.txt:1: neither", branches[at]);
        free(through);
    }
    expect(file_read("ran", &ran) != FILE_READ, "a branch that a shell would have run");
    text_release(&ran);
    write_to(held.lists, "layers.txt", "layer core\nrepo core git:1111 acme/core;git core\n");
    searched(&held, "", "layers.txt:2: no layer", "a repo of such a name in layers.txt");
    world_end(&held);
}

static void refuses_users_that_are_not_two_others(void) {
    static const char *const users[] = {"one/loader:a.c one/loader:b.c\n", "one/acmebot-loader:a.c two/acmebot-proxy:b.c\n",
                                        "acme/core:program/other.c two/chat:b.c\n", "ACME/Core:program/other.c two/chat:b.c\n",
                                        "one/loader:a.c One/Loader:b.c\n", "one/loader:a.c\n",
                                        "one/loader:a.c two/chat:b.c of a.words\n"};
    world held = framed_world();
    for (size_t at = 0; at < sizeof users / sizeof users[0]; at++) {
        char *through = text_joined(GIVEN THROUGH FRAME, "", users[at]);
        judged_through(&held, through, "through.txt:2: neither", users[at]);
        free(through);
    }
    remove(formatted("%s/through.txt", held.lists));
    judged(&held, "holds no usable", "lists without the file");
    world_end(&held);
}

static void prints_the_users_of_a_way_through(void) {
    world held = framed_world();
    text said = {0};
    char *output = text_joined(held.folder, "/", "users.txt");
    write_to(held.lists, "through.txt", GIVEN "given acme/core include/acme/core_frame.h one/loader:b.c two/chat@next:b.c\n" THROUGH FRAME TWO_USERS);
    run_or_stop(formatted(QUOTED("\"%s\" users \"%s\" > \"%s\""), checker, held.lists, output));
    file_read(output, &said);
    char *lines = without_returns(said.bytes);
    expect(strcmp(lines, "one/loader HEAD main.c - program/frame.h - through.txt\ntwo/chat HEAD main.c - program/frame.h - through.txt\n"
                         "one/loader HEAD b.c - acme/coreframe.h - through.txt\ntwo/chat next b.c - acme/coreframe.h - through.txt\n"
                         "one/loader HEAD a.c - frameregister - through.txt\ntwo/chat next b.c - frameregister - through.txt\n") == 0,
           "the users of a header and of a way through, by what they name");
    free(lines);
    free(output);
    text_release(&said);
    world_end(&held);
}

static void reads_paths_that_look_like_an_answer_of_git(void) {
    world held = world_begun();
    char *folder = text_joined(held.repository, "/", "turned");
    make_folder(folder);
    put(&held, "turned/deep.c", "// acmebot\n// acmebot\n");
    promote(&held);
    put(&held, "a blob 4000000000.txt", "\n");
    put(&held, "old.c", "// AcmeBot\n// acmebot\n\n");
    judged(&held, NULL, "a new file named like the heading of an object");
    git(&held, "rm -q -r turned");
    put(&held, "turned", "\n");
    judged(&held, NULL, "a folder that became a file");
    free(folder);
    world_end(&held);
}

static void refuses_what_it_cannot_read(void) {
    static const char hidden[] = {'i', 'n', 't', 0, ';'};
    world held = world_begun();
    char *path = text_joined(held.repository, "/", "nul.c");
    FILE *file = fopen(path, "wb");
    expect(file != NULL && fwrite(hidden, 1, sizeof hidden, file) == sizeof hidden && fclose(file) == 0, "written");
    judged(&held, "nul.c: holds a NUL byte", "a NUL byte in a source");
    remove(path);
    free(path);
    git(&held, "update-index --add --cacheinfo 160000,1111111111111111111111111111111111111111,module");
    char *module = text_joined(held.repository, "/", "module");
    make_folder(module);
    judged(&held, "module: cannot be read", "a repo inside the repo");
    free(module);
    world_end(&held);
}

static void refuses_a_dependency_above(void) {
    world held = world_begun();
    put(&held, "repo.json", "{\"dependencies\": [{\"id\": \"git:2222\"}]}");
    judged(&held, "repo.json: holds git:2222, other/high", "a repo of a layer above");
    put(&held, "repo.json", "{\"dependencies\": [{\"id\": \"git:3333\"}]}");
    judged(&held, "places nowhere", "a repo no layer lists");
    world_end(&held);
}

#define LOW "{\"id\": \"git:1111\", \"at\": [{\"url\": \"https://host.invalid/other/low.git\", \"number\": \"github:1\"}], \"commit\": \"c\"}"
#define BY_URL "{\"url\": \"https://host.invalid/high/part.git\", \"commit\": \"c\"}"
#define NO_LAYER "by url tells no layer"

/** What names a repo by url alone is refused, whatever else of the file reads `at` or holds an id. */
static void refuses_a_repo_by_url_alone(void) {
    static const char *const files[] = {
        "{\"dependencies\": [" BY_URL "]}",
        "{\"dependencies\": [" LOW ", " BY_URL "]}",
        "{\"dependencies\": [" BY_URL ", " LOW "]}",
        "{\"name\": \"at\", \"dependencies\": [" LOW ", " BY_URL "]}",
        "{\"description\": \"at\", \"dependencies\": [" LOW ", " BY_URL "]}",
        "{\"description\": \"it is \\\"at\", \"homepage\": \"git:1111\", \"dependencies\": [" BY_URL "]}",
        "{\"access\": {\"at\": \"git:1111\"}, \"dependencies\": [" BY_URL "]}",
        "{\"access\": {\"id\": \"git:1111\"}, \"dependencies\": [{\"at\": [{\"url\": \"https://host.invalid/x\"}]}]}",
        "{\"dependencies\": [" LOW ", {\"path\": \"at\", \"url\": \"https://host.invalid/x\"}]}",
        "{\"name\": \"at\", \"homes\": [{\"url\": \"https://host.invalid/high\"}], \"dependencies\": [" LOW "]}",
        "{\"name\": \"at\", \"org\": {\"memberOf\": {\"url\": \"https://host.invalid/high\"}}, \"dependencies\": [" LOW "]}",
        "{\"name\": \"at\", \"org\": {\"parent\": {\"url\": \"https://host.invalid/high\"}}, \"dependencies\": [" LOW "]}",
        "{\"dependencies\": [{\"id\": \"git:1111\", \"at\": [], \"url\": \"https://host.invalid/x\"}]}",
        "{\"dependencies\": [{\"id\": \"git:1111\", \"at\": {\"url\": \"https://host.invalid/x\"}}]}",
        "{\"dependencies\": [{\"id\": \"git:1111\", \"at\": [[{\"url\": \"https://host.invalid/x\"}]]}]}",
        "{\"dependencies\": [{\"id\": \"git:1111\", \"at\": [{\"url\": {\"url\": \"https://host.invalid/x\"}}]}]}",
        "{\"id\": \"git:1111\", \"at\": [{\"url\": \"https://host.invalid/x\"}]}",
        "{\"dependencies\": [{\"at\": [{\"url\": \"https://host.invalid/x\"}]}]}",
        "{\"dependencies\": [{\"id\": \"local:part\", \"at\": [{\"url\": \"https://host.invalid/x\"}]}]}",
    };
    world held = world_begun();
    for (size_t at = 0; at < sizeof files / sizeof *files; at++) {
        put(&held, "repo.json", files[at]);
        judged(&held, NO_LAYER, files[at]);
    }
    world_end(&held);
}

static void refuses_a_repo_json_that_hides_a_repo(void) {
    static const struct {
        const char *file;
        const char *refusal;
    } cases[] = {
        {"{\"dependencies\": [{\"id\": \"local:part\", \"commit\": \"c\"}]}", "an id that is not `git:<commit>` tells no layer"},
        {"{\"dependencies\": [{\"id\": 1, \"commit\": \"c\"}]}", "an id that is not `git:<commit>` tells no layer"},
        {"{\"org\": {\"parent\": {\"id\": \" git:2222\"}}}", "an id that is not `git:<commit>` tells no layer"},
        {"{\"dependencies\": [{\"id\": \"\\u0067it:2222\", \"commit\": \"c\"}]}", "writes a letter as an escape"},
        {"{\"dependencies\": [{\"id\": \"\\u0067it:2222\", \"commit\": \"c\"}]}", "an id that is not `git:<commit>` tells no layer"},
        {"{\"dependencies\": [{\"\\u0075rl\": \"https://host.invalid/x\"}]}", "can be read in two ways"},
        {"{\"dependencies\": [{\"id\": \"git:1111\", \"at\": [{\"url\": \"https://a.invalid\"}], \"at\": [{\"url\": \"https://b.invalid\"}]}]}",
         "can be read in two ways"},
        {"{\"dependencies\": [{\"url\": \"https://host.invalid/x\"}]", "is no JSON"},
        {"{\"dependencies\": [{\"id\": \"git:2222\", \"at\": [{\"url\": \"https://host.invalid/x\"}]}]}", "holds git:2222, other/high"},
        {"{\"implements\": [{\"id\": \"git:3333\", \"at\": [{\"url\": \"https://host.invalid/x\"}]}]}", "places nowhere"},
        {"{\"dependencies\": [{\"id\": \"git:1111\", \"at\": [{\"url\": \"https://host.invalid/acmebot/x\"}]}]}", "acmebot"},
    };
    world held = world_begun();
    for (size_t at = 0; at < sizeof cases / sizeof *cases; at++) {
        put(&held, "repo.json", cases[at].file);
        judged(&held, cases[at].refusal, cases[at].file);
    }
    world_end(&held);
}

static void passes_a_repo_json_of_ids(void) {
    static const char *const files[] = {
        "{\"format\": 4, \"dependencies\": [" LOW "]}",
        "{\"format\": 4, \"id\": \"local:core\", \"description\": \"at\", \"dependencies\": [" LOW "]}",
        "{\"dependencies\": [{\"at\": [{\"url\": \"https://[::1]/x\"}, {\"url\": \"https://host.invalid/y\"}], \"id\": \"git:1111\"}]}",
        "{\"implements\": [{\"id\": \"git:1111\", \"at\": [{\"url\": \"https://host.invalid/x\"}], \"standards\": [{\"name\": \"docs\", \"version\": 1}]}]}",
        "{\"format\": 3, \"description\": \"at\", \"dependencies\": [{\"id\": \"git:1111\", \"at\": [\"github:1\"], \"path\": \"at\"}]}",
        "{\"format\": 3, \"topics\": [\"at\"], \"dependencies\": []}",
    };
    world held = world_begun();
    for (size_t at = 0; at < sizeof files / sizeof *files; at++) {
        put(&held, "repo.json", files[at]);
        judged(&held, NULL, files[at]);
    }
    world_end(&held);
}

static void prints_the_users_to_look_for(void) {
    static const struct {
        const char *answer;
        const char *wanted;
    } cases[] = {
        {"used acme/core a_table.get_all one/x:a.c two/y@next:b.c", "one/x HEAD a.c getall atable - answers.txt\ntwo/y next b.c getall atable - answers.txt\n"},
        {"used acme/core words.count one/x:a.c two/y:b.c of a.words", "one/x HEAD a.c count words a.words answers.txt\n"},
        {"used acme/core a.words one/x:a.c two/y:b.c", "one/x HEAD a.c - a.words - answers.txt\n"},
        {"used acme/core a.facts/facts one/x:a.c two/y:b.c", "one/x HEAD a.c facts a.facts - answers.txt\n"},
    };
    for (size_t at = 0; at < sizeof cases / sizeof cases[0]; at++) {
        world held = world_begun();
        text said = {0};
        char *output = text_joined(held.folder, "/", "users.txt");
        write_lists(&held, "", cases[at].answer);
        run_or_stop(formatted(QUOTED("\"%s\" users \"%s\" > \"%s\""), checker, held.lists, output));
        file_read(output, &said);
        char *lines = without_returns(said.bytes);
        expect(strstr(lines, cases[at].wanted) == lines, cases[at].answer);
        free(lines);
        free(output);
        text_release(&said);
        world_end(&held);
    }
}

static void sees_a_rewritten_history_in_the_totals(void) {
    world held = world_begun();
    char *totals = text_joined(held.folder, "/", "totals.txt");
    write_to(held.folder, "totals.txt", "total acme/core 2 acmebot\n");
    judged_with(&held, "totals", totals, NULL, "the count of the day before");
    write_to(held.folder, "totals.txt", "total acme/core 1 acmebot\n");
    judged_with(&held, "totals", totals, "holds 'acmebot' 2 times and held it 1 times", "more than the day before");
    write_lists(&held, "", "allow acme/core 2 acmebot because the cleanup broke the start\n");
    judged_with(&held, "totals", totals, NULL, "a rise somebody allowed");
    write_lists(&held, "", "allow acme/core 1 acmebot in docs/ because its format leaves later\n");
    judged_with(&held, "totals", totals, "holds 'acmebot' 2 times and held it 1 times", "a rise outside the files allowed");
    write_lists(&held, "", "allow acme/core 1 acmebot in old because its format leaves later\n");
    judged_with(&held, "totals", totals, "more than the 1 times allowed in old", "more than allowed in some files");
    write_lists(&held, "", "allow acme/core 2 acmebot in old because its format leaves later\n");
    judged_with(&held, "totals", totals, NULL, "as often as allowed there");
    free(totals);
    world_end(&held);
}

static void judges_nothing_without_a_main(void) {
    world held = world_begun();
    git(&held, "update-ref -d refs/remotes/origin/main");
    judged(&held, "knows no origin/main", "a checkout without main");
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
    reads_wide_text_and_looks_for_no_words_in_binaries(&names, forebay);
    names_a_layer_only_below_it(&names, &layers);
    names_release(&names);
    layers_release(&layers);
    reads_a_header();
    reads_a_header_with_conditions();
    reads_a_line_as_far_as_it_goes();
    reads_a_reader();
    reads_a_text_of_contracts();
    reads_a_declaration();
    tells_what_is_new();
    refuses_every_new_name();
    lets_honest_work_pass();
    holds_main_to_what_it_reached();
    judges_main_by_the_commit_before();
    asks_no_commit_for_a_newer_name();
    asks_who_uses_what_is_offered_anew();
    counts_users_by_what_they_serve();
    asks_what_the_users_of_an_offer_serve();
    asks_who_uses_what_a_text_offers();
    takes_the_one_release_of_what_a_used_operation_hands_out();
    allows_a_name_in_some_files_only();
    takes_an_offer_two_use_through_a_file_of_the_core();
    refuses_a_way_through_that_is_not_there();
    looks_for_the_offer_only_where_the_function_comes_to();
    reads_which_header_gives_a_function();
    takes_no_header_without_two_who_include_it();
    asks_what_the_users_of_a_way_through_serve();
    finds_an_answer_that_outlived_its_offer();
    finds_a_way_through_nothing_needs();
    looks_on_a_branch_that_has_not_landed();
    takes_a_contract_only_by_its_id_in_a_call();
    takes_a_contract_two_use_through_a_file();
    takes_the_getter_a_used_contract_names();
    takes_only_a_function_with_the_shape_of_a_getter();
    takes_the_getter_of_a_contract_used_through_a_file();
    refuses_a_line_for_a_repo_that_is_no_core_repo();
    hands_no_branch_to_a_shell();
    refuses_users_that_are_not_two_others();
    prints_the_users_of_a_way_through();
    reads_paths_that_look_like_an_answer_of_git();
    refuses_what_it_cannot_read();
    refuses_a_dependency_above();
    refuses_a_repo_by_url_alone();
    refuses_a_repo_json_that_hides_a_repo();
    passes_a_repo_json_of_ids();
    prints_the_users_to_look_for();
    sees_a_rewritten_history_in_the_totals();
    judges_nothing_without_a_main();
    printf("%d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
