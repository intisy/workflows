#ifndef NEUTRAL_CHECKOUT_H
#define NEUTRAL_CHECKOUT_H

#include "text.h"

typedef struct {
    file_outcome outcome;
    text held;
} checkout_file;

/**
 * Which of the two a checkout holds is read. They are judged one by one, since attributes and settings may have git write other
 * bytes into a checkout than it holds, and even call such a file changed.
 */
typedef enum {
    READS_COMMIT,
    /** What git sees no change in is read out of the commit here too, and a link where it leads. */
    READS_CHECKOUT
} checkout_reading;

/** Whether the checkout may hold anything its commit does not; -1 when git refused. */
int checkout_differs(const char *repository);

/** The paths of all files, new ones that nothing ignores included; 0 when git refused. */
int checkout_paths(const char *repository, checkout_reading reading, text_list *into);

/** The files, one for each path; 0 when git refused. */
int checkout_files(const char *repository, checkout_reading reading, const text_list *paths, checkout_file *into);

void checkout_files_release(checkout_file *files, size_t count);

#endif
