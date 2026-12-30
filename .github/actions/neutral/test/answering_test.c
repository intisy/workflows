#include "answering_test.h"

#include <stdlib.h>
#include <string.h>

#include "git.h"
#include "harness.h"

#define OTHER "two/shared"
#define PAGES(revision, more) "made-contracts 1\ncontract a.pages " revision "\ndefinition pages 1\noperation pages open status\n" more
#define SERVICE(revision) "{\"id\": \"a.pages\", \"revision\": " revision "}"
#define SERVES(services) "{\"services\": [" services "]}"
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
    user_put(&held, OTHER, "include/pages.contracts", PAGES("1", "operation pages close nothing\noperation pages leave status\n"));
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
    };
    world held = world_answering();
    for (size_t at = 0; at < sizeof SERVED / sizeof SERVED[0]; at++) {
        char *written = formatted(SERVES("%s"), SERVED[at].services);
        put(&held, "library.json", written);
        judged(&held, REFUSED, SERVED[at].what);
        free(written);
    }
    put(&held, "library.json", "{\"madeAtRunTime\": [" SERVICE("1") "]}");
    judged(&held, REFUSED, "an id that is no service");
    put(&held, "library.json", "{\"services\": [" SERVICE("1") "], \"madeAtRunTime\": [" SERVICE("1") "]}");
    judged(&held, REFUSED, "or is something else too");
    put(&held, "library.json", SERVES(SERVICE("1")));
    put(&held, "more/library.json", SERVES(SERVICE("2")));
    judged(&held, REFUSED, "another revision in a second library.json");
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
        {"two commits in one pin", "{\"dependencies\": [{\"id\": \"git:%s\", \"commit\": \"%s\", \"commit\": \"1\"}]}"},
        {"what is no JSON", "{\"dependencies\": [{\"id\": \"git:%s\", \"commit\": \"%s\"}]"},
        {"two texts of JSON", "{\"dependencies\": [{\"id\": \"git:%s\", \"commit\": \"%s\"}]} {}"},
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
    refuses_a_circle();
    refuses_a_repo_that_is_no_other_core_repo();
    refuses_itself();
    reads_the_pin_as_the_repo_does();
    refuses_what_nobody_can_fetch();
    lets_nothing_come_with_it();
    holds_what_landed_to_the_same();
    leaves_what_it_offers_itself_alone();
    lists_organizations_for_what_may_be_asked();
    judges_it_each_day();
}
