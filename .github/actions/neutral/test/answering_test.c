#include "answering_test.h"

#include <stdlib.h>
#include <string.h>

#include "failing_git.h"
#include "git.h"
#include "harness.h"

#define OTHER "two/shared"
#define PAGES(revision, more) "made-contracts 1\ncontract a.pages " revision "\ndefinition pages 1\noperation pages open status\n" more
#define SERVICE(revision) "{\"id\": \"a.pages\", \"revision\": " revision "}"
#define SERVES(services) "{\"services\": [" services "]}"
#define DESCRIBED(id, revision, table) "{\"id\": \"" id "\", \"revision\": " revision ", \"description\": \"" table "_description\"}"
#define ANSWERED "'a.pages' is answered here, not offered"
#define REFUSED "library.json offers 'a.pages'"

static char *of_other(const world *held, const char *arguments) {
    char *folder = formatted("%s/" OTHER ".git", held->server);
    char *answer = git_line(folder, arguments);
    free(folder);
    return answer;
}

static void lists_with(const world *held, const char *kind) {
    char *root = of_other(held, "rev-list --max-parents=0 development");
    char *line = formatted("repo core git:%s " OTHER " %s\n", root, kind);
    write_lists(held, "", line);
    free(line);
    free(root);
}

/** The same with a second core repo, `two/base`, whether it is there or not. */
static void lists_with_base(const world *held, const char *base_root) {
    char *root = of_other(held, "rev-list --max-parents=0 development");
    char *lines = formatted("repo core git:%s " OTHER " core\nrepo core git:%s two/base core\n", root, base_root);
    write_lists(held, "", lines);
    free(lines);
    free(root);
}

/** Has the checkout pin `two/base` at the commit first, and then the other repo at what the revision stands for there. */
static void pins_base_too(const world *held, const char *base_root, const char *base_commit, const char *revision) {
    char *root = of_other(held, "rev-list --max-parents=0 development");
    char *asked = text_joined("rev-parse", " ", revision);
    char *commit_pinned = of_other(held, asked);
    char *written = formatted("{\"dependencies\": [{\"id\": \"git:%s\", \"commit\": \"%s\"}, {\"id\": \"git:%s\", \"commit\": \"%s\"}]}",
                              base_root, base_commit, root, commit_pinned);
    put(held, "repo.json", written);
    free(written);
    free(commit_pinned);
    free(asked);
    free(root);
}

/** Has the checkout pin the other repo at what the revision stands for there. */
static void pins(const world *held, const char *revision) {
    char *root = of_other(held, "rev-list --max-parents=0 development");
    char *asked = text_joined("rev-parse", " ", revision);
    char *commit_pinned = of_other(held, asked);
    char *written = formatted("{\"dependencies\": [{\"id\": \"git:1111\"}, {\"id\": \"git:%s\", \"commit\": \"%s\"}]}", root, commit_pinned);
    put(held, "repo.json", written);
    free(written);
    free(commit_pinned);
    free(asked);
    free(root);
}

static void begin_users(world *held) {
    user_says(held, "one/loader", "serves acmebot\n");
    user_says(held, "two/chat", "serves rival\n");
}

/** A checkout that serves `a.pages`, whose text the other core repo holds on its development, which it pins. */
static world world_answering(void) {
    world held = world_begun();
    begin_users(&held);
    user_put(&held, OTHER, "start.c", "\n");
    user_put(&held, OTHER, "include/pages.contracts", PAGES("1", ""));
    lists_with(&held, "core");
    pins(&held, "development");
    put(&held, "library.json", SERVES(SERVICE("1")));
    return held;
}

static void takes_what_another_core_repo_offers(void) {
    world held = world_answering();
    judged_saying(&held, ANSWERED, "a served id whose text another core repo offers");
    commit(&held);
    judged_saying(&held, ANSWERED, "the same once committed");
    user_git(&held, OTHER, "branch main");
    user_git(&held, OTHER, "checkout -q main");
    user_put(&held, OTHER, "include/pages.contracts", PAGES("1", "operation pages close nothing\n"));
    pins(&held, "main");
    judged_saying(&held, "which its main holds", "a commit only its main holds");
    user_put(&held, OTHER, "include/pages.contracts", PAGES("1", ""));
    user_git(&held, OTHER, "checkout -q development");
    user_put(&held, OTHER, "include/pages.contracts", PAGES("1", "operation pages close nothing\n# later\n"));
    pins(&held, "main~1");
    judged(&held, REFUSED, "one only its main holds, though development alone tells the same by now");
    world_end(&held);
}

