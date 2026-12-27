#include "lists.h"

#include <stdio.h>
#include <stdlib.h>

#include "git.h"

int lists_read(const char *folder, decision_lists *into) {
    char *layers = text_joined(folder, "/", "layers.txt");
    char *names = text_joined(folder, "/", "names.txt");
    char *users = text_joined(folder, "/", "users.txt");
    char *answers = text_joined(folder, "/", "answers.txt");
    char *through = text_joined(folder, "/", "through.txt");
    int is_read = layers_read(layers, &into->layers) && names_read(names, &into->layers.names, &into->names) &&
                  users_read(users, &into->names, &into->users) && answers_read(answers, &into->users, &into->answers) &&
                  through_read(through, &into->users, &into->through);
    if (!is_read) {
        fprintf(stderr,
                "neutral-core: %s holds no usable names.txt, layers.txt, users.txt, answers.txt and through.txt\n",
                folder);
    }
    free(layers);
    free(names);
    free(users);
    free(answers);
    free(through);
    return is_read;
}

void lists_release(decision_lists *released) {
    layers_release(&released->layers);
    names_release(&released->names);
    users_release(&released->users);
    answers_release(&released->answers);
    through_release(&released->through);
}

const layered_repo *lists_self(const decision_lists *lists, const char *repository) {
    const layered_repo *self = NULL;
    text_list identities = {0};
    if (git_is_shallow(repository)) {
        fprintf(stderr, "neutral-core: %s is no checkout with its whole history. Fix: fetch it whole\n", repository);
        return NULL;
    }
    git_identities(repository, &identities);
    for (size_t at = 0; at < identities.count && self == NULL; at++) {
        self = layers_repo(&lists->layers, identities.items[at]);
    }
    list_release(&identities);
    if (self == NULL || !self->is_core) {
        fprintf(stderr, "neutral-core: layers.txt lists no core repo with the first commit of %s\n", repository);
        return NULL;
    }
    return self;
}
