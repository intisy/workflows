#include "lists.h"

#include <stdlib.h>

#include "git.h"
#include "say.h"

int lists_read(const char *folder, decision_lists *into) {
    char *layers = text_joined(folder, "/", "layers.txt");
    char *names = text_joined(folder, "/", "names.txt");
    int is_read = layers_read(layers, &into->layers) && names_read(names, &into->layers.names, &into->names);
    if (!is_read) {
        say("%s holds no usable names.txt and layers.txt, so nothing passes. Fix: mend them on main of the repo that holds "
            "them, then run this job again",
            folder);
    }
    free(layers);
    free(names);
    return is_read;
}

void lists_release(decision_lists *released) {
    layers_release(&released->layers);
    names_release(&released->names);
}

const layered_repo *lists_self(const decision_lists *lists, const char *repository) {
    const layered_repo *self = NULL;
    text_list identities = {0};
    if (git_is_shallow(repository)) {
        say("%s is no checkout with its whole history. Fix: fetch it whole", repository);
        return NULL;
    }
    git_identities(repository, &identities);
    for (size_t at = 0; at < identities.count && self == NULL; at++) {
        self = layers_repo(&lists->layers, identities.items[at]);
    }
    list_release(&identities);
    if (self == NULL || !self->is_core) {
        say("layers.txt lists no core repo with the first commit of %s. Fix: add its line, `repo <layer> git:<first commit> "
            "<owner>/<repo> core`",
            repository);
        return NULL;
    }
    return self;
}
