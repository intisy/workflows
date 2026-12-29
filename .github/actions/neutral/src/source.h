#ifndef NEUTRAL_SOURCE_H
#define NEUTRAL_SOURCE_H

/**
 * Fetches main of the repo that holds the lists into `folder`, and prints which one that is as a notice of the run.
 *
 * @param place what the organization's variable says; empty where nobody set it, and in a run for a fork, which gets none
 * @param repository the repo that is judged
 * @param head the repo its change comes from, empty when that is the same one
 * @return 0, or 2, saying what to do, when it cannot be read
 */
int source_fetch(const char *place, const char *repository, const char *head, const char *server, const char *folder);

#endif
