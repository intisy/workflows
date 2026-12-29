#include "daily.h"

#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "passing.h"
#include "say.h"
#include "surface.h"

static const char *const BRANCHES[] = {"development", "main"};

#define BRANCH_COUNT (sizeof BRANCHES / sizeof BRANCHES[0])

static int judge_branch(user_list *users, const char *place, const char *folder, const char *branch) {
    char *checkout = text_formatted("checkout -q --detach \"refs/remotes/origin/%s\"", branch);
    int is_there = git_code(folder, checkout) == 0;
    free(checkout);
    tell("%s, %s:", place, branch);
    int is_passed = is_there && check_run(folder, users->lists, 1, users) == 0;
    if (!is_passed) {
        say("%s of %s %s", branch, place, is_there ? "is refused" : "is not there, so nobody can judge it");
    }
    return is_passed;
}

static int judge_core(user_list *users, const char *place, size_t number) {
    char *work = text_joined(users->work, "/", "core");
    foreign_repo repo = foreign_named(users->server, place, work, number);
    repo.folder[strlen(work)] = '-';
    int is_cloned = is_repo_name(place) && foreign_clone(&repo);
    int is_passed = is_cloned;
    if (!is_cloned) {
        say("%s cannot be cloned, so nobody judged it", place);
    }
    for (size_t at = 0; at < BRANCH_COUNT && is_cloned; at++) {
        is_passed &= judge_branch(users, place, repo.folder, BRANCHES[at]);
    }
    foreign_release(&repo);
    free(work);
    return is_passed;
}

int daily_cores(user_list *users, char *const *places, size_t count) {
    int is_passed = 1;
    for (size_t at = 0; at < count; at++) {
        is_passed &= judge_core(users, places[at], at);
    }
    return is_passed ? 0 : 1;
}

/** Everything the core repos of layers.txt offer on their two long-lived branches, and the headers they have. */
typedef struct {
    offer_set offers;
    text_list headers;
} core_offers;

static int take_branch(const user_list *users, const layered_repo *core, const char *folder, const char *branch, core_offers *into) {
    text_list files = {0};
    char *reference = text_joined("refs/heads", "/", branch);
    char *listing = text_formatted("ls-tree -r -z --name-only --full-tree %s", reference);
    int is_taken = git_items(folder, listing, &files) && surface_offers_at(folder, reference, users->lists, core, &into->offers);
    for (size_t at = 0; at < files.count; at++) {
        const char *path = files.items[at];
        if (ends_with(path, ".h") && !surface_is_made_up(path) && !surface_is_public(users->lists, core, path)) {
            list_append(&into->headers, path, strlen(path));
        }
    }
    list_release(&files);
    free(listing);
    free(reference);
    return is_taken;
}

static int take_core(const user_list *users, const layered_repo *core, const foreign_repo *repo, core_offers *into) {
    int is_taken = repo->is_fetched;
    for (size_t at = 0; at < BRANCH_COUNT && is_taken; at++) {
        is_taken = take_branch(users, core, repo->folder, BRANCHES[at], into);
    }
    if (!is_taken) {
        say("%s does not tell what its development and its main offer, so nobody can tell which line names a part that is gone. Fix: "
            "run this job again; when it stays so, mend its line in layers.txt",
            core->place);
    }
    return is_taken;
}

static int read_core_offers(const user_list *users, core_offers *into) {
    const layer_map *layers = &users->lists->layers;
    char *work = text_joined(users->work, "/", "offers");
    foreign_repo *repos = memory_grown(NULL, layers->repo_count + 1, sizeof *repos);
    const layered_repo **cores = memory_grown(NULL, layers->repo_count + 1, sizeof *cores);
    size_t count = 0;
    int is_read = 1;
    for (size_t at = 0; at < layers->repo_count; at++) {
        if (layers->repos[at].is_core) {
            cores[count] = &layers->repos[at];
            repos[count] = foreign_named(users->server, layers->repos[at].place, work, count);
            repos[count++].folder[strlen(work)] = '-';
        }
    }
    foreign_fetch(repos, count, 1);
    for (size_t at = 0; at < count; at++) {
        is_read &= take_core(users, cores[at], &repos[at], into);
        foreign_release(&repos[at]);
    }
    free(cores);
    free(repos);
    free(work);
    return is_read;
}

