#ifndef NEUTRAL_CORE_OUTLIVED_H
#define NEUTRAL_CORE_OUTLIVED_H

#include "lists.h"

/**
 * Prints each answer for the core repo that nothing needs any more: whose offer or header stands neither on its
 * `development` nor its `main` nor a branch through.txt awaits, or whose way through is true on none of them. An awaited
 * branch that no answer needs is printed too.
 *
 * @return 0 when each is needed, 1 when one is not, 2 when git cannot tell.
 */
int outlived_run(const char *repository, const decision_lists *lists);

#endif
