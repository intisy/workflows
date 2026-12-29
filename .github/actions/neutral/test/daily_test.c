#include "daily_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "harness.h"

#define CALLS "int main(void) {\n    return core_read();\n}\n"

static void names_fetched(const world *held, const char *place, const char *head, const char *wanted, const char *what) {
    static int fetched;
    char *arguments = formatted("names \"%s\" acme/core \"%s\" \"file://%s%s\" \"%s/names%d\"", place, head, held->server[0] == '/' ? "" : "/",
                                held->server, held->folder, ++fetched);
    if (wanted != NULL && wanted[0] == ':') {
        ran_saying(held, arguments, wanted, 1, what);
    } else {
        ran(held, arguments, wanted, what);
    }
    free(arguments);
}

static void reads_the_names_where_the_organization_says(void) {
    world held = world_begun();
    user_put(&held, "one/lists", "names.txt", "core letters acmebot\n");
    names_fetched(&held, "one/lists", "", "main of one/lists, which the variable NEUTRAL_NAMES names, cannot be fetched", "a repo without main");
    user_git(&held, "one/lists", "branch main");
    names_fetched(&held, "one/lists", "", "::notice title=neutral::the names are read from one/lists", "the repo the variable names");
    names_fetched(&held, "one/lists", "other/core", "::notice title=neutral::", "for a fork that got the variable after all");
    names_fetched(&held, "", "", "the variable NEUTRAL_NAMES is empty", "no variable");
    names_fetched(&held, "", "Acme/Core", "set it for the organization", "no variable, for a branch of the repo itself");
    names_fetched(&held, "", "other/core", "a maintainer reads it and pushes its branch to the repo itself", "no variable, for a fork");
    names_fetched(&held, "one/gone", "", "cannot be fetched", "a repo that is not there");
    names_fetched(&held, "one", "", "is no `<owner>/<repo>`", "a variable that names no repo");
    names_fetched(&held, "one/lists;git", "", "is no `<owner>/<repo>`", "or holds what a shell reads");
    names_fetched(&held, "../lists", "", "is no `<owner>/<repo>`", "or leaves the server");
    world_end(&held);
}

static void looks_in_organizations_only_for_something_new(void) {
    world held = world_begun();
    char *asked = formatted("organizations \"%s\" \"%s\"", held.lists, held.repository);
    char *always = formatted("organizations \"%s\"", held.lists);
    ran_saying(&held, asked, "one", 0, "nothing new, so nobody to list");
    ran_saying(&held, always, "one", 1, "without a checkout");
    put(&held, "include/core.h", "int core_read(void);\nint core_tiers(void);\n");
    ran_saying(&held, asked, "two", 1, "something new");
    write_to(held.lists, "layers.txt", "");
    ran(&held, asked, "holds no usable", "lists that cannot be read");
    free(always);
    free(asked);
    world_end(&held);
}

static void cores_judged(const world *held, const char *cores, const char *wanted, const char *what) {
    char *arguments = daily(held, "cores", cores);
    ran(held, arguments, wanted, what);
    free(arguments);
}

static void judges_both_branches_of_a_core_repo(void) {
    world held = world_begun();
    core_served(&held);
    cores_judged(&held, "acme/core", "main of acme/core is refused", "a main with one commit, which nothing can be compared with");
    commit(&held);
    git(&held, "push -q ../server/acme/core.git development development:main");
    cores_judged(&held, "acme/core", NULL, "two branches with nothing new");
    put(&held, "new.c", "// rival\n");
    commit(&held);
    git(&held, "push -q ../server/acme/core.git development");
    cores_judged(&held, "acme/core", "development of acme/core is refused", "a name development gained");
    git(&held, "push -q ../server/acme/core.git development:main");
    cores_judged(&held, "acme/core", "main of acme/core is refused", "a name main gained past the check");
    cores_judged(&held, "acme/gone", "acme/gone cannot be cloned", "a core repo that is not there");
    git(&held, "push -q ../server/acme/core.git :development");
    cores_judged(&held, "acme/core", "development of acme/core is not there", "one without development");
    world_end(&held);
}

static void uses_judged(const world *held, const char *wanted, const char *what) {
    char *arguments = daily(held, "users", "");
    ran(held, arguments, wanted, what);
    free(arguments);
}

typedef struct {
    const char *what;
    const char *says;
    const char *wanted;
} line_case;

