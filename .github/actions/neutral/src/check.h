#ifndef NEUTRAL_CHECK_H
#define NEUTRAL_CHECK_H

#include "lists.h"
#include "users.h"

/**
 * Judges what the checkout, its uncommitted files included, holds beyond the repo's own `origin/main`: beyond the
 * point it was cut from there, or with `is_strict` beyond main as it is now, or before the commit that is main, with
 * which nothing but that commit is compared then.
 *
 * @return 0 for nothing new, 1 with every finding printed, 2 when nothing could be judged.
 */
int check_run(const char *repository, const decision_lists *lists, int is_strict, user_list *users);

/** Whether the checkout offers anything new, so that somebody has to know who uses it; -1 when nothing could be judged. */
int check_offers_anew(const char *repository, const decision_lists *lists, int is_strict);

#endif
