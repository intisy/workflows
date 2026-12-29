#include "source.h"

#include <stdio.h>
#include <stdlib.h>

#include "foreign.h"
#include "say.h"

static int say_no_place(const char *repository, const char *head) {
    if (head[0] != '\0' && !is_same_name(repository, head)) {
        say("a change from a fork gets no variable, so nobody can tell which names to look for, and it does not pass. Fix: a "
            "maintainer reads it and pushes its branch to the repo itself");
    } else {
        say("the variable NEUTRAL_NAMES is empty, so nobody can tell which names to look for. Fix: set it for the organization to "
            "the `<owner>/<repo>` whose main holds names.txt and layers.txt");
    }
    return 2;
}

int source_fetch(const char *place, const char *repository, const char *head, const char *server, const char *folder) {
    if (place[0] == '\0') {
        return say_no_place(repository, head);
    }
    if (!is_repo_name(place)) {
        say("the variable NEUTRAL_NAMES is no `<owner>/<repo>`. Fix: set it to the repo whose main holds names.txt and layers.txt");
        return 2;
    }
    foreign_repo repo = {.address = text_formatted("%s/%s.git", server, place), .folder = text_joined(folder, "", "")};
    int is_fetched = foreign_clone_main(&repo);
    foreign_release(&repo);
    if (!is_fetched) {
        say("main of %s, which the variable NEUTRAL_NAMES names, cannot be fetched. Fix: see that it is public and has a main, "
            "then run this job again",
            place);
        return 2;
    }
    printf("::notice title=neutral::the names are read from %s\n", place);
    return 0;
}
