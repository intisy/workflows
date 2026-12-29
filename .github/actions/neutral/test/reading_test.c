#include "reading_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "code.h"
#include "harness.h"
#include "layers.h"
#include "names.h"
#include "novelty.h"
#include "say.h"
#include "uses.h"

/* The names of a list made up for the tests, on single lines. */

static const char NAMES[] = "layer letters acmebot unless lantern\nlayer letters wide-ox\nlayer letters plume.dev\n"
                            "layer words zub* unless partition\nlayer words tonal unless codec\nlayer words made model\n"
                            "layer letters layer\nbelow letters below\n"
                            "same acmebot tonal made-model\nsame wide-ox\n";

static name_list names_of(const char *folder, const char *bytes, int *is_read) {
    text_list layers = {0};
    name_list names = {0};
    list_append(&layers, "below", 5);
    list_append(&layers, "layer", 5);
    char *path = text_joined(folder, "/", "names.txt");
    write_to(folder, "names.txt", bytes);
    *is_read = names_read(path, &layers, &names);
    free(path);
    list_release(&layers);
    return names;
}

static size_t hits_in(const name_list *names, size_t layer, const char *path, const char *bytes, size_t length) {
    hit_list hits = {0};
    names_find(names, layer, path, bytes, length, &hits);
    size_t count = hits.count;
    hits_release(&hits);
    return count;
}

static void finds_names_in_every_spelling(const name_list *names) {
    static const char *const NAMED[] = {"/* as AcmeBot wants it */", "ACME_BOT_HOME", "myacmebothelper", "Wide OX", "WIDE_OXKEY", "wideOXFormat",
                                        "wide-ox", "plume.dev", "toZubModel()", "zub-4x", "ZUB4", "zuboss", "a made-model", "MadeModel", "int tonal_model;"};
    static const char *const ORDINARY[] = {"Acmebot Lantern", "a ZUB partition", "tonal codec", "grazubel", "wide the oxen", "plumeXdev", "the model made it",
                                           "\"sha512-abcdefghij/zub+tonal/zub+zub/0123456789abcdefghijklmnop==\""};
    static const char WIDE[] = {'A', 0, 'c', 0, 'm', 0, 'e', 0, 'b', 0, 'o', 0, 't', 0};
    static const char MIXED[] = {0, 1, 'z', 'u', 'b', 2};
    for (size_t at = 0; at < sizeof NAMED / sizeof NAMED[0]; at++) {
        expect(hits_in(names, 0, "some.c", NAMED[at], strlen(NAMED[at])) > 0, NAMED[at]);
    }
    for (size_t at = 0; at < sizeof ORDINARY / sizeof ORDINARY[0]; at++) {
        expect(hits_in(names, 0, "some.c", ORDINARY[at], strlen(ORDINARY[at])) == 0, ORDINARY[at]);
    }
    expect(hits_in(names, 0, "some.c", WIDE, sizeof WIDE) == 1, "a name in a text of two bytes a letter");
    expect(hits_in(names, 0, "some.c", MIXED, sizeof MIXED) == 1, "a NUL byte in a source hides no name");
    expect(hits_in(names, 0, "some.png", MIXED, sizeof MIXED) == 0, "three letters in a binary are no name");
    expect(hits_in(names, 1, "some.c", "layer below", 11) == 1 && hits_in(names, 0, "some.c", "layer below", 11) == 2,
           "a layer may hold its own name and none above");
}

static void joins_names_that_mean_the_same(const name_list *names) {
    size_t first = names_place(names, "acmebot");
    expect(names->items[names_place(names, "tonal")].meaning == names->items[first].meaning, "a name of the line");
    expect(names->items[names_place(names, "made-model")].meaning == names->items[first].meaning, "and one more of it");
    expect(names->items[names_place(names, "wide-ox")].meaning != names->items[first].meaning, "but no other");
    expect(names_place(names, "layer") == names->count && names_place(names, "gone") == names->count,
           "a layer and a word of no line are no application");
}