static void refuses_a_commit_that_has_not_landed(void) {
    world held = world_answering();
    user_git(&held, OTHER, "checkout -q -b feature");
    user_put(&held, OTHER, "more.c", "\n");
    pins(&held, "feature");
    judged(&held, REFUSED, "a pin of a feature branch");
    judged(&held, "which neither its development nor its main holds", "which says why");
    world_end(&held);
}

static void refuses_a_commit_of_a_fork(void) {
    world held = world_answering();
    user_git(&held, OTHER, "clone -q . ../fork.git");
    user_git(&held, "two/fork", "commit -q --allow-empty -m forked");
    char *folder = formatted("%s/two/fork.git", held.server);
    char *forked = git_line(folder, "rev-parse HEAD");
    char *root = of_other(&held, "rev-list --max-parents=0 development");
    char *written = formatted("{\"dependencies\": [{\"id\": \"git:%s\", \"at\": [\"two/fork\"], \"commit\": \"%s\"}]}", root, forked);
    put(&held, "repo.json", written);
    judged(&held, REFUSED, "a commit only a fork has, which has the same first commit");
    free(written);
    free(root);
    free(forked);
    free(folder);
    world_end(&held);
}

static void refuses_a_commit_the_branch_only_passed_through(void) {
    world held = world_answering();
    user_put(&held, OTHER, "include/pages.contracts", PAGES("1", "operation pages close nothing\n"));
    user_put(&held, OTHER, "include/pages.contracts", PAGES("1", ""));
    pins(&held, "development~1");
    judged(&held, REFUSED, "an operation that was gone again before anybody judged it");
    user_put(&held, OTHER, "include/pages.contracts", PAGES("2", ""));
    pins(&held, "development~1");
    judged(&held, REFUSED, "a revision that is gone from the tip");
    pins(&held, "development");
    put(&held, "library.json", SERVES(SERVICE("2")));
    judged(&held, NULL, "the one the tip tells");
    world_end(&held);
}

static void refuses_a_text_of_its_own(void) {
    world held = world_answering();
    put(&held, "notes/more.txt", PAGES("1", ""));
    judged(&held, "notes/more.txt offers 'a.pages'", "a text of its own under any name");
    commit(&held);
    taken_out(&held, "notes/more.txt");
    judged(&held, "notes/more.txt offers 'a.pages'", "one only the commit holds");
    commit(&held);
    judged(&held, NULL, "and none again");
    put(&held, "tests/pages.contracts", PAGES("1", "operation pages close nothing\n"));
    judged(&held, REFUSED, "a text in a folder of tests, which offers nothing by itself");
    judged(&held, "holds a text of its own for it", "which says why");
    world_end(&held);
}

