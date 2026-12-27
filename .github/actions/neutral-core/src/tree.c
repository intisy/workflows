#include "tree.h"

#include <stdlib.h>
#include <string.h>

#include "git.h"

static int read_from_checkout(const char *repository, const char *path, text *into) {
    text_list all = {0};
    char *full = text_joined(repository, "/", path);
    int is_read = git_items(repository, "ls-files -z --cached --others --exclude-standard", &all) &&
                  list_holds(&all, path) && file_read(full, into) == FILE_READ;
    free(full);
    list_release(&all);
    return is_read;
}

static int read_from_commit(const source_tree *tree, const char *path, text *into) {
    text_list paths = {0};
    git_file held = {0};
    list_append(&paths, path, strlen(path));
    int is_read = git_files_at(tree->repository, tree->commit, &paths, &held) && held.is_there;
    if (is_read) {
        *into = held.held;
    } else {
        text_release(&held.held);
    }
    list_release(&paths);
    return is_read;
}

int tree_read(const source_tree *tree, const char *path, text *into) {
    return tree->commit == NULL ? read_from_checkout(tree->repository, path, into) : read_from_commit(tree, path, into);
}