static void refuses_a_list_with_a_bad_line(const char *folder) {
    static const char *const BAD[] = {"", "# none\n", "layer letters\n", "layer letters acmebot\nother letters rival\n",
                                      "layer letters acmebot\nallow acme/core 1 acmebot because it is late\n", "layer letters acmebot\nsame\n",
                                      "layer letters acmebot\nsame acmebot rival\n", "layer letters acmebot\nlayer letters rival\nsame acmebot\nsame rival acmebot\n", "layer letters acmebot\nlayer letters layer\nsame acmebot layer\n"};
    for (size_t at = 0; at < sizeof BAD / sizeof BAD[0]; at++) {
        int is_read = 1;
        name_list names = names_of(folder, BAD[at], &is_read);
        expect(!is_read, BAD[at]);
        names_release(&names);
    }
}

static void refuses_layers_with_a_bad_line(const char *folder) {
    static const struct {
        const char *bytes;
        int is_read;
    } CASES[] = {{"layer a\nrepo a git:1 acme/core core\nlook acme\n", 1},
                 {"layer a\nrepo a git:1 acme/core core\n", 0},
                 {"layer a\nlook acme\n", 0},
                 {"layer a\nrepo a git:1 acme/core core\nlook acme/core\n", 0},
                 {"layer a\nrepo a git:1 acme/core core\nlook $(git)\n", 0},
                 {"layer a\nrepo a git:1 acme/core;git core\nlook acme\n", 0},
                 {"layer a\nrepo a git:1 acme/core core\nlook acme\nused a.b x.c\n", 0}};
    char *path = text_joined(folder, "/", "layers.txt");
    for (size_t at = 0; at < sizeof CASES / sizeof CASES[0]; at++) {
        layer_map layers = {0};
        write_to(folder, "layers.txt", CASES[at].bytes);
        expect(layers_read(path, &layers) == CASES[at].is_read, CASES[at].bytes);
        layers_release(&layers);
    }
    free(path);
}

typedef struct {
    const char *bytes;
    /** What the refusal says, NULL where it is read. */
    const char *why;
} uses_case;

static const uses_case USES[] = {
    {"serves acmebot\n", NULL},
    {"# why\n\nserves acmebot wide-ox\r\nused a_b src/a.c+src/b.ts of a.words.1 at feature/x-1\r\n", NULL},
    {"serves nothing\nused a.words use.c at next\nused a.b use.c of a.words\n", NULL},
    {"", "no line `serves"},
    {"used a_b use.c\n", "no line `serves"},
    {"serves nothing\nused a/b.h:a_b use.c\nused a/b.h:a_c use.c+b.c at next\n", NULL},
    {"serves acmebot\nused a/b.h use.c\n", "nor, for a header, `used <header>:<function> <file>[+<file>] [at <branch>]`"},
    {"serves acmebot\nused a/b.h: use.c\n", "line 2 is neither"},
    {"serves acmebot\nused a/b.h:a_b+a_c use.c\n", "line 2 is neither"},
    {"serves acmebot\nused a/b.h:a_b:a_c use.c\n", "line 2 is neither"},
    {"serves acmebot\nused a/$b.h:a_b use.c\n", "line 2 is neither"},
    {"serves acmebot\nused a/b.h:a_b use.c of a.words\n", "line 2 is neither"},
    {"serves acmebot\nused a.words:a_b use.c\n", "line 2 is neither"},
    {"serves acmebot\nused a.words: use.c\n", "line 2 is neither"},
    {"serves\n", "line 1 is no single"},
    {"serves acmebot\nserves acmebot\n", "line 2 is no single"},
    {"serves acmebto\n", "line 1 is no single"},
    {"serves layer\n", "line 1 is no single"},
    {"serves tonal\n", "names.txt knows these applications: acmebot, wide-ox. A new one is one `same` line there"},
    {"serves plume.dev\n", "names.txt knows these applications"},
    {"serves nothing acmebot\n", "line 1 is no single"},
    {"serves acmebot\nallow a_b use.c\n", "line 2 is neither"},
    {"serves acmebot\nused a_b\n", "line 2 is neither"},
    {"serves acmebot\nused a_b a.c+b.c+c.c\n", "line 2 is neither"},
    {"serves acmebot\nused a_b a.c+\n", "line 2 is neither"},
    {"serves acmebot\nused a_b ../a.c\n", "line 2 is neither"},
    {"serves acmebot\nused a_b /a.c\n", "line 2 is neither"},
    {"serves acmebot\nused a_b -a.c\n", "line 2 is neither"},
    {"serves acmebot\nused a_b `git`.c\n", "line 2 is neither"},
    {"serves acmebot\nused a_b a\"b.c\n", "line 2 is neither"},
    {"serves acmebot\nused a$b use.c\n", "line 2 is neither"},
    {"serves acmebot\nused a_b use.c at\n", "line 2 is neither"},
    {"serves acmebot\nused a_b use.c at $(git)\n", "line 2 is neither"},
    {"serves acmebot\nused a_b use.c at -next\n", "line 2 is neither"},
    {"serves acmebot\nused a_b use.c at a..b\n", "line 2 is neither"},
    {"serves acmebot\nused a_b use.c at next of a.words\n", "line 2 is neither"},
    {"serves acmebot\nused a_b use.c of a;b\n", "line 2 is neither"},
    {"serves acmebot\nused a_b use.c why\n", "line 2 is neither"},
};