static void refuses_another_revision(void) {
    static const struct {
        const char *what;
        const char *services;
    } SERVED[] = {
        {"a revision ahead of the pinned one", SERVICE("2")},
        {"a revision written as a text", SERVICE("\"1\"")},
        {"no revision", "{\"id\": \"a.pages\"}"},
        {"two revisions", SERVICE("1") ", " SERVICE("2")},
        {"the pinned one behind another", SERVICE("2") ", " SERVICE("1")},
        {"an id that stands in another object too", SERVICE("1") ", {\"id\": \"a.other\", \"revision\": 1, \"with\": [{\"id\": \"a.pages\"}]}"},
        {"a member that stands twice", "{\"id\": \"a.pages\", \"revision\": 2, \"revision\": 1}"},
        {"a member written with an escape", "{\"id\": \"a.pages\", \"revision\": 1, \"revisio\\u006e\": 2}"},
        {"what is no JSON", SERVICE("1") ","},
        {"a text with a line end in it", SERVICE("1") ", {\"note\": \"a\nb\"}"},
        {"a number nobody writes", SERVICE("1") ", {\"note\": 1+-.eE}"},
        {"a number that breaks off", SERVICE("1") ", {\"note\": 1.5e}"},
        {"an id under another name", "{\"capability\": \"a.pages\", \"revision\": 1}"},
    };
    world held = world_answering();
    for (size_t at = 0; at < sizeof SERVED / sizeof SERVED[0]; at++) {
        char *written = formatted(SERVES("%s"), SERVED[at].services);
        put(&held, "library.json", written);
        judged(&held, REFUSED, SERVED[at].what);
        free(written);
    }
    put(&held, "library.json", SERVES(SERVICE("1") ", {\"note\": [-0, 0.5, 10e3, 1E-2, true, {}]}"));
    judged(&held, NULL, "every form of a number");
    put(&held, "library.json", "{\"madeAtRunTime\": [" SERVICE("1") "]}");
    judged(&held, REFUSED, "an id that is no service");
    put(&held, "library.json", "{\"services\": [" SERVICE("1") "], \"madeAtRunTime\": [" SERVICE("1") "]}");
    judged(&held, REFUSED, "or is something else too");
    put(&held, "library.json", SERVES(SERVICE("1")));
    put(&held, "more/library.json", SERVES(SERVICE("2")));
    judged(&held, REFUSED, "another revision in a second library.json");
    taken_out(&held, "more/library.json");
    user_put(&held, OTHER, "include/pages.contracts", PAGES("2", ""));
    pins(&held, "development");
    judged(&held, REFUSED, "a revision behind the pinned one");
    world_end(&held);
}

static void refuses_other_words(void) {
#define OPEN(parameters) "made-contracts 1\ncontract a.pages 1\ndefinition pages 1\noperation pages open status\n" parameters
    static const char HANDLE[] = OPEN("  parameter pages handle input none pages_opened - -\n");
    static const char NUMBER[] = OPEN("  parameter pages u32 input none - - -\n");
    world held = world_answering();
    user_put(&held, OTHER, "include/pages.contracts", HANDLE);
    user_put(&held, OTHER, "include/pages.contracts", NUMBER);
    pins(&held, "development~1");
    judged(&held, REFUSED, "an operation whose parameter is another one by now");
    judged(&held, "tells something else by now", "which says why");
    user_put(&held, OTHER, "include/pages.contracts", "made-contracts 1\n\n# the same\ncontract  a.pages 1\ndefinition pages 1\noperation pages open status\nparameter pages u32 input none - - -\n"
                                                      "contract a.other 1\n");
    judged(&held, REFUSED, "still that one");
    pins(&held, "development~1");
    judged(&held, NULL, "the same words among other blanks, before another contract");
    user_put(&held, OTHER, "include/more.contracts", PAGES("1", ""));
    pins(&held, "development");
    judged(&held, REFUSED, "two texts that tell of it");
    world_end(&held);
}

static void refuses_a_circle(void) {
    world held = world_answering();
    user_git(&held, OTHER, "rm -q include/pages.contracts");
    user_put(&held, OTHER, "library.json", SERVES(SERVICE("1")));
    pins(&held, "development");
    judged(&held, REFUSED, "an id the other repo only serves too");
    user_put(&held, OTHER, "tests/pages.contracts", PAGES("1", ""));
    pins(&held, "development");
    judged(&held, REFUSED, "or tells in a folder of tests");
    judged(&held, "where no text it offers tells of it at revision 1", "which says why");
    world_end(&held);
}

static void refuses_a_repo_that_is_no_other_core_repo(void) {
    world held = world_answering();
    lists_with(&held, "");
    judged(&held, REFUSED, "a repo of layers.txt that is no core repo");
    lists_with(&held, "core");
    put(&held, "repo.json", "{\"dependencies\": [{\"id\": \"git:1111\"}]}");
    judged(&held, REFUSED, "a core repo it does not pin");
    world_end(&held);
}

static void refuses_itself(void) {
    world held = world_begun();
    begin_users(&held);
    put(&held, "include/pages.contracts", PAGES("1", ""));
    commit(&held);
    core_served(&held);
    char *root = git_line(held.repository, "rev-list --max-parents=0 HEAD");
    char *own = git_line(held.repository, "rev-parse HEAD");
    char *written = formatted("{\"dependencies\": [{\"id\": \"git:%s\", \"commit\": \"%s\"}]}", root, own);
    git(&held, "rm -q include/pages.contracts");
    put(&held, "repo.json", written);
    put(&held, "library.json", SERVES(SERVICE("1")));
    judged(&held, REFUSED, "a pin of the very repo");
    free(written);
    free(own);
    free(root);
    world_end(&held);
}

