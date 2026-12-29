#ifndef NEUTRAL_CHECKOUT_H
#define NEUTRAL_CHECKOUT_H

#include "text.h"

typedef struct {
    file_outcome outcome;
    text held;
} checkout_file;

/**
 * The files as the checkout has them, one for each path; 0 when git refused.
 *
 * @implNote What is committed and not changed since is read out of the commit, since the attributes of a repo may have git
 * write other bytes into the checkout than everybody else gets. A link is read where it leads.
 */
int checkout_files(const char *repository, const text_list *paths, checkout_file *into);

void checkout_files_release(checkout_file *files, size_t count);

#endif
