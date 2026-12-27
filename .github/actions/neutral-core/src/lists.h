#ifndef NEUTRAL_CORE_LISTS_H
#define NEUTRAL_CORE_LISTS_H

#include "answers.h"
#include "layers.h"
#include "names.h"
#include "through.h"
#include "users.h"

/**
 * What decides: names.txt, layers.txt, users.txt, answers.txt and through.txt of one folder.
 * @implNote Never copied, since what is read later points into what was read before.
 */
typedef struct {
    layer_map layers;
    name_list names;
    user_map users;
    answer_list answers;
    through_list through;
} decision_lists;

int lists_read(const char *folder, decision_lists *into);
void lists_release(decision_lists *released);

/** The core repo a checkout is, by its first commit; NULL, saying why, for no whole checkout of one. */
const layered_repo *lists_self(const decision_lists *lists, const char *repository);

#endif