static void reads_the_pin_as_the_repo_does(void) {
    static const struct {
        const char *what;
        const char *form;
    } PINS[] = {
        {"a repo named elsewhere", "{\"implements\": [{\"id\": \"git:%s\", \"commit\": \"%s\"}]}"},
        {"two pins of one repo", "{\"dependencies\": [{\"id\": \"git:%s\", \"commit\": \"%s\"}, {\"id\": \"git:%s\", \"commit\": \"1\"}]}"},
        {"a second pin without a commit", "{\"dependencies\": [{\"id\": \"git:%s\", \"commit\": \"%s\"}, {\"id\": \"git:%s\"}]}"},
        {"one before it with a number for a commit", "{\"dependencies\": [{\"commit\": 1, \"id\": \"git:%s\"}, {\"commit\": \"%s\", \"id\": \"git:%s\"}]}"},
        {"two commits in one pin", "{\"dependencies\": [{\"id\": \"git:%s\", \"commit\": \"%s\", \"commit\": \"1\"}]}"},
        {"what is no JSON", "{\"dependencies\": [{\"id\": \"git:%s\", \"commit\": \"%s\"}]"},
        {"two texts of JSON", "{\"dependencies\": [{\"id\": \"git:%s\", \"commit\": \"%s\"}]} {}"},
    };
    static const char *const HIDDEN[] = {
        "{\"dependencies\": [{\"id\": \"git:%s\", \"commit\": \"%s\"}, {\"id\": \"\\u0067it:%s\", \"commit\": \"1\"}]}",
        "{\"dependencies\": [{\"id\": \"git:%s\", \"commit\": \"%s\", \"\\u0063ommit\": \"1\"}]}",
    };
    static const char *const NO_COMMITS[] = {"development", "HEAD", "--all", "\\\"; ls"};
    world held = world_answering();
    char *root = of_other(&held, "rev-list --max-parents=0 development");
    char *landed = of_other(&held, "rev-parse development");
    for (size_t at = 0; at < sizeof PINS / sizeof PINS[0]; at++) {
        char *written = formatted(PINS[at].form, root, landed, root);
        put(&held, "repo.json", written);
        judged(&held, REFUSED, PINS[at].what);
        free(written);
    }
    for (size_t at = 0; at < sizeof HIDDEN / sizeof HIDDEN[0]; at++) {
        char *written = formatted(HIDDEN[at], root, landed, root);
        put(&held, "repo.json", written);
        judged(&held, REFUSED, "a second pin behind an escape");
        judged(&held, "repo.json: writes a letter as an escape", "which is refused by itself");
        free(written);
    }
    for (size_t at = 0; at < sizeof NO_COMMITS / sizeof NO_COMMITS[0]; at++) {
        char *written = formatted("{\"dependencies\": [{\"id\": \"git:%s\", \"commit\": \"%s\"}]}", root, NO_COMMITS[at]);
        put(&held, "repo.json", written);
        judged(&held, REFUSED, "a pin that names no commit");
        free(written);
    }
    pins(&held, "development");
    commit(&held);
    put(&held, "repo.json", "{\"dependencies\": []}");
    judged(&held, REFUSED, "a pin only the commit holds");
    free(landed);
    free(root);
    world_end(&held);
}

static void refuses_what_nobody_can_fetch(void) {
    world held = world_answering();
    char *server = text_copy(held.server, strlen(held.server));
    char *gone = text_joined(held.server, "/", "gone");
    make_folder_for(held.server, "gone/");
    free(held.server);
    held.server = gone;
    judged(&held, REFUSED, "a repo that cannot be fetched");
    judged(&held, "which cannot be fetched", "which says why");
    promote(&held);
    put(&held, "new.c", "\n");
    judged(&held, NULL, "what main holds asks nobody again");
    put(&held, "repo.json", "{\"dependencies\": []}");
    judged(&held, "nobody can tell whether main only answered 'a.pages'", "a pin gone, while nobody can tell what it stood for");
    free(held.server);
    held.server = server;
    judged(&held, REFUSED, "the same where somebody can");
    world_end(&held);
}