static void reads_what_a_repo_says_it_uses(const name_list *names) {
    for (size_t at = 0; at < sizeof USES / sizeof USES[0]; at++) {
        uses_told told = {0};
        char *why = uses_read(USES[at].bytes, strlen(USES[at].bytes), names, &told);
        expect(USES[at].why == NULL ? why == NULL : why != NULL && strstr(why, USES[at].why) != NULL, USES[at].bytes);
        free(why);
        uses_release(&told);
    }
    uses_told told = {0};
    char *why = uses_read("serves acmebot\0used a_b use.c\n", 30, names, &told);
    expect(why != NULL, "a NUL byte that would hide a line");
    free(why);
    uses_release(&told);
    text many = {0};
    text_append(&many, "serves acmebot\n", 15);
    for (size_t line = 0; line < 1000; line++) {
        text_append(&many, "#\n", 2);
    }
    why = uses_read(many.bytes, many.length, names, &told);
    expect(why != NULL && strstr(why, "more than 1000 lines") != NULL, "more lines than anybody writes");
    free(why);
    uses_release(&told);
    text_release(&many);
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
    {"below a comment that ends in a backslash and a blank", "// see C:\\dir\\ \nint zub(void);\n", 1},
    {"below one that ends in a backslash and a tab", "// see C:\\dir\\\t\r\nint zub(void);\n", 1},
    {"below a define that ends so", "#define X 1 \\ \nint zub(void);\n", 1},
    {"in a comment a backslash continues", "// see \\\nint zub(void);\n", 0},
    {"in one with the line ends of Windows", "// see \\\r\nint zub(void);\r\n", 0},
    {"in a define a backslash continues", "#define X \\\r\nint zub(void);\r\n", 0},
    {"below a header whose name looks like a comment", "#include <a/*b.h>\nint zub(void);\n/* */\n", 1},
    {"below one with blanks", " # include  <a/*.h>\nint zub(void);\n/* */\n", 1},
    {"in a comment behind a header", "#include <a.h> /*\nint zub(void);\n*/\n", 0},
    {"in a comment behind a comparison", "enum { X = 1 < 2 }; /* >\nint zub(void);\n*/\n", 0},
};

