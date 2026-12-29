#include "checkout.h"

#include <stdlib.h>
#include <string.h>

#include "git.h"

#define LINK_MODE "120000 "

static void append_links(const text_list *entries, text_list *into) {
    for (size_t at = 0; at < entries->count; at++) {
        const char *path = strchr(entries->items[at], '\t');
        if (path != NULL && starts_with(entries->items[at], LINK_MODE)) {
            list_append(into, path + 1, strlen(path + 1));
        }
    }
}

/** The files whose bytes in the checkout count: those changed since the commit, new ones and links. */
static int find_loose(const char *repository, text_list *into) {
    text_list entries = {0};
    int answered = git_items(repository, "diff --name-only -z --no-renames --ignore-submodules=none HEAD", into) &&
                   git_items(repository, "ls-files -z --others --exclude-standard", into) &&
                   git_items(repository, "ls-files -z --stage", &entries);
    append_links(&entries, into);
    list_release(&entries);
    return answered;
}

static checkout_file read_loose(const char *repository, const char *path) {
    checkout_file file = {0};
    char *full = text_joined(repository, "/", path);
    file.outcome = file_read(full, &file.held);
    free(full);
    return file;
}

int checkout_differs(const char *repository) {
    text_list loose = {0};
    int differs = find_loose(repository, &loose) ? loose.count > 0 : -1;
    list_release(&loose);
    return differs;
}

int checkout_paths(const char *repository, checkout_reading reading, text_list *into) {
    return git_items(repository,
                     reading == READS_COMMIT ? "ls-tree -r -z --name-only --full-tree HEAD"
                                             : "ls-files -z --cached --others --exclude-standard",
                     into);
}

int checkout_files(const char *repository, checkout_reading reading, const text_list *paths, checkout_file *into) {
    text_list loose = {0};
    git_file *committed = memory_grown(NULL, paths->count + 1, sizeof *committed);
    memset(committed, 0, (paths->count + 1) * sizeof *committed);
    memset(into, 0, paths->count * sizeof *into);
    int answered = paths->count == 0 || ((reading == READS_COMMIT || find_loose(repository, &loose)) &&
                                         git_files_at(repository, "HEAD", paths, committed));
    for (size_t at = 0; at < paths->count; at++) {
        if (reading == READS_COMMIT || (answered && committed[at].is_there && !list_holds(&loose, paths->items[at]))) {
            into[at] = (checkout_file){committed[at].is_there ? FILE_READ : FILE_MISSING, committed[at].held};
        } else {
            text_release(&committed[at].held);
            into[at] = read_loose(repository, paths->items[at]);
        }
    }
    free(committed);
    list_release(&loose);
    return answered;
}

void checkout_files_release(checkout_file *files, size_t count) {
    for (size_t at = 0; at < count; at++) {
        text_release(&files[at].held);
    }
    free(files);
}