static void lets_nothing_come_with_it(void) {
    world held = world_answering();
    put(&held, "library.json", SERVES("{\"id\": \"a.pages\", \"revision\": 1, \"description\": \"core_words_description\"}"));
    judged(&held, NULL, "the description it states");
    put(&held, "include/core.h", "int core_read(void);\ntypedef struct {\n    int (*count)(void);\n} core_words;\n");
    judged(&held, "include/core.h offers 'core_words'", "a table of its own that the description names");
    world_end(&held);
}

static void holds_what_landed_to_the_same(void) {
    world held = world_answering();
    put(&held, "library.json", SERVES("{\"id\": \"a.pages\", \"revision\": 1, \"description\": \"pages_description\"}"));
    promote(&held);
    judged(&held, NULL, "what main answers");
    put(&held, "library.json", SERVES("{\"id\": \"a.pages\", \"revision\": 2, \"description\": \"pages_description\"}"));
    judged(&held, REFUSED, "a revision ahead of the pinned one, after it landed");
    put(&held, "library.json", SERVES("{\"id\": \"a.sheets\", \"revision\": 1, \"description\": \"pages_description\"}"));
    judged(&held, "library.json offers 'a.sheets'", "another id under the same description");
    git(&held, "checkout -q library.json");
    put(&held, "pages.contracts", PAGES("1", ""));
    judged(&held, "pages.contracts offers 'a.pages'", "a text of its own, after it landed");
    taken_out(&held, "pages.contracts");
    user_git(&held, OTHER, "checkout -q -b feature");
    user_put(&held, OTHER, "include/pages.contracts", PAGES("1", "operation pages close nothing\n"));
    pins(&held, "feature");
    judged(&held, REFUSED, "a pin of a feature branch, after it landed");
    user_git(&held, OTHER, "checkout -q development");
    user_git(&held, OTHER, "merge -q feature");
    judged_saying(&held, ANSWERED, "the same once that has landed");
    user_put(&held, OTHER, "include/pages.contracts", PAGES("2", ""));
    pins(&held, "development~1");
    judged(&held, REFUSED, "another pin at a revision the other repo has left behind");
    git(&held, "checkout -q repo.json");
    put(&held, "new.c", "\n");
    judged(&held, NULL, "while the pin main has stays good");
    world_end(&held);
}

/** What main serves by a commit its repo or layers.txt has left behind is judged as if it were new. */
static void judges_anew_what_lost_its_ground(void) {
    static const char OWN[] = PAGES("1", "operation pages mine nothing\n");
    world held = world_answering();
    user_put(&held, OTHER, "later.c", "\n");
    pins(&held, "development");
    put(&held, "library.json", SERVES(DESCRIBED("a.pages", "1", "pages")));
    promote(&held);
    user_git(&held, OTHER, "reset -q --hard HEAD~1");
    put(&held, "new.c", "\n");
    judged(&held, NULL, "nothing of it changed, though the other repo took its commit back");
    put(&held, "library.json", SERVES(DESCRIBED("b.own", "1", "pages")));
    judged(&held, "library.json offers 'b.own'", "another id in its place, after the other repo took its commit back");
    put(&held, "library.json", SERVES(DESCRIBED("a.pages", "2", "pages")));
    judged(&held, REFUSED, "a revision more, after that");
    git(&held, "checkout -q library.json");
    put(&held, "pages.contracts", OWN);
    judged(&held, "pages.contracts offers 'a.pages'", "a text of its own, after that");
    taken_out(&held, "pages.contracts");
    pins(&held, "development");
    judged_saying(&held, ANSWERED, "a pin of what the other repo holds now");
    git(&held, "checkout -q repo.json");
    lists_with(&held, "");
    judged(&held, NULL, "nothing of it changed, though layers.txt calls the other repo a core repo no more");
    put(&held, "library.json", SERVES(DESCRIBED("b.own", "1", "pages")));
    judged(&held, "library.json offers 'b.own'", "another id in its place, after that");
    write_lists(&held, "", "");
    put(&held, "repo.json", "{\"dependencies\": []}");
    judged(&held, "library.json offers 'b.own'", "or after layers.txt lost its line");
    judged(&held, "which layers.txt places nowhere", "which says why");
    world_end(&held);
}