static void reads_a_line_as_far_as_it_goes(void) {
    for (size_t at = 0; at < sizeof LINES / sizeof LINES[0]; at++) {
        offer_set offered = {0};
        offers_of_header(LINES[at].source, "z.h", &offered);
        expect(is_offered(&offered, OFFER_FUNCTION, "zub", 1) == LINES[at].is_offered, LINES[at].what);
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
    offers_of_contracts("made-contracts 1\r\ncontract a.words 1\r\n  answered-by words_table\r\ndefinition words 3\r\n"
                        "operation words count status\r\n  parameter size size input none - - -\r\n"
                        "struct words word sizub 1\r\n  member text text none - - -\r\nenum words kind\r\n  entry KIND_A 0\r\n"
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
    offers_of_contracts("made-contracts 1\nmember lost\noperation\nof\nentry lost\nfunction lost\n", "cut.contracts", &offered);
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
#define WORD "struct words word sizub 1\nmember text text none - - -\n"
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
    {"a header described in a text", {TABLE("words", COUNT), "", ID("a.words", "")}, {TABLE("words", COUNT), WORDS WORD, ID("a.words", "")}, "word "},
    {"the same where the header told of the struct", {TABLE("words", COUNT) "typedef struct { int text; } word;\n", "", ID("a.words", "")},
     {TABLE("words", COUNT), WORDS WORD "enum words kind\nentry A 0\n", ID("a.words", "")}, "kind "},
    {"a header replaced by a text", {TABLE("words", COUNT), "", ""}, {"", WORDS WORD, ID("a.words", "")}, "word "},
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
    {"a contract that is much like one gone", {"", WORDS "struct words words sizub 1\nmember size u32\nmember context context\n", ""},
     {"", BRAIN "operation brain think status\nstruct brain brain sizub 1\nmember size u32\nmember context context\n", ""}, "v.brain "},
    {"a contract renamed", {"", WORDS, ""}, {"", "contract a.terms 1\ndefinition words 1\noperation words count status\n", ""}, ""},
    {"a contract and its table renamed", {"", WORDS WORD, ""},
     {"", "contract a.terms 1\ndefinition terms 1\noperation terms count status\nstruct terms word sizub 1\nmember text text\n", ""}, ""},
    {"a table renamed that has many structs", {"", WORDS WORD "struct words b sizub 0\nmember b u32\nstruct words c sizub 0\nmember c u32\n"
                                                         "struct words d sizub 0\nmember d u32\n", ""},
     {"", "contract a.words 1\ndefinition terms 1\noperation terms count status\nstruct terms word sizub 1\nmember text text\n"
          "struct terms b sizub 0\nmember b u32\nstruct terms c sizub 0\nmember c u32\nstruct terms d sizub 0\nmember d u32\n", ""}, ""},
    {"a table renamed and widened", {"", WORDS, ""},
     {"", "contract a.words 1\ndefinition terms 1\noperation terms count status\noperation terms tier status\n", ""}, "terms "},
    {"a struct renamed", {"", WORDS WORD, ""}, {"", WORDS "struct words term sizub 1\nmember text text\n", ""}, ""},
    {"an operation, a member and an entry more", {"", WORDS WORD "enum words kind\nentry A 0\n", ""},
     {"", WORDS "operation words tier status\n" WORD "member tier text\nenum words kind\nentry A 0\nentry B 1\n", ""},
     "words.tier word.tier kind.B "},
    {"a struct and an enum more", {"", WORDS, ""}, {"", WORDS WORD "enum words kind\nentry A 0\n", ""}, "word kind "},
    {"a member more in a new contract, of a known struct", {"", WORDS WORD, ""},
     {"", WORDS WORD BRAIN "struct brain word sizub 1\nmember tier text\n", ""}, "v.brain word.tier "},
    {"a table copied from elsewhere", {"", WORDS, ""}, {"", WORDS "definition log 1\nof b.log 1\noperation log put status\n", ""}, ""},
    {"a table copied from its own contract", {"", WORDS, ""},
     {"", WORDS "definition brain 1\nof a.words 1\noperation brain think status\n", ""}, "brain "},
    {"a table copied from a contract beside it that lacks it", {"", WORDS "contract a.log 1\ndefinition log 1\noperation log put status\n", ""},
     {"", WORDS "definition brain 1\nof a.log 1\noperation brain think status\ncontract a.log 1\ndefinition log 1\noperation log put status\n",
      ""}, "brain "},
    {"the first record of a known id", {"", "", ID("a.facts", "")}, {"", "contract a.facts 1\nfunction facts bytes 0\n", ID("a.facts", "")}, "a.facts/facts "},
    {"the same where a header offered it", {"int facts(void);", "", ID("a.facts", "")},
     {"", "contract a.facts 1\nfunction facts bytes 0\n", ID("a.facts", "")}, ""},
    {"the first function of a contract without one", {"", "contract a.facts 1\n", ""}, {"", "contract a.facts 1\nfunction facts bytes 0\n", ""}, "a.facts/facts "},
    {"a function more in a record", {"", "contract a.facts 1\nfunction facts bytes 0\n", ""},
     {"", "contract a.facts 1\nfunction facts bytes 0\nfunction tiers bytes 0\n", ""}, "a.facts/tiers "},
    {"the same with one a header offers", {"int tiers(void);", "contract a.facts 1\nfunction facts bytes 0\n", ""},
     {"int tiers(void);", "contract a.facts 1\nfunction facts bytes 0\nfunction tiers bytes 0\n", ""}, "a.facts/tiers "},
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
        new_offer_list found = novelty_between(&before, &now, NULL);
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

#define REGISTERING "int frame_register(void) {\n    return settled(table());\n}\n"
#define IDLE "int frame_register(void) {\n    return 1;\n}\n"
#define SETTLING "static int settled(const a_table *held) {\n    return held->settle();\n}\n"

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
        SETTLING "int frame_register(void) {\n    int settled(const a_table *held);\n    return 1;\n}\n",
        SETTLING "int frame_register(void) {\n    answer *settled(void), *other(void);\n    return 1;\n}\n",
        SETTLING "int frame_register(void) {\n    int settled();\n    return 1;\n}\n",
        SETTLING "int frame_register(void) {\n    answer settled(const a_table *held);\n    return 1;\n}\n",
        "int frame_register(void) {\n    struct word *a_table(void);\n    return other()->settle();\n}\n",
        "int frame_register(void) {\n    extern word a_table();\n    return other()->settle();\n}\n",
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
    expect(use_of(SETTLING "int frame_register(void) {\n    ALWAYS settled(table());\n    return 1;\n}\n") == USE_FOUND,
           "a call behind a macro");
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

/* What a file of another repo names. */

static const struct {
    const char *source;
    int is_named;
} NAMED_IN[] = {
    {"int x = core_tiers(1);\n", 1},
    {"const x = lib.coreTiers();\n", 1},
    {"lookup(\"core_tiers\");\n", 1},
    {"x = 'core_tiers';\n", 1},
    {"// core_tiers\n", 0},
    {"/* core_tiers(1) */ int x;\n", 0},
    {"#if 0\ncore_tiers(1);\n#endif\n", 0},
    {"core_tiers_more(1);\n", 0},
    {"my_core_tiers(1);\n", 0},
    {"say(\"see core_tiers\");\n", 0},
    {"// C:\\ \ncore_tiers(1);\n", 0},
};

static void looks_for_a_name_in_code_alone(void) {
    for (size_t at = 0; at < sizeof NAMED_IN / sizeof NAMED_IN[0]; at++) {
        expect(code_names(NAMED_IN[at].source, "core_tiers") == NAMED_IN[at].is_named, NAMED_IN[at].source);
    }
    expect(code_holds_text("open(\"a.words\");\n", "a.words") && !code_holds_text("open(\"a.words.1\");\n", "a.words") &&
               !code_holds_text("open(\"A.Words\");\n", "a.words") && !code_holds_text("// \"a.words\"\n", "a.words") &&
               !code_holds_text("open(a.words);\n", "a.words"),
           "an id is a literal that is it and nothing more");
}

static void looks_for_an_include_in_code_alone(void) {
    static const struct {
        const char *source;
        int is_included;
    } CASES[] = {{"#include \"program/frame.h\"\n", 1},
                 {"int x;\n  #  include <program/frame.h>\n", 1},
                 {"// #include \"program/frame.h\"\n", 0},
                 {"/*\n#include \"program/frame.h\"\n*/\n", 0},
                 {"#if 0\n#include \"program/frame.h\"\n#endif\n", 0},
                 {"#include \"other/program/frame.h\"\n", 0},
                 {"#include \"program/frame.hpp\"\n", 0},
                 {"say(\"program/frame.h\");\n", 0},
                 {"#define X \"program/frame.h\"\n", 0}};
    for (size_t at = 0; at < sizeof CASES / sizeof CASES[0]; at++) {
        expect(code_includes(CASES[at].source, "program/frame.h") == CASES[at].is_included, CASES[at].source);
    }
}

static void lists_the_functions_others_can_call(void) {
    text_list functions = code_functions("static int hidden(void) {\n    return 1;\n}\nint frame_register(void) {\n    return hidden();\n}\nint told(void);\n");
    expect(functions.count == 1 && list_holds(&functions, "frame_register"), "neither one of the file alone nor one without a body");
    list_release(&functions);
}

static void survives_conditions_deeper_than_anybody_writes(void) {
    text deep = {0};
    for (int at = 0; at < 100000; at++) {
        text_append(&deep, "#if X\n", 6);
    }
    text_append(&deep, "core_tiers();\n", 14);
    expect(!code_names(deep.bytes, "core_tiers"), "a file made to wear out the stack names nothing");
    text_release(&deep);
}

/* The members of a struct a list and its count, or a release, are told by. */

static const offer *offer_of(const offer_set *offered, const char *key) {
    for (size_t at = 0; at < offered->count; at++) {
        if (strcmp(offered->items[at].key, key) == 0) {
            return &offered->items[at];
        }
    }
    return NULL;
}

static void tells_which_member_counts_a_list(void) {
    static const struct {
        const char *members;
        int is_counted;
    } CASES[] = {{"const item *all_items; size_t all_item_count;", 1},
                 {"item **all_items;\n  /** How many. */\n  size_t all_item_count;", 1},
                 {"const item *all_items; int size; size_t all_item_count;", 0},
                 {"size_t all_item_count; const item *all_items;", 0},
                 {"const item *all_items; int all_item_count;", 0},
                 {"const item *all_items; const size_t *all_item_count;", 0},
                 {"item all_items; size_t all_item_count;", 0},
                 {"const item *all_items; size_t all_items_count;", 0},
                 {"const item *all_items; size_t item_count;", 0},
                 {"const item *all_items; size_t all_item_size;", 0}};
    for (size_t at = 0; at < sizeof CASES / sizeof CASES[0]; at++) {
        offer_set offered = {0};
        char *source = formatted("typedef struct held { %s } held;\n", CASES[at].members);
        offers_of_header(source, "h.h", &offered);
        const offer *list = offer_of(&offered, "held.all_items");
        expect(list != NULL && (list->count[0] != '\0') == CASES[at].is_counted, CASES[at].members);
        offers_release(&offered);
        free(source);
    }
    offer_set offered = {0};
    offers_of_header("typedef struct held { char *entries; size_t entry_count; char *boxes; size_t box_count; } held;\n", "h.h", &offered);
    expect(strcmp(offer_of(&offered, "held.entries")->count, "entry_count") == 0 && strcmp(offer_of(&offered, "held.boxes")->count, "box_count") == 0,
           "a singular of another ending");
    offers_release(&offered);
}

static void says_nothing_a_runner_would_obey(void) {
    char *line = text_formatted("%s", "a\n::error::b\r##[error]c\x1b[1m");
    say_cleaned(line);
    expect(strcmp(line, "a?::error::b??#[error]c?[1m") == 0, "a text with a line end and a command in it");
    free(line);
}

void reading_test(const char *folder) {
    int is_read = 0;
    name_list names = names_of(folder, NAMES, &is_read);
    expect(is_read, "the made up list");
    finds_names_in_every_spelling(&names);
    joins_names_that_mean_the_same(&names);
    reads_what_a_repo_says_it_uses(&names);
    names_release(&names);
    refuses_a_list_with_a_bad_line(folder);
    refuses_layers_with_a_bad_line(folder);
    reads_a_header();
    reads_a_header_with_conditions();
    reads_a_line_as_far_as_it_goes();
    reads_a_reader();
    reads_a_text_of_contracts();
    reads_a_declaration();
    tells_what_is_new();
    looks_for_the_offer_only_where_the_function_comes_to();
    reads_which_header_gives_a_function();
    takes_a_contract_only_by_its_id_in_a_call();
    looks_for_a_name_in_code_alone();
    looks_for_an_include_in_code_alone();
    lists_the_functions_others_can_call();
    survives_conditions_deeper_than_anybody_writes();
    tells_which_member_counts_a_list();
    says_nothing_a_runner_would_obey();
}