/** What the part is to the core repos; 0 for one none of them offers. */
static unsigned kinds_offered(const core_offers *cores, const char *key) {
    return passing_kinds(&cores->offers, key) | (list_holds(&cores->headers, key) ? PART_HEADER : 0);
}

static int refuse_line(const using_repo *user, const used_part *part, const char *why, const char *fix) {
    say("%s, line %zu of its " USES_FILE ", %s: %s. Fix: %s", user->place, part->line, part->part, why, fix);
    return 0;
}

static int judge_landed_line(const using_repo *user, const used_part *part, const asked_use *asked) {
    if (asked->kinds == 0) {
        return refuse_line(user, part, "no core repo offers that on its development or its main",
                           "take the line out, or tell `at <branch>` while the part has not landed");
    }
    char *why = users_why_not(user, part, user->tip, asked);
    int is_so = why == NULL || refuse_line(user, part, why, "name the file that uses it now, or take the line out");
    free(why);
    return is_so;
}

static int judge_waiting_line(using_repo *user, const used_part *part, const asked_use *asked) {
    static const char TAKE_OUT[] = "take `at <branch>` out of the line";
    char *reference = foreign_branch(&user->repo, part->branch);
    if (reference == NULL) {
        return refuse_line(user, part, "its branch is gone or cannot be fetched", TAKE_OUT);
    }
    static const asked_use UNKNOWN = {PART_ANY, NULL, NULL};
    const asked_use *looked_for = asked->kinds == 0 ? &UNKNOWN : asked;
    char *why = users_why_not(user, part, reference, looked_for);
    char *why_not_before = users_why_not(user, part, user->tip, looked_for);
    landing landed = foreign_landing(&user->repo, part->branch);
    int is_so = why != NULL                ? refuse_line(user, part, why, "name the file that uses it now, or take the line out")
                : landed == LANDED         ? refuse_line(user, part, "its branch has landed", TAKE_OUT)
                : landed == NOBODY_KNOWS   ? refuse_line(user, part, "nobody can tell whether its branch has landed", "run this job again")
                : why_not_before == NULL   ? refuse_line(user, part, "its file uses that without the branch already", TAKE_OUT)
                                           : 1;
    free(why_not_before);
    free(why);
    free(reference);
    return is_so;
}

static int judge_user(using_repo *user, const core_offers *cores) {
    int is_so = user->state != USER_UNREADABLE;
    if (!is_so) {
        say("%s: %s. Fix: mend it, since until then none of its lines counts", user->place, user->why);
    }
    if (user->state == USER_READ && user->uses.serves_nothing && !user->is_core) {
        say("%s: " USES_FILE " says it serves nothing, which only a core repo may. Fix: say whom it serves", user->place);
        is_so = 0;
    }
    for (size_t at = 0; at < user->uses.count && user->state == USER_READ; at++) {
        const used_part *part = &user->uses.parts[at];
        text_list contracts = passing_contracts(&cores->offers, part->part);
        asked_use asked = {kinds_offered(cores, part->part), &contracts, NULL};
        is_so &= part->branch[0] == '\0' ? judge_landed_line(user, part, &asked) : judge_waiting_line(user, part, &asked);
        list_release(&contracts);
    }
    return is_so;
}

int daily_users(user_list *users) {
    core_offers cores = {0};
    int is_known = users_ask(users) && read_core_offers(users, &cores);
    int is_so = 1;
    size_t lines = 0;
    for (size_t at = 0; at < users->count && is_known; at++) {
        is_so &= judge_user(&users->repos[at], &cores);
        lines += users->repos[at].uses.count;
    }
    if (is_known) {
        tell("%zu repos looked at, %zu lines of " USES_FILE ": %s", users->count, lines, is_so ? "each holds" : "not each holds");
    }
    offers_release(&cores.offers);
    list_release(&cores.headers);
    return !is_known ? 2 : is_so ? 0 : 1;
}