static void refuses_a_commit_nobody_can_read(void) {
    static const char *const NO_IDS[] = {"HEAD", "\\\"; ls"};
    world held = world_answering();
    char *root = of_other(&held, "rev-list --max-parents=0 development");
    char *written = formatted("{\"dependencies\": [{\"id\": \"git:%s\", \"commit\": \"1111111111111111111111111111111111111111\"}]}", root);
    put(&held, "repo.json", written);
    promote(&held);
    put(&held, "library.json", SERVES(SERVICE("2")));
    judged(&held, "nobody can tell whether main only answered 'a.pages'", "a revision more, while the commit main pins is gone");
    judged(&held, "a commit that repo does not hold any more. Fix: leave that pin and 'a.pages' as main has them", "which says why");
    free(written);
    for (size_t at = 0; at < sizeof NO_IDS / sizeof NO_IDS[0]; at++) {
        put(&held, "library.json", SERVES(SERVICE("1")));
        written = formatted("{\"dependencies\": [{\"id\": \"git:%s\", \"commit\": \"%s\"}]}", root, NO_IDS[at]);
        put(&held, "repo.json", written);
        promote(&held);
        put(&held, "library.json", SERVES(SERVICE("2")));
        judged(&held, "which is no whole id of a commit. Fix: leave that pin", "a revision more, while main pins what is no commit");
        free(written);
    }
    free(root);
    world_end(&held);
}

/** A repo below may have no long-lived branch at all, and its pin has to move beside an id without a text. */
static void asks_a_commit_whatever_its_repo_calls_its_branch(void) {
    world held = world_begun();
    begin_users(&held);
    user_put(&held, OTHER, "start.c", "\n");
    lists_with(&held, "");
    pins(&held, "development");
    put(&held, "library.json", SERVES(SERVICE("1")));
    promote(&held);
    user_put(&held, OTHER, "later.c", "\n");
    pins(&held, "development");
    char *root = of_other(&held, "rev-list --max-parents=0 development");
    user_git(&held, OTHER, "branch -m master");
    judged(&held, NULL, "a moved pin of a repo that has only a master, beside an id without a text");
    user_git(&held, OTHER, "checkout -q --orphan other");
    user_git(&held, OTHER, "commit -q -m other");
    user_git(&held, OTHER, "branch -q -D master");
    user_git(&held, OTHER, "reflog expire --expire=now --all");
    user_git(&held, OTHER, "gc -q --prune=now");
    judged(&held, "Fix: leave that pin and 'a.pages' as main has them", "the same once that repo lost the commit");
    free(root);
    world_end(&held);
}

static void refuses_what_git_does_not_tell(void) {
    world held = world_answering();
    git_fails_at(FAILS_AT_HISTORIES);
    judged(&held, "does not count as answered by two/shared", "a history git does not tell");
    judged(&held, "which cannot be fetched", "which says why");
    git_fails_at(FAILS_NOWHERE);
    promote(&held);
    put(&held, "new.c", "\n");
    judged(&held, NULL, "what main answers, while git tells all");
    git_fails_at(FAILS_AT_PINS_BEFORE);
    judged(&held, "git does not tell what repo.json pinned", "a repo.json git does not tell");
    git_fails_at(FAILS_NOWHERE);
    world_end(&held);
}

static void reads_a_text_wherever_it_stands(void) {
    world held = world_answering();
    put(&held, "include/pages.h", PAGES("1", ""));
    judged(&held, "include/pages.h offers 'a.pages'", "a text of its own among the headers");
    world_end(&held);
}

static void judges_anew_what_an_unclear_file_pinned(void) {
    world held = world_answering();
    put(&held, "repo.json", "{\"dependencies\": [], \"dependencies\": []}");
    promote(&held);
    put(&held, "new.c", "\n");
    judged(&held, REFUSED, "an id main serves beside a repo.json that reads two ways");
    judged(&held, "its repo.json can be read in two ways", "which says why");
    pins(&held, "development");
    commit(&held);
    judged_saying(&held, ANSWERED, "a repo.json that is clear again");
    promote(&held);
    char *root = of_other(&held, "rev-list --max-parents=0 development");
    char *landed = of_other(&held, "rev-parse development");
    char *twice = formatted("{\"dependencies\": [{\"id\": \"git:%s\", \"commit\": \"%s\"}, {\"id\": \"git:%s\", \"commit\": \"1\"}]}", root,
                            landed, root);
    put(&held, "repo.json", twice);
    judged(&held, REFUSED, "a second pin beside the one that answers, after it landed");
    free(twice);
    free(landed);
    free(root);
    world_end(&held);
}

