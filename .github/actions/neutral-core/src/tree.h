#ifndef NEUTRAL_CORE_TREE_H
#define NEUTRAL_CORE_TREE_H

#include "text.h"

/** A state of a repo: what a commit holds, or the files of the checkout, uncommitted ones included, where it is NULL. */
typedef struct {
    const char *repository;
    const char *commit;
} source_tree;

/** Reads a file the repo holds in that state; 0 for one it does not, such as an ignored one or one outside of it. */
int tree_read(const source_tree *tree, const char *path, text *into);

#endif
