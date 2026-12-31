#include "judging_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "harness.h"

#define TEXT_BEGINS "made-contracts 1\n"
#define CALLS "int main(void) {\n    return core_tiers();\n}\n"
#define TIERS "int core_read(void);\nint core_tiers(void);\n"

/* What the names in a change are compared with. */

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
    git(&held, "checkout -q late");
    judged(&held, NULL, "a branch cut before the cleanup brings nothing new");
    judged_strictly(&held, "1 more 'acmebot' than on main", "but may not replace what main is now");
    world_end(&held);
}

static void judges_main_by_the_commit_before(void) {
    world held = world_begun();
    put(&held, "new.c", "// acmebot\n");
    promote(&held);
    judged_strictly(&held, "1 more 'acmebot' than on main", "a push straight to main");
    world_end(&held);
}

static void asks_no_commit_for_a_newer_name(void) {
    world held = world_begun();
    put(&held, "zub.c", "zub\n");
    promote(&held);
    write_lists(&held, "core words zub\n", "");
    judged(&held, NULL, "a newer name that main holds already");
    put(&held, "new.c", "zub\n");
    judged(&held, "1 more 'zub' than on main", "one more of it");
    world_end(&held);
}

static void reads_paths_that_look_like_an_answer_of_git(void) {
    world held = world_begun();
    put(&held, "turned/deep.c", "// acmebot\n// acmebot\n");
    promote(&held);
    put(&held, "a blob 4000000000.txt", "\n");
    put(&held, "old.c", "// AcmeBot\n// acmebot\n\n");
    judged(&held, NULL, "a new file named like the heading of an object");
    git(&held, "rm -q -r turned");
    put(&held, "turned", "\n");
    judged(&held, NULL, "a folder that became a file");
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
    make_folder_for(held.repository, "module/");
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

/* The users of a new part. */

static world world_with_tiers(void) {
    world held = world_begun();
    put(&held, "include/core.h", TIERS);
    return held;
}

static void asks_who_uses_what_is_offered_anew(void) {
    world held = world_begun();
    git(&held, "mv include/core.h include/moved.h");
    judged(&held, NULL, "a header moved offers nothing anew, and nobody has to be asked");
    put(&held, "include/moved.h", TIERS);
    judged(&held, "offers 'core_tiers' anew, and no repo is known to use it", "something new, and nobody but archived repos and forks");
    user_put(&held, "one/loader", "use.c", CALLS);
    user_put(&held, "two/chat", "use.c", CALLS);
    judged(&held, "include/moved.h offers 'core_tiers' anew, and no repo is known to use it", "two that use it and do not say so");
    judged(&held, "used core_tiers <its file that names it>", "with the line they have to write");
    two_users_of(&held, "core_tiers", CALLS);
    judged(&held, NULL, "the same once they say so");
    judged_saying(&held, "'core_tiers' is new and passes: one/loader and two/chat use it", "and it says who they are");
    user_says(&held, "two/chat", "serves rival\n");
    judged(&held, "of two different users it has one, one/loader", "one that uses it");
    commit(&held);
    judged(&held, "offers 'core_tiers'", "and once committed");
    world_end(&held);
}

typedef struct {
    const char *what;
    /** The uses.txt of the second user, whose `use.c` calls it; the first serves acmebot. */
    const char *says;
    const char *wanted;
} user_case;

static const user_case USERS[] = {
    {"two that serve different things", "serves rival\nused core_tiers use.c\n", NULL},
    {"two that serve one thing", "serves acmebot\nused core_tiers use.c\n", "do not serve different things"},
    {"two that share one of several", "serves rival acmebot\nused core_tiers use.c\n", "do not serve different things"},
    {"one that serves another name of an application", "serves helper\nused core_tiers use.c\n", "names.txt knows these applications: acmebot, rival"},
    {"a file named after another name of what the other serves", "serves rival\nused core_tiers helper.c\n", "do not serve different things"},
    {"one that serves nothing and is no core repo", "serves nothing\nused core_tiers use.c\n", "only a core repo may serve nothing"},
    {"a file that does not name it", "serves rival\nused core_tiers other.c\n", "two/chat, line 2 of its .github/uses.txt: other.c does not name it"},
    {"a file that names it in a comment", "serves rival\nused core_tiers comment.c\n", "comment.c does not name it in code"},
    {"a file that is gone", "serves rival\nused core_tiers gone.c\n", "gone.c is not there"},
    {"the very file that says so", "serves rival\nused core_tiers .github/uses.txt\n", "in no language whose comments"},
    {"a file of another language", "serves rival\nused core_tiers use.py\n", "in no language whose comments"},
    {"a file longer than any source", "serves rival\nused core_tiers long.c\n", "long.c is too long"},
    {"a line for another part", "serves rival\nused core_read use.c\n", "it has one, one/loader"},
    {"a second line that cannot be read", "serves rival\nused core_tiers use.c\nused\n", "two/chat may be a user that is missing, but nobody can tell: .github/uses.txt: line 3"},
    {"no word on whom it serves", "used core_tiers use.c\n", "it has no line `serves"},
    {"a file named after what the other serves", "serves rival\nused core_tiers acmebot.c\n", "do not serve different things"},
};

static char *long_source(void) {
    size_t length = 2 * 1024 * 1024 + 1;
    char *bytes = memory_grown(NULL, length + 1, 1);
    memset(bytes, '\n', length);
    memcpy(bytes, CALLS, strlen(CALLS));
    bytes[length] = '\0';
    return bytes;
}

static void counts_two_users_that_serve_different_things(void) {
    world held = world_with_tiers();
    char *longest = long_source();
    two_users_of(&held, "core_tiers", CALLS);
    user_put(&held, "two/chat", "other.c", "int main(void);\n");
    user_put(&held, "two/chat", "comment.c", "// core_tiers()\n");
    user_put(&held, "two/chat", "acmebot.c", CALLS);
    user_put(&held, "two/chat", "helper.c", CALLS);
    user_put(&held, "two/chat", "use.py", "core_tiers()\n");
    user_put(&held, "two/chat", "long.c", longest);
    for (size_t at = 0; at < sizeof USERS / sizeof USERS[0]; at++) {
        user_says(&held, "two/chat", USERS[at].says);
        judged(&held, USERS[at].wanted, USERS[at].what);
    }
    free(longest);
    world_end(&held);
}

static void refuses_a_uses_file_longer_than_anybody_writes(void) {
    world held = world_with_tiers();
    char *longest = long_source();
    two_users_of(&held, "core_tiers", CALLS);
    memset(longest, '#', strlen(longest));
    char *says = text_joined("serves rival\nused core_tiers use.c\n", "", longest);
    user_says(&held, "two/chat", says);
    judged(&held, "it is longer than 65536 bytes", "a uses.txt that is too long");
    free(says);
    free(longest);
    world_end(&held);
}

static void counts_no_user_twice(void) {
    world held = world_with_tiers();
    two_users_of(&held, "core_tiers", CALLS);
    user_says(&held, "two/chat", "serves rival\n");
    user_says(&held, "one/loader", "serves acmebot\nused core_tiers use.c\nused core_tiers use.c\n");
    judged(&held, "it has one, one/loader", "two lines of one repo");
    world_end(&held);
}

static void counts_what_the_name_of_a_repo_tells(void) {
    world held = world_with_tiers();
    two_users_of(&held, "core_tiers", CALLS);
    user_says(&held, "two/chat", "serves rival\n");
    user_put(&held, "two/acmebot-chat", "use.c", CALLS);
    user_says(&held, "two/acmebot-chat", "serves rival\nused core_tiers use.c\n");
    judged(&held, "do not serve different things", "one named after what the other serves");
    world_end(&held);
}

static void counts_neither_the_core_repo_nor_two_that_serve_nothing(void) {
    static const char OTHERS[] = "repo core git:3333 one/core core\nrepo core git:4444 two/core core\nlook acme\n";
    static const char SAYS[] = "serves nothing\nused core_tiers use.c\n";
    world held = world_with_tiers();
    write_lists(&held, "", OTHERS);
    user_put(&held, "one/core", "use.c", CALLS);
    user_put(&held, "two/core", "use.c", CALLS);
    user_put(&held, "Acme/Core", "use.c", CALLS);
    user_says(&held, "one/core", SAYS);
    user_says(&held, "two/core", SAYS);
    judged(&held, "do not serve different things", "two core repos that serve nothing");
    user_put(&held, "two/core", "acmebot.c", CALLS);
    user_says(&held, "two/core", "serves nothing\nused core_tiers acmebot.c\n");
    judged(&held, "do not serve different things", "though the file of one is named after an application");
    user_says(&held, "two/core", "serves rival\nused core_tiers use.c\n");
    judged(&held, NULL, "one that serves nothing beside one that serves something");
    user_says(&held, "one/core", "serves nothing\n");
    user_says(&held, "two/core", "serves nothing\nused core_tiers use.c\nused core_tiers acmebot.c\n");
    judged(&held, "it has one, two/core", "one core repo whose two files tell different things");
    user_says(&held, "two/core", "serves rival\nused core_tiers use.c\n");
    user_says(&held, "Acme/Core", "serves acmebot\nused core_tiers use.c\n");
    judged(&held, "it has one, two/core", "the core repo itself, in other capitals");
    char *whole = held.listing;
    held.listing = text_joined("one/core\tfalse\tfalse\n", "", "two/core\tfalse\tfalse\nacme/other\tfalse\tfalse\n");
    judged(&held, "GitHub lists no acme/core, which layers.txt calls a core repo", "a core repo under a name nobody knows here");
    free(held.listing);
    held.listing = whole;
    world_end(&held);
}

static void reads_a_user_where_it_works(void) {
    world held = world_with_tiers();
    two_users_of(&held, "core_tiers", CALLS);
    user_git(&held, "two/chat", "checkout -q -b next");
    user_put(&held, "two/chat", "new.c", CALLS);
    user_git(&held, "two/chat", "checkout -q development");
    user_says(&held, "two/chat", "serves rival\nused core_tiers new.c\n");
    judged(&held, "new.c is not there", "a file only a branch holds");
    user_says(&held, "two/chat", "serves rival\nused core_tiers new.c at next\n");
    judged(&held, NULL, "the same with the branch told");
    user_says(&held, "two/chat", "serves rival\nused core_tiers new.c at gone\n");
    judged(&held, "its branch gone is gone", "a branch that is not there");
    user_says(&held, "two/chat", "serves rival\nused core_tiers use.c\n");
    user_git(&held, "two/chat", "branch -m development main");
    judged(&held, NULL, "a repo with main alone");
    user_git(&held, "two/chat", "checkout -q -b development");
    user_says(&held, "two/chat", "serves rival\n");
    judged(&held, "it has one, one/loader", "what only main says of a repo that has a development");
    user_git(&held, "two/chat", "checkout -q -b other");
    user_git(&held, "two/chat", "branch -D main development");
    judged(&held, "it has one, one/loader", "a repo with neither");
    world_end(&held);
}

static void refuses_when_nobody_can_tell_who_uses_it(void) {
    world held = world_with_tiers();
    two_users_of(&held, "core_tiers", CALLS);
    char *whole = held.listing;
    held.listing = text_joined("one/loader\tfalse\tfalse\n", "", "");
    judged(&held, "GitHub lists no public repo of two", "an organization whose listing failed");
    free(held.listing);
    held.listing = text_joined(whole, "", "two/half\tfal");
    judged(&held, "nobody can tell which repos may use a part", "a listing cut short, though the two that use it stand in it");
    free(held.listing);
    held.listing = text_joined(whole, "", "two/a;git\tfalse\tfalse\n");
    judged(&held, "nobody can tell which repos may use a part", "a repo of a name a shell reads");
    free(held.listing);
    held.listing = text_joined(whole, "", "three/other\tfalse\tfalse\n");
    judged(&held, "nobody can tell which repos may use a part", "a repo of an organization nobody looks in");
    free(held.listing);
    held.listing = text_joined("one/loader\tfalse\tfalse\ntwo/chat\ttrue\tfalse\n", "", "");
    judged(&held, "it has one, one/loader", "a user that is archived");
    free(held.listing);
    held.listing = text_joined("one/loader\tfalse\tfalse\ntwo/chat\tfalse\ttrue\n", "", "");
    judged(&held, "it has one, one/loader", "a user that is a fork");
    free(held.listing);
    held.listing = text_joined(whole, "", "two/gone\tfalse\tfalse\n");
    judged(&held, NULL, "a repo that cannot be fetched, beside two that use it");
    user_says(&held, "two/chat", "serves rival\n");
    judged(&held, "two/gone may be a user that is missing, but nobody can tell: the repo cannot be fetched", "and beside one");
    free(held.listing);
    held.listing = whole;
    world_end(&held);
}

static void refuses_lists_it_cannot_read(void) {
    static const char *const FILES[] = {"names.txt", "layers.txt"};
    world held = world_begun();
    for (size_t at = 0; at < 2; at++) {
        write_to(held.lists, FILES[at], "allow acme/core 1 acmebot because it is late\n");
        judged(&held, "holds no usable names.txt and layers.txt, so nothing passes", FILES[at]);
        char *path = text_joined(held.lists, "/", FILES[at]);
        remove(path);
        judged(&held, "cannot be read", "a list that is not there");
        FILE *cut = fopen(path, "wb");
        expect(cut != NULL && fwrite("# why\n\0", 1, 7, cut) == 7 && fclose(cut) == 0, "written");
        judged(&held, "holds a NUL byte, behind which nobody would read it", FILES[at]);
        free(path);
        write_lists(&held, "", "");
    }
    write_to(held.lists, "layers.txt", "layer core\nrepo core git:1111 acme/core core\nlook one\n");
    judged(&held, "lists no core repo with the first commit", "a repo no line calls a core repo");
    write_lists(&held, "", "");
    char *layers = text_joined(held.lists, "/", "layers.txt");
    text bytes = {0};
    file_read(layers, &bytes);
    memcpy(strstr(bytes.bytes, "acme/core core"), "acme/core     ", 14);
    write_to(held.lists, "layers.txt", bytes.bytes);
    judged(&held, "lists no core repo with the first commit", "a repo whose line does not call it a core repo");
    text_release(&bytes);
    free(layers);
    write_lists(&held, "", "");
    git(&held, "update-ref -d refs/remotes/origin/main");
    judged(&held, "knows no origin/main", "a checkout without main");
    world_end(&held);
}

/** @implNote IBM037, whose letters are no ASCII, so that only what git keeps shows the name. */
static void reads_what_is_committed(void) {
    static const unsigned char HIDDEN[] = {0x61, 0x61, 0x40, 0x81, 0x83, 0x94, 0x85, 0x82, 0x96, 0xA3, 0x25};
    world held = world_begun();
    char *path = text_joined(held.repository, "/", "new.c");
    put(&held, ".gitattributes", "new.c text working-tree-encoding=IBM037\n");
    FILE *file = fopen(path, "wb");
    expect(file != NULL && fwrite(HIDDEN, 1, sizeof HIDDEN, file) == sizeof HIDDEN && fclose(file) == 0, "written");
    commit(&held);
    judged(&held, "1 more 'acmebot' than on main", "a name the checkout holds in another encoding");
    free(path);
    world_end(&held);
}

/** Commits the file as it is and only then its attributes, and has git write it anew, as into a new clone. */
static void commit_before_attributes(const world *held, const char *path, const char *bytes, const char *attributes) {
    char *full = text_joined(held->repository, "/", path);
    char *add = text_joined("-c core.autocrlf=false add", " ", path);
    char *again = text_joined("checkout -q --", " ", path);
    put(held, path, bytes);
    git(held, add);
    git(held, "commit -q -m bytes");
    put(held, ".gitattributes", attributes);
    git(held, "add .gitattributes");
    git(held, "commit -q -m attributes");
    expect(remove(full) == 0, "removed");
    git(held, again);
    free(again);
    free(add);
    free(full);
}

static void judges_the_commit_where_git_sees_a_change(void) {
    world held = world_begun();
    commit_before_attributes(&held, "new.c", "// acmebot\r\nint new;\r\n", "new.c text working-tree-encoding=IBM037\n");
    judged(&held, "1 more 'acmebot' than on main", "a name in another encoding that git calls changed for its line ends");
    world_end(&held);
    held = world_begun();
    commit_before_attributes(&held, "new.c", "// $Id: acmebot $\n", "new.c ident\n");
    judged(&held, "1 more 'acmebot' than on main", "a name in what git writes anew into each checkout");
    world_end(&held);
    held = world_begun();
    put(&held, "new.c", "// $Id$\n");
    commit(&held);
    promote(&held);
    commit_before_attributes(&held, "new.c", "// $Id: acmebot $\n", "new.c ident\n");
    judged(&held, "1 more 'acmebot' than on main", "the same where the checkout holds what main does");
    world_end(&held);
    held = world_begun();
    put(&held, "new.c", "// acmebot\n");
    commit(&held);
    git(&held, "update-index --skip-worktree new.c");
    taken_out(&held, "new.c");
    judged(&held, "1 more 'acmebot' than on main", "a file the checkout is told to leave out");
    world_end(&held);
    held = world_begun();
    put(&held, "new.c", "int new;\n");
    commit(&held);
    git(&held, "update-index --skip-worktree new.c");
    taken_out(&held, "new.c");
    put(&held, "other.c", "int other;\n");
    judged(&held, NULL, "one without a name left out beside a change");
    world_end(&held);
}

static void judges_what_the_commit_offers(void) {
    world held = world_begun();
    commit_before_attributes(&held, "include/core.h", "int core_read(void);\r\nint core_tiers(void);\r\n",
                             "*.h text working-tree-encoding=IBM037\n");
    char *asked = formatted("organizations \"%s\" \"%s\"", held.lists, held.repository);
    ran_saying(&held, asked, "one", 1, "a function in another encoding is something new to ask for");
    judged(&held, "offers 'core_tiers'", "and nobody uses it");
    free(asked);
    world_end(&held);
}

static void reads_the_dependencies_that_are_committed(void) {
    world held = world_begun();
    char *path = text_joined(held.repository, "/", "repo.json");
    commit_before_attributes(&held, "repo.json", "{\"dependencies\": [\"git:9999\"]}\r\n", "repo.json text working-tree-encoding=IBM037\n");
    judged(&held, "repo.json: holds git:9999, which layers.txt places nowhere", "one the checkout holds in another encoding");
    put(&held, ".gitattributes", "");
    FILE *cut = fopen(path, "wb");
    expect(cut != NULL && fwrite("{}\0\"git:9999\"", 1, 13, cut) == 13 && fclose(cut) == 0, "written");
    judged(&held, "repo.json: cannot be read, so nothing says what the repo stands on", "one behind a NUL byte");
    free(path);
    world_end(&held);
}

static void judges_a_folder_of_the_name_the_program_is_checked_out_as(void) {
    world held = world_begun();
    put(&held, ".neutral/x.md", "acmebot\n");
    commit(&held);
    judged(&held, ".neutral/x.md:1 holds 'acmebot'", "a name in a folder called .neutral");
    world_end(&held);
}

static void refuses_what_a_filter_keeps(void) {
    world held = world_begun();
    put(&held, "big.bin", "a pointer\n");
    put(&held, "small.bin", "itself\n");
    commit(&held);
    promote(&held);
    put(&held, ".gitattributes", "*.bin filter=elsewhere\nsmall.bin -filter\n");
    judged(&held, "big.bin: has the attribute `filter`", "a file of main a new attribute hands to a filter");
    judged(&held, "1 findings", "and not the one beside it that has none");
    commit(&held);
    put(&held, ".gitattributes", "");
    judged(&held, "big.bin: has the attribute `filter`", "the same where the checkout took the attribute out");
    commit(&held);
    judged(&held, NULL, "none with it");
    world_end(&held);
}

static void refuses_a_module_its_settings_hide(void) {
    world held = world_begun();
    put(&held, ".gitmodules", "[submodule \"module\"]\n\tpath = module\n\turl = ../module\n\tignore = all\n");
    commit(&held);
    git(&held, "update-index --add --cacheinfo 160000,1111111111111111111111111111111111111111,module");
    git(&held, "commit -q -m module");
    make_folder_for(held.repository, "module/");
    judged(&held, "module: cannot be read", "a repo inside the repo that is to be ignored");
    world_end(&held);
}

static void refuses_a_rendered_text_somebody_wrote(void) {
    world held = world_begun();
    put(&held, ".gitignore", "README.md\n");
    put(&held, "README.md", "acmebot\n");
    judged(&held, NULL, "one that is ignored and stays here");
    commit(&held);
    git(&held, "add -f README.md");
    git(&held, "commit -q -m readme");
    judged(&held, "README.md: is committed though the repo ignores it", "one committed all the same");
    git(&held, "update-ref refs/remotes/origin/main HEAD~1");
    judged_strictly(&held, NULL, "the commit that renders it on main");
    judged(&held, "README.md: is committed though the repo ignores it", "the same commit on a branch");
    promote(&held);
    judged_strictly(&held, NULL, "the same once it is main");
    put(&held, "other.c", "int main(void);\n");
    commit(&held);
    judged_strictly(&held, NULL, "a commit that leaves it alone");
    promote(&held);
    put(&held, "other.c", "int main(int count);\n");
    put(&held, "README.md", "acmebot rival\n");
    git(&held, "commit -q -a -m both");
    judged_strictly(&held, "README.md: is committed though the repo ignores it", "one that writes more than it");
    world_end(&held);
}

static void says_what_nobody_is_asked_for(void) {
    static const char NOTICE[] = "::notice title=neutral::layers.txt has no `functions` or `members` line for acme/core";
    world held = world_begun();
    two_users_of(&held, "a.words", "open(\"a.words\");\n");
    judged_saying(&held, "nothing refused", "a repo with a line for what it offers");
    put(&held, "words.contracts", "made-contracts 1\ncontract a.words 1\ndefinition words 1\noperation words count status\n"
                                  "struct words word sized 1\nmember text text none - - -\nend 6\n");
    judged_saying(&held, "new with 'a.words', which nobody is asked for by itself: words, word", "the tables of a new contract");
    judged_saying(&held, "new with 'word', which nobody is asked for by itself: text", "and what stands in them");
    char *layers = text_joined(held.lists, "/", "layers.txt");
    text bytes = {0};
    file_read(layers, &bytes);
    memcpy(strstr(bytes.bytes, "functions acme/core"), "functions acme/cor ", 19);
    write_to(held.lists, "layers.txt", bytes.bytes);
    judged_saying(&held, NOTICE, "a core repo whose headers nobody reads");
    text_release(&bytes);
    free(layers);
    world_end(&held);
}

/* What is offered in a table, in a text and by an id. */

#define WORDS "contract a.words 1\ndefinition words 1\noperation words count status\n"
#define WORD "struct words word sizub 1\nmember text text none - - -\n"
#define TABLE_OF(more) "typedef struct a_table {\n  int (*get)(void);\n" more "} a_table;\n"
#define SETTLE "  int (*settle)(void);\n"

typedef struct {
    const char *what;
    /** The words behind `used` of both users, but the file, and what their file holds. */
    const char *part;
    const char *contract;
    const char *bytes;
    const char *wanted;
} way_case;

static const way_case WAYS[] = {
    {"an operation with its table", "a_table.settle", "", "held(a_table).settle();\n", NULL},
    {"an operation without its table", "a_table.settle", "", "held.settle();\n", "use.c does not name it"},
    {"a table without the operation", "a_table.settle", "", "held(a_table);\n", "use.c does not name it"},
    {"an operation with the id of its contract", "a_table.settle", " of a.table", "open(\"a.table\").settle();\n", NULL},
    {"an operation with the id of a contract that does not offer it", "a_table.settle", " of a.words", "open(\"a.words\").settle();\n",
     "use.c does not name it in code, and no text says that a.words offers it"},
    {"an operation with the id told and not named", "a_table.settle", " of a.table", "open(\"a.tables\").settle();\n", "use.c does not name it"},
    {"an operation beside an empty string", "a_table.settle", "", "open(\"\").settle();\n", "use.c does not name it"},
    {"an operation with the id named and not told", "a_table.settle", "", "open(\"a.table\").settle();\n", "use.c does not name it"},
};

static void takes_an_operation_named_with_what_it_stands_in(void) {
    world held = world_begun();
    put(&held, "include/table.h", TABLE_OF(""));
    put(&held, "table.contracts", TEXT_BEGINS "contract a.table 1\ndefinition a_table 1\noperation a_table get status\nend 4\n");
    promote(&held);
    put(&held, "include/table.h", TABLE_OF(SETTLE));
    put(&held, "table.contracts", TEXT_BEGINS "contract a.table 1\ndefinition a_table 2\noperation a_table get status\n"
                                              "operation a_table settle status\nend 5\n");
    for (size_t at = 0; at < sizeof WAYS / sizeof WAYS[0]; at++) {
        two_users_of(&held, WAYS[at].part, WAYS[at].bytes);
        char *one = formatted("serves acmebot\nused %s use.c%s\n", WAYS[at].part, WAYS[at].contract);
        char *other = formatted("serves rival\nused %s use.c%s\n", WAYS[at].part, WAYS[at].contract);
        user_says(&held, "one/loader", one);
        user_says(&held, "two/chat", other);
        judged(&held, WAYS[at].wanted, WAYS[at].what);
        free(one);
        free(other);
    }
    user_put(&held, "one/loader", "table.c", "held(a_table);\n");
    user_put(&held, "two/chat", "table.c", "held(a_table);\n");
    two_users_of(&held, "a_table.settle", "held.settle();\n");
    user_says(&held, "one/loader", "serves acmebot\nused a_table.settle use.c+table.c\n");
    user_says(&held, "two/chat", "serves rival\nused a_table.settle use.c+table.c\n");
    judged(&held, NULL, "the two names in two files of a user");
    world_end(&held);
}

static void asks_who_uses_what_a_text_offers(void) {
    world held = world_begun();
    two_users_of(&held, "a.words", "open(\"a.words\");\n");
    put(&held, "words.contracts", TEXT_BEGINS WORDS WORD "end 6\n");
    judged(&held, NULL, "a new contract two different ones use, with all in it");
    two_users_of(&held, "a.words", "open(a.words);\n");
    judged(&held, "does not hold its id as a string", "a contract named without a literal");
    two_users_of(&held, "a.words", "a_words();\n");
    judged(&held, "words.contracts offers 'a.words'", "or by a word like it");
    judged(&held, "1 findings", "asked once for all in it");
    promote(&held);
    git(&held, "mv words.contracts moved.txt");
    judged(&held, NULL, "a text moved, known by its first line");
    put(&held, "moved.txt", TEXT_BEGINS WORDS WORD "member tier text none - - -\nend 7\n");
    judged(&held, "moved.txt offers 'word.tier'", "a member more");
    judged(&held, "[of a.words]", "with the contract its users may name");
    put(&held, ".gitignore", "*.txt\n");
    git(&held, "add -f moved.txt");
    judged(&held, "moved.txt offers 'word.tier'", "in a tracked file the ignore rules leave out");
    git(&held, "reset -q --hard");
    git(&held, "clean -q -f -d");
    put(&held, "test/words.contracts", TEXT_BEGINS "contract v.brain 1\ndefinition brain 1\nend 3\n");
    judged(&held, NULL, "a text made up for a test");
    put(&held, "test/words.contracts", TEXT_BEGINS "? acmebot\nend 2\n");
    judged(&held, "1 more 'acmebot' than on main", "whose names count all the same");
    git(&held, "clean -q -f -d");
    put(&held, "library.json", "{\"madeAtRunTime\": [{\"id\": \"v.live\", \"revision\": 1}]}");
    judged(&held, "library.json offers 'v.live'", "a contract made at run time");
    two_users_of(&held, "v.live", "open(\"v.live\");\n");
    judged(&held, NULL, "the same with two users");
    world_end(&held);
}

/* What needs no users of its own. */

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

static void judge_release(world *held, const release_case *judged_case) {
    const char *file = judged_case->is_text ? "a.contracts" : "include/box.h";
    const char *form = judged_case->is_text
                           ? TEXT_BEGINS "contract a.t 1\ndefinition a_t 1\noperation a_t read status\n%send 1\n"
                           : OWN_TYPES "typedef struct a_t {\n  int (*read)(void *c, int size);\n%s} a_t;\n";
    char *before = formatted(form, "");
    char *now = formatted(form, judged_case->more);
    char *wanted = judged_case->wanted == NULL ? NULL : formatted("offers 'a_t.%s'", judged_case->wanted);
    put(held, file, before);
    promote(held);
    put(held, file, now);
    judged(held, wanted, judged_case->what);
    taken_out(held, file);
    free(wanted);
    free(now);
    free(before);
}

static void takes_the_one_release_of_what_a_used_operation_hands_out(void) {
    world held = world_begun();
    two_users_of(&held, "a_t.open", "held(a_t).open();\n");
    for (size_t at = 0; at < sizeof RELEASES / sizeof RELEASES[0]; at++) {
        judge_release(&held, &RELEASES[at]);
    }
    user_says(&held, "two/chat", "serves rival\n");
    static const release_case UNUSED = {"what an operation with one user opens", 0, OPENS FREES, "release_box"};
    judge_release(&held, &UNUSED);
    world_end(&held);
}

typedef struct {
    const char *what;
    const char *types;
    /** The members of the struct the answer is, and the operations the table gets. */
    const char *member;
    const char *releases;
    const char *wanted;
} held_case;

#define OPAQUE "typedef struct a_box a_box;\n"
#define HOLDS "  a_box *box;\n"

static const held_case HELD[] = {
    {"a release of what a used member holds", OPAQUE, HOLDS, FREES, NULL},
    {"of a member that may only be read", OPAQUE, "  const a_box *box;\n", FREES, "a_t.release_box"},
    {"of a member that holds a list of them", OPAQUE, "  a_box **box;\n", FREES, "a_t.release_box"},
    {"of a type the library shows", "typedef struct a_box {\n  int size;\n} a_box;\n", HOLDS, FREES, "a_t.release_box"},
    {"of a type the library does not declare", "", HOLDS, FREES, "a_t.release_box"},
    {"a second release for the type", OPAQUE, HOLDS, FREES "  void (*release_all)(void *c, a_box *box);\n", "a_t.release_all"},
    {"a release of another type", OPAQUE "typedef struct a_set a_set;\n", HOLDS, "  void (*release_set)(void *c, a_set *set);\n", "a_t.release_set"},
    {"an operation that is no release", OPAQUE, HOLDS, "  void (*shut)(void *c, a_box *box);\n", "a_t.shut"},
};

static void takes_the_one_release_of_what_a_used_member_holds(void) {
    static const char FORM[] = "%stypedef struct a_answer {\n  int size;\n%s} a_answer;\ntypedef struct a_t {\n  int (*read)(void *c, int size);\n%s} a_t;\n";
    world held = world_begun();
    char *before = formatted(FORM, "", "", "");
    put(&held, "a.contracts", TEXT_BEGINS "contract a.t 1\ndefinition a_t 1\nstruct a_t a_answer sizub 1\nmember size u32 none - - -\nend 4\n");
    put(&held, "include/box.h", before);
    promote(&held);
    put(&held, "a.contracts", TEXT_BEGINS "contract a.t 1\ndefinition a_t 1\nstruct a_t a_answer sizub 1\nmember size u32 none - - -\n"
                                          "member box handle none a_box - -\nend 5\n");
    two_users_of(&held, "a_answer.box", "a_answer held;\nheld.box;\n");
    for (size_t at = 0; at < sizeof HELD / sizeof HELD[0]; at++) {
        char *now = formatted(FORM, HELD[at].types, HELD[at].member, HELD[at].releases);
        char *wanted = HELD[at].wanted == NULL ? NULL : formatted("offers '%s'", HELD[at].wanted);
        put(&held, "include/box.h", now);
        judged(&held, wanted, HELD[at].what);
        free(wanted);
        free(now);
    }
    char *now = formatted(FORM, OPAQUE, HOLDS, FREES);
    put(&held, "include/box.h", now);
    user_says(&held, "two/chat", "serves rival\n");
    judged(&held, "offers 'a_t.release_box'", "a release of what a member with one user holds");
    free(now);
    free(before);
    world_end(&held);
}

static void takes_the_count_of_a_used_list(void) {
    static const char BEFORE[] = TEXT_BEGINS "contract a.t 1\ndefinition a_t 1\nstruct a_t a_list sizub 1\nmember size u32 none - - -\n%send 9\n";
    static const struct {
        const char *what;
        const char *members;
        const char *wanted;
    } CASES[] = {{"the count the text names", "member items array struct a_item many -\nmember many size none - - -\n", NULL},
                 {"a size the text does not name", "member items array struct a_item - -\nmember many size none - - -\n", "a_list.many"},
                 {"a count that is no size", "member items array struct a_item many -\nmember many u32 none - - -\n", "a_list.many"},
                 {"a second size", "member items array struct a_item many -\nmember many size none - - -\nmember more size none - - -\n", "a_list.more"}};
    world held = world_begun();
    char *before = formatted(BEFORE, "");
    put(&held, "a.contracts", before);
    promote(&held);
    two_users_of(&held, "a_list.items", "a_list held;\nheld.items;\n");
    for (size_t at = 0; at < sizeof CASES / sizeof CASES[0]; at++) {
        char *now = formatted(BEFORE, CASES[at].members);
        char *wanted = CASES[at].wanted == NULL ? NULL : formatted("offers '%s'", CASES[at].wanted);
        put(&held, "a.contracts", now);
        judged(&held, wanted, CASES[at].what);
        free(wanted);
        free(now);
    }
    char *now = formatted(BEFORE, CASES[0].members);
    put(&held, "a.contracts", now);
    user_says(&held, "two/chat", "serves rival\n");
    judged(&held, "offers 'a_list.many'", "the count of a list with one user");
    free(now);
    free(before);
    world_end(&held);
}

#define DRAWN_BY(line) TEXT_BEGINS "contract a.drawn.0 1\n" line "definition drawn 1\noperation drawn run status\nend 4\n"
#define DRAWN_TEXT DRAWN_BY("  answered-by drawn_table\n")
#define OTHER_TEXT TEXT_BEGINS "contract a.other 1\n  answered-by other_table\ndefinition other 1\noperation other run status\nend 4\n"
#define GETTER "const void *drawn_table(void);\n"

static void takes_the_getter_a_used_contract_names(void) {
    static const struct {
        const char *what;
        const char *text;
    } REFUSED[] = {
        {"a contract that names no getter", DRAWN_BY("  provided-by-plugins\n")},
        {"a getter named elsewhere than right below", DRAWN_BY("  provided-by-plugins\n  answered-by drawn_table\n")},
        {"a contract with two getters", DRAWN_BY("  answered-by drawn_table\n  answered-by other_table\n")},
        {"a line that names two", DRAWN_BY("  answered-by drawn_table other_table\n")},
    };
    world held = world_begun();
    put(&held, "drawn.contracts", DRAWN_TEXT);
    put(&held, "other.contracts", OTHER_TEXT);
    put(&held, "include/getter.h", GETTER);
    two_users_of(&held, "a.other", "open(\"a.other\");\n");
    judged(&held, "offers 'drawn_table'", "the getter another contract than the used one names");
    taken_out(&held, "other.contracts");
    two_users_of(&held, "a.drawn.0", "open(\"a.drawn.0\");\n");
    judged(&held, NULL, "the getter of a contract two different ones use");
    judged_saying(&held, "it answers the table of 'a.drawn.0', and one/loader and two/chat use it", "and it says so");
    put(&held, "include/getter.h", GETTER "const void *drawn_table_of(void);\nconst void *a_drawn_0(void);\n");
    judged(&held, "offers 'drawn_table_of'", "a function whose name only begins like it");
    judged(&held, "2 findings", "and one called like the contract");
    put(&held, "include/getter.h", GETTER);
    for (size_t at = 0; at < sizeof REFUSED / sizeof REFUSED[0]; at++) {
        put(&held, "drawn.contracts", REFUSED[at].text);
        judged(&held, "offers 'drawn_table'", REFUSED[at].what);
    }
    put(&held, "test/made_up.contracts", DRAWN_TEXT);
    judged(&held, "offers 'drawn_table'", "a getter only a text made up for a test names");
    put(&held, "drawn.contracts", DRAWN_TEXT);
    put(&held, "again.contracts", DRAWN_TEXT);
    judged(&held, NULL, "a contract told in two texts alike");
    put(&held, "again.contracts", DRAWN_BY("  answered-by other_table\n"));
    judged(&held, "offers 'drawn_table'", "one told in two texts with different getters");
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
    two_users_of(&held, "a.drawn.0", "open(\"a.drawn.0\");\n");
    for (size_t at = 0; at < sizeof GETTERS / sizeof GETTERS[0]; at++) {
        put(&held, "include/getter.h", GETTERS[at].header);
        judged(&held, GETTERS[at].is_getter ? NULL : "offers 'drawn_table'", GETTERS[at].what);
    }
    world_end(&held);
}

/** A text may tell some contracts of a library alone, the others standing in library.json. */
static void takes_a_text_of_some_contracts(void) {
    static const char DECLARED[] = "{\"services\": [{\"id\": \"a.drawn.0\"}, {\"id\": \"a.other\"}]}";
    world held = world_begun();
    put(&held, "library.json", DECLARED);
    put(&held, "include/getter.h", GETTER "const void *other_table(void);\n");
    two_users_of(&held, "a.drawn.0", "open(\"a.drawn.0\", \"a.other\");\n");
    user_says(&held, "one/loader", "serves acmebot\nused a.drawn.0 use.c\nused a.other use.c\n");
    user_says(&held, "two/chat", "serves rival\nused a.drawn.0 use.c\nused a.other use.c\n");
    judged(&held, "2 findings", "two getters no text tells of");
    put(&held, "drawn.contracts", DRAWN_TEXT);
    judged(&held, "offers 'other_table'", "one of the contract the text leaves out");
    judged(&held, "1 findings", "while the one it tells of passes");
    put(&held, "include/getter.h", GETTER);
    judged(&held, NULL, "and the contract it leaves out passes by library.json as before");
    user_says(&held, "one/loader", "serves acmebot\nused a.drawn.0 use.c\n");
    judged(&held, "library.json offers 'a.other'", "or is refused as before");
    world_end(&held);
}

/* A part the core repo itself calls for a function others use. */

#define SETTLING "static int settled(const a_table *held) {\n    return held->settle();\n}\n"
#define REGISTERING "int frame_register(void) {\n    return settled(table());\n}\n"
#define IDLE "int frame_register(void) {\n    return 1;\n}\n"
#define INCLUDES "#include \"program/frame.h\"\n" STARTS
#define STARTS "int main(void) {\n    return frame_register();\n}\n"

/** A checkout whose frame alone calls the operation its table has more, and gives a function to whoever links it. */
static world framed_world(void) {
    world held = world_begun();
    put(&held, "include/table.h", TABLE_OF(""));
    put(&held, "program/frame.h", "int frame_register(void);\n");
    promote(&held);
    put(&held, "include/table.h", TABLE_OF(SETTLE));
    put(&held, "program/frame.c", SETTLING REGISTERING);
    two_users_of(&held, "program/frame.h:frame_register", INCLUDES);
    return held;
}

static void takes_a_part_two_use_through_the_core_repo(void) {
    world held = framed_world();
    judged_saying(&held, "'a_table.settle' is new and passes: frame_register of program/frame.c names it, and one/loader and two/chat include program/frame.h and name that function",
                  "an operation two use through a function of the core repo");
    commit(&held);
    judged(&held, NULL, "and once committed");
    put(&held, "include/table.h", TABLE_OF(SETTLE "  int (*look)(void);\n"));
    judged(&held, "offers 'a_table.look'", "one beside it that nothing names");
    judged(&held, "1 findings", "which is the only one refused");
    world_end(&held);
}

typedef struct {
    const char *what;
    const char *file;
    const char *bytes;
} core_case;

/** Each takes one condition away, by one file of the core repo that is put back after it. */
static const core_case BROKEN[] = {
    {"a function that does not name the part", "program/frame.c", IDLE "int for_one(a_table *held) {\n    return held->settle();\n}\n"},
    {"a function that names it in a comment", "program/frame.c", "int frame_register(void) {\n    return 1; /* a_table settle */\n}\n"},
    {"a function of the file alone", "program/frame.c", SETTLING "static " REGISTERING},
    {"a file that has no body of it", "program/frame.c", SETTLING "int frame_register(void);\nint other(void) {\n    return frame_register() + settled(table());\n}\n"},
    {"a function that asks for the size of it alone", "program/frame.c",
     "int frame_register(void) {\n    a_table *held = table();\n    return sizeof(held->settle()) + sizeof held->settle;\n}\n"},
    {"a function with a variable of its name", "program/frame.c",
     "int frame_register(void) {\n    int a_table = 1;\n    return a_table + held()->settle();\n}\n"},
    {"a function with a pointer of its name", "program/frame.c",
     "int frame_register(void) {\n    char *a_table = NULL;\n    return other(a_table)->settle();\n}\n"},
    {"a function that takes one of its name", "program/frame.c", "int frame_register(int a_table) {\n    return held(a_table)->settle();\n}\n"},
    {"a header that does not declare it", "program/frame.h", "int frame_other(void);\n"},
    {"a header that declares it in a comment", "program/frame.h", "/* int frame_register(void); */\n"},
    {"a header that keeps it to each file", "program/frame.h", "static int frame_register(void);\n"},
};

static void refuses_a_way_through_that_is_not_there(void) {
    world held = framed_world();
    for (size_t at = 0; at < sizeof BROKEN / sizeof BROKEN[0]; at++) {
        put(&held, BROKEN[at].file, BROKEN[at].bytes);
        judged(&held, "offers 'a_table.settle'", BROKEN[at].what);
        put(&held, "program/frame.c", SETTLING REGISTERING);
        put(&held, "program/frame.h", "int frame_register(void);\n");
    }
    judged(&held, NULL, "with everything put back");
    put(&held, "program/frame.c", "int frame_register(void) {\n    return step();\n}\n");
    put(&held, "program/step.c", SETTLING "int step(void) {\n    return settled(table());\n}\n");
    judged(&held, "offers 'a_table.settle'", "two steps, over a function of another file");
    put(&held, "program/step.h", "int step(void);\n");
    judged(&held, "offers 'a_table.settle'", "also where a header declares that one, which nobody includes");
    taken_out(&held, "program/step.c");
    put(&held, "test/frame.c", SETTLING REGISTERING);
    judged(&held, "offers 'a_table.settle'", "a file of the tests");
    put(&held, "tools/frame.c", SETTLING REGISTERING);
    judged(&held, "offers 'a_table.settle'", "a second body of it in another folder than the header's");
    world_end(&held);
}

/** A function nobody asked for passes neither by itself nor by one beside it that no user of the header names. */
static void takes_only_what_the_users_come_to(void) {
    world held = framed_world();
    git(&held, "checkout -q -- include/table.h");
    put(&held, "include/core.h", TIERS);
    put(&held, "program/frame.h", "int frame_register(void);\nint core_tiers(void);\n");
    put(&held, "program/frame.c", IDLE "int core_tiers(void) {\n    return core_tiers();\n}\n");
    judged(&held, "offers 'core_tiers'", "a new function the header declares too");
    two_users_of(&held, "program/frame.h:core_tiers", INCLUDES "int more = core_tiers();\n");
    judged(&held, "offers 'core_tiers'", "nor where the users call it and say so of the header");
    two_users_of(&held, "program/frame.h:frame_register", INCLUDES);
    put(&held, "program/frame.h", "int frame_register(void);\nint frame_unused(void);\n");
    put(&held, "program/frame.c", IDLE "int frame_unused(void) {\n    return core_tiers();\n}\n");
    judged(&held, "offers 'core_tiers'", "one called by a function of the header that nobody names");
    judged(&held, "frame_unused of program/frame.c names it, but of two different users of that function by program/frame.h it has none",
           "and it says by which function it would");
    two_users_of(&held, "program/frame.h:frame_register", INCLUDES "int more = frame_unused();\n");
    judged(&held, "offers 'core_tiers'", "the same where they name it and their lines are there for another");
    two_users_of(&held, "program/frame.h:frame_unused", INCLUDES);
    judged(&held, "use.c does not both include it and name frame_unused in code", "and what a line for it lacks");
    two_users_of(&held, "program/frame.h:frame_unused", INCLUDES "int more = frame_unused();\n");
    judged(&held, NULL, "one with lines for it");
    two_users_of(&held, "program/frame.h:frame_register", INCLUDES);
    put(&held, "program/frame.c", "int frame_register(void) {\n    return core_tiers();\n}\n");
    judged(&held, NULL, "one called by the function they name");
    world_end(&held);
}

static void looks_for_the_way_in_the_commit_and_beside_it(void) {
    world held = framed_world();
    commit(&held);
    judged(&held, NULL, "a part whose way through the core repo is committed");
    put(&held, "program/frame.c", IDLE);
    judged(&held, "offers 'a_table.settle'", "the same where the checkout lost it");
    commit(&held);
    put(&held, "program/frame.c", SETTLING REGISTERING);
    judged(&held, "offers 'a_table.settle'", "and where only the checkout has it");
    world_end(&held);
}

static void takes_no_function_for_the_table_it_is_named_after(void) {
    static const char USING[] = "#include \"program/frame.h\"\nint more = a_table();\n";
    world held = framed_world();
    put(&held, "program/frame.h", "int a_table(void);\n");
    two_users_of(&held, "program/frame.h:a_table", USING);
    put(&held, "program/frame.c", "int a_table(void) {\n    return other()->settle();\n}\n");
    judged(&held, "offers 'a_table.settle'", "a function with the name of the table that calls the operation of another");
    put(&held, "program/frame.c", "int a_table(void) {\n    return held(a_table)->settle();\n}\n");
    judged(&held, NULL, "one that names the table in its body");
    world_end(&held);
}

static void asks_two_users_of_the_header(void) {
    static const user_case CASES[] = {
        {"a header one includes", "serves rival\n", "offers 'a_table.settle'"},
        {"a header two include that serve one thing", "serves acmebot\nused program/frame.h:frame_register use.c\n", "offers 'a_table.settle'"},
        {"a comment in place of the include", "serves rival\nused program/frame.h:frame_register comment.c\n", "offers 'a_table.settle'"},
        {"a string in place of the include", "serves rival\nused program/frame.h:frame_register string.c\n", "offers 'a_table.settle'"},
        {"another header of the same name", "serves rival\nused program/frame.h:frame_register other.c\n", "offers 'a_table.settle'"},
        {"the function in place of the header", "serves rival\nused frame_register use.c\n", "offers 'a_table.settle'"},
        {"a header included without a use of the function", "serves rival\nused program/frame.h:frame_register idle.c\n", "offers 'a_table.settle'"},
        {"a use of the function without the header", "serves rival\nused program/frame.h:frame_register start.c\n", "offers 'a_table.settle'"},
        {"the header in one file and the function in the other", "serves rival\nused program/frame.h:frame_register idle.c+start.c\n", NULL},
        {"a header two different ones include", "serves rival\nused program/frame.h:frame_register use.c\n", NULL},
    };
    world held = framed_world();
    user_put(&held, "two/chat", "comment.c", "// #include \"program/frame.h\"\n" STARTS);
    user_put(&held, "two/chat", "string.c", "say(\"program/frame.h\");\n" STARTS);
    user_put(&held, "two/chat", "other.c", "#include \"other/frame.h\"\n" STARTS);
    user_put(&held, "two/chat", "idle.c", "#include \"program/frame.h\"\n// frame_register()\n");
    user_put(&held, "two/chat", "start.c", STARTS);
    for (size_t at = 0; at < sizeof CASES / sizeof CASES[0]; at++) {
        user_says(&held, "two/chat", CASES[at].says);
        judged(&held, CASES[at].wanted, CASES[at].what);
    }
    world_end(&held);
}

static void takes_no_header_of_what_is_offered(void) {
    static const char *const HEADERS[] = {"include/program/frame.h", "other/include/frame.h", "offered/frame.h", "test/frame.h"};
    world held = framed_world();
    write_lists(&held, "", "functions acme/core offered/\n");
    taken_out(&held, "program/frame.h");
    for (size_t at = 0; at < sizeof HEADERS / sizeof HEADERS[0]; at++) {
        char *includes = formatted("#include \"%s\"\n" STARTS, HEADERS[at]);
        char *beside = text_joined(HEADERS[at], "", ".frame.c");
        put(&held, HEADERS[at], "int frame_register(void);\n");
        put(&held, beside, SETTLING REGISTERING);
        char *used = text_joined(HEADERS[at], ":", "frame_register");
        two_users_of(&held, used, includes);
        free(used);
        judged(&held, "offers 'a_table.settle'", HEADERS[at]);
        taken_out(&held, HEADERS[at]);
        taken_out(&held, beside);
        free(beside);
        free(includes);
    }
    world_end(&held);
}

static void takes_a_contract_and_what_belongs_to_it_through_the_core_repo(void) {
    world held = framed_world();
    git(&held, "checkout -q -- include/table.h");
    put(&held, "drawn.contracts", DRAWN_TEXT);
    put(&held, "include/getter.h", GETTER);
    put(&held, "program/frame.c", "int frame_register(void) {\n    return drawn(\"a.drawn.0\");\n}\n");
    judged(&held, NULL, "a contract the function asks for by its id, and its getter");
    put(&held, "program/frame.c", "#define DRAWING \"a.drawn.0\"\nint frame_register(void) {\n    return drawn(DRAWING);\n}\n");
    judged(&held, "offers 'a.drawn.0'", "an id in a define");
    judged(&held, "2 findings", "and the getter with it");
    world_end(&held);
}

void judging_test(void) {
    refuses_every_new_name();
    lets_honest_work_pass();
    holds_main_to_what_it_reached();
    judges_main_by_the_commit_before();
    asks_no_commit_for_a_newer_name();
    reads_paths_that_look_like_an_answer_of_git();
    refuses_what_it_cannot_read();
    refuses_a_dependency_above();
    refuses_a_repo_by_url_alone();
    refuses_a_repo_json_that_hides_a_repo();
    passes_a_repo_json_of_ids();
    reads_what_is_committed();
    judges_the_commit_where_git_sees_a_change();
    judges_what_the_commit_offers();
    reads_the_dependencies_that_are_committed();
    judges_a_folder_of_the_name_the_program_is_checked_out_as();
    refuses_what_a_filter_keeps();
    refuses_a_module_its_settings_hide();
    refuses_a_rendered_text_somebody_wrote();
    says_what_nobody_is_asked_for();
    asks_who_uses_what_is_offered_anew();
    counts_two_users_that_serve_different_things();
    refuses_a_uses_file_longer_than_anybody_writes();
    counts_no_user_twice();
    counts_what_the_name_of_a_repo_tells();
    counts_neither_the_core_repo_nor_two_that_serve_nothing();
    reads_a_user_where_it_works();
    refuses_when_nobody_can_tell_who_uses_it();
    refuses_lists_it_cannot_read();
    takes_an_operation_named_with_what_it_stands_in();
    asks_who_uses_what_a_text_offers();
    takes_the_one_release_of_what_a_used_operation_hands_out();
    takes_the_one_release_of_what_a_used_member_holds();
    takes_the_count_of_a_used_list();
    takes_the_getter_a_used_contract_names();
    takes_only_a_function_with_the_shape_of_a_getter();
    takes_a_text_of_some_contracts();
    takes_a_part_two_use_through_the_core_repo();
    refuses_a_way_through_that_is_not_there();
    takes_only_what_the_users_come_to();
    looks_for_the_way_in_the_commit_and_beside_it();
    takes_no_function_for_the_table_it_is_named_after();
    asks_two_users_of_the_header();
    takes_no_header_of_what_is_offered();
    takes_a_contract_and_what_belongs_to_it_through_the_core_repo();
}