/** A table a header offers is free for the first text that tells of it, but not while an id of library.json describes it. */
static void keeps_what_an_answered_id_describes(void) {
    static const char WORDS[] = "typedef struct {\n    int (*count)(void);\n} words;\n";
    world held = world_answering();
    put(&held, "include/words.h", WORDS);
    put(&held, "library.json", SERVES(DESCRIBED("a.pages", "1", "words")));
    promote(&held);
    put(&held, "words.contracts", "made-contracts 1\ncontract b.own 1\ndefinition words 1\noperation words count status\n");
    judged(&held, "words.contracts offers 'b.own'", "a contract for a table an answered id describes");
    user_put(&held, OTHER, "later.c", "\n");
    pins(&held, "development");
    judged(&held, "words.contracts offers 'b.own'", "the same while the pin moves");
    world_end(&held);
}

static void forgets_no_more_than_the_answered_id(void) {
    world held = world_answering();
    put(&held, "library.json", SERVES(DESCRIBED("a.pages", "1", "pages") ", " DESCRIBED("a.words", "1", "words")));
    promote(&held);
    user_put(&held, OTHER, "later.c", "\n");
    pins(&held, "development");
    put(&held, "library.json", SERVES(DESCRIBED("a.pages", "1", "pages") ", " DESCRIBED("b.words", "1", "words")));
    judged_saying(&held, ANSWERED, "an id of its own renamed beside one that is judged again");
    put(&held, "library.json", SERVES(DESCRIBED("a.pages", "1", "pages") ", " DESCRIBED("b.words", "1", "other")));
    judged(&held, "library.json offers 'b.words'", "but not under another description");
    world_end(&held);
}

/** An id its own users passed stays its own where another core repo comes to offer it, so nothing new takes its place. */
static void leaves_a_passed_id_in_its_place(void) {
    world held = world_answering();
    put(&held, "repo.json", "{\"dependencies\": []}");
    put(&held, "library.json", SERVES(DESCRIBED("a.pages", "1", "pages")));
    promote(&held);
    pins(&held, "development");
    put(&held, "library.json", SERVES(DESCRIBED("a.pages", "1", "pages") ", " DESCRIBED("b.own", "1", "pages")));
    judged(&held, "library.json offers 'b.own'", "a second id under the description of one that passed");
    world_end(&held);
}

static void asks_every_pin(void) {
    static const char NOWHERE[] = "2222222222222222222222222222222222222222";
    world held = world_answering();
    user_put(&held, "two/base", "base.c", "\n");
    char *folder = formatted("%s/two/base.git", held.server);
    char *base = git_line(folder, "rev-parse development");
    lists_with_base(&held, base);
    pins_base_too(&held, base, base, "development");
    judged_saying(&held, ANSWERED, "the second of two pins");
    promote(&held);
    user_put(&held, OTHER, "include/pages.contracts", PAGES("2", ""));
    user_put(&held, "two/base", "more.c", "\n");
    char *next = git_line(folder, "rev-parse development");
    pins_base_too(&held, base, next, "development~1");
    judged(&held, NULL, "another pin moved, while the one that answers stays behind its branch");
    pins_base_too(&held, base, base, "development");
    judged(&held, REFUSED, "the one that answers moved to another revision");
    git(&held, "checkout -q repo.json");
    lists_with_base(&held, NOWHERE);
    pins_base_too(&held, NOWHERE, NOWHERE, "development~1");
    judged(&held, REFUSED, "a pin gone that layers.txt places nowhere");
    free(next);
    free(base);
    free(folder);
    world_end(&held);
}