/** What a repo says whose `use.c` calls `core_read` on development, and whose `new.c` calls more on the branch `next` alone. */
static const line_case LINES[] = {
    {"a line that holds", "serves acmebot\nused core_read use.c\n", NULL},
    {"a header the core repo has", "serves acmebot\nused program/frame.h:frame_register use.c\n", NULL},
    {"a file that uses it no more", "serves acmebot\nused core_read other.c\n", "line 2 of its .github/uses.txt, core_read: other.c does not name it"},
    {"a header it includes no more", "serves acmebot\nused program/frame.h:frame_register other.c\n", "program/frame.h:frame_register: other.c does not both include it and name frame_register in code"},
    {"a header whose function it dropped for another one of it", "serves acmebot\nused program/frame.h:frame_register coming.c\n",
     "coming.c does not both include it and name frame_register in code"},
    {"a function the header does not declare", "serves acmebot\nused program/frame.h:other bare.c\n",
     "program/frame.h:other: no core repo offers that"},
    {"a header it includes without a use of what that declares", "serves acmebot\nused program/frame.h:frame_register bare.c\n",
     "bare.c does not both include it and name frame_register in code"},
    {"a header with a use of what only main declares by it", "serves acmebot\nused program/frame.h:frame_former former.c\n", NULL},
    {"a header with a use of what only development declares by it", "serves acmebot\nused program/frame.h:frame_coming coming.c\n", NULL},
    {"a header that has not landed", "serves acmebot\nused program/later.h:later_begun later.c at next\n", NULL},
    {"one that has not landed and is not used", "serves acmebot\nused program/later.h:later_ended later.c at next\n",
     "later.c does not both include it and name later_ended in code"},
    {"a part no core repo offers", "serves acmebot\nused core_gone use.c\n", "no core repo offers that"},
    {"a header no core repo has", "serves acmebot\nused program/gone.h:gone_begun use.c\n", "no core repo offers that"},
    {"a header the core repo offers the functions of", "serves acmebot\nused include/core.h:core_read use.c\n", "no core repo offers that"},
    {"a part that has not landed, for one that has not either", "serves acmebot\nused core_later new.c at next\n", NULL},
    {"a part that is there, for one that has not landed", "serves acmebot\nused core_read new.c at next\n", NULL},
    {"a branch whose file does not use it", "serves acmebot\nused core_later other.c at next\n", "other.c does not name it"},
    {"a branch whose file shows an operation beside an empty string", "serves acmebot\nused a_table.later empty.c at next\n",
     "empty.c does not name it"},
    {"a branch that is gone", "serves acmebot\nused core_read new.c at gone\n", "its branch is gone"},
    {"a branch that has landed", "serves acmebot\nused core_read use.c at landed\n", "its branch has landed"},
    {"a branch told where development uses it already", "serves acmebot\nused core_read use.c at next\n", "uses that without the branch already"},
    {"a uses.txt that cannot be read", "serves acmebot\nused\n", "one/loader: .github/uses.txt: line 2"},
    {"a repo that serves nothing and is no core repo", "serves nothing\n", "which only a core repo may"},
};

static void judges_what_each_repo_says(void) {
    world held = world_begun();
    put(&held, "program/frame.h", "int frame_register(void);\nint frame_former(void);\n");
    commit(&held);
    core_served(&held);
    put(&held, "program/frame.h", "int frame_register(void);\nint frame_coming(void);\n");
    commit(&held);
    git(&held, "push -q ../server/acme/core.git development");
    user_put(&held, "one/loader", "other.c", "int main(void);\n");
    user_put(&held, "two/chat", "other.c", "int main(void);\n");
    user_put(&held, "one/loader", "use.c", "#include \"program/frame.h\"\nint begun = frame_register();\n" CALLS);
    user_put(&held, "one/loader", "bare.c", "#include \"program/frame.h\"\nint begun = other();\n");
    user_put(&held, "one/loader", "former.c", "#include \"program/frame.h\"\nint begun = frame_former();\n");
    user_put(&held, "one/loader", "coming.c", "#include \"program/frame.h\"\nint begun = frame_coming();\n");
    user_git(&held, "one/loader", "branch landed");
    user_git(&held, "one/loader", "checkout -q -b next");
    user_put(&held, "one/loader", "new.c", CALLS "int more = core_later();\n");
    user_put(&held, "one/loader", "later.c", "#include \"program/later.h\"\nint begun = later_begun();\n");
    user_put(&held, "one/loader", "empty.c", "open(\"\").later();\n");
    user_git(&held, "one/loader", "checkout -q development");
    for (size_t at = 0; at < sizeof LINES / sizeof LINES[0]; at++) {
        user_says(&held, "one/loader", LINES[at].says);
        uses_judged(&held, LINES[at].wanted, LINES[at].what);
    }
    user_says(&held, "one/loader", "serves acmebot\n");
    git(&held, "push -q ../server/acme/core.git :development");
    uses_judged(&held, "acme/core does not tell what its development and its main offer", "a core repo without development");
    world_end(&held);
}

static void finds_a_part_only_one_branch_offers(void) {
    static const char SAYS[] = "serves acmebot\nused core_read use.c\n";
    world held = world_begun();
    core_served(&held);
    user_put(&held, "one/loader", "use.c", CALLS);
    user_put(&held, "two/chat", "use.c", CALLS);
    user_says(&held, "one/loader", SAYS);
    put(&held, "include/core.h", "int core_other(void);\n");
    commit(&held);
    git(&held, "push -q ../server/acme/core.git development");
    uses_judged(&held, NULL, "a part main still offers");
    git(&held, "push -q ../server/acme/core.git development:main");
    uses_judged(&held, "no core repo offers that", "one neither offers");
    world_end(&held);
}

void daily_test(void) {
    reads_the_names_where_the_organization_says();
    looks_in_organizations_only_for_something_new();
    judges_both_branches_of_a_core_repo();
    judges_what_each_repo_says();
    finds_a_part_only_one_branch_offers();
}