static void asks_on_where_one_pin_is_unknown(void) {
    static const char NOWHERE[] = "2222222222222222222222222222222222222222";
    world held = world_answering();
    lists_with_base(&held, NOWHERE);
    pins_base_too(&held, NOWHERE, NOWHERE, "development");
    held.listing = formatted("%stwo/base\tfalse\tfalse\n", held.listing);
    judged_saying(&held, ANSWERED, "a pin that answers behind one that cannot be fetched");
    put(&held, "library.json", SERVES(SERVICE("2")));
    judged(&held, REFUSED, "a revision neither is known to tell");
    judged(&held, "two/base at 222222222222, which cannot be fetched", "which names the one nobody could ask");
    put(&held, "library.json", SERVES(SERVICE("1")));
    promote(&held);
    put(&held, "library.json", SERVES(SERVICE("2")));
    judged(&held, REFUSED, "the same after it landed, as the other pin tells that main only answered");
    user_git(&held, OTHER, "rm -q include/pages.contracts");
    user_put(&held, OTHER, "later.c", "\n");
    put(&held, "library.json", SERVES(SERVICE("1")));
    pins_base_too(&held, NOWHERE, NOWHERE, "development");
    promote(&held);
    put(&held, "library.json", SERVES(SERVICE("2")));
    judged(&held, "nobody can tell whether main only answered 'a.pages'", "and refused where no pin tells and one is unknown");
    world_end(&held);
}

static void reads_no_deeper_than_people_write(void) {
    enum { DEPTH = 7000 };
    world held = world_answering();
    char deep[DEPTH + 1];
    memset(deep, '[', DEPTH);
    deep[DEPTH] = '\0';
    char *written = formatted("{\"services\": [" SERVICE("1") "], \"more\": %s", deep);
    put(&held, "library.json", written);
    judged(&held, REFUSED, "a library.json of many lists in each other");
    put(&held, "library.json", "{\"services\": [" SERVICE("1") "], \"more\": [[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]}");
    judged(&held, REFUSED, "and one that is whole");
    free(written);
    world_end(&held);
}

static void leaves_what_it_offers_itself_alone(void) {
    world held = world_begun();
    begin_users(&held);
    user_put(&held, OTHER, "start.c", "\n");
    lists_with(&held, "core");
    pins(&held, "development");
    put(&held, "library.json", SERVES(SERVICE("1")));
    promote(&held);
    put(&held, "library.json", SERVES(SERVICE("2")));
    judged(&held, NULL, "a revision more of an id its own users passed");
    put(&held, "pages.contracts", "made-contracts 1\ncontract a.pages 2\n");
    judged(&held, NULL, "and its first text");
    world_end(&held);
}

static void lists_organizations_for_what_may_be_asked(void) {
    world held = world_answering();
    promote(&held);
    char *asked = formatted("organizations \"%s\" \"%s\"", held.lists, held.repository);
    ran_saying(&held, asked, "one", 0, "nothing new since main");
    put(&held, "library.json", SERVES(SERVICE("2")));
    ran_saying(&held, asked, "one", 1, "a revision more of what main may only answer");
    free(asked);
    world_end(&held);
}

static void judges_it_each_day(void) {
    world held = world_answering();
    commit(&held);
    core_served(&held);
    char *arguments = daily(&held, "cores", "acme/core acme/core");
    ran(&held, arguments, NULL, "both branches of a core repo that answers, twice");
    free(arguments);
    world_end(&held);
}

void answering_test(void) {
    takes_what_another_core_repo_offers();
    refuses_a_commit_that_has_not_landed();
    refuses_a_commit_of_a_fork();
    refuses_a_commit_the_branch_only_passed_through();
    refuses_a_text_of_its_own();
    refuses_another_revision();
    refuses_other_words();
    refuses_a_circle();
    refuses_a_repo_that_is_no_other_core_repo();
    refuses_itself();
    reads_the_pin_as_the_repo_does();
    refuses_what_nobody_can_fetch();
    lets_nothing_come_with_it();
    holds_what_landed_to_the_same();
    judges_anew_what_lost_its_ground();
    refuses_a_commit_nobody_can_read();
    asks_a_commit_whatever_its_repo_calls_its_branch();
    refuses_what_git_does_not_tell();
    reads_a_text_wherever_it_stands();
    judges_anew_what_an_unclear_file_pinned();
    keeps_what_an_answered_id_describes();
    forgets_no_more_than_the_answered_id();
    leaves_a_passed_id_in_its_place();
    asks_every_pin();
    asks_on_where_one_pin_is_unknown();
    reads_no_deeper_than_people_write();
    leaves_what_it_offers_itself_alone();
    lists_organizations_for_what_may_be_asked();
    judges_it_each_day();
}
