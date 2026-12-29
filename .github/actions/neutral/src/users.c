#include "users.h"

#include <stdlib.h>
#include <string.h>

#include "code.h"
#include "say.h"

#define LONGEST_USES ((size_t)64 * 1024)
#define LONGEST_SOURCE ((size_t)2 * 1024 * 1024)
#define MOST_REPOS 5000

static int owner_is(const char *place, const char *owner) {
    size_t length = strcspn(place, "/");
    char *held = text_copy(place, length);
    int is_same = is_same_name(held, owner);
    free(held);
    return is_same;
}

static int is_yes_or_no(const char *word) {
    return strcmp(word, "true") == 0 || strcmp(word, "false") == 0;
}

static void add_repo(user_list *users, const char *place) {
    users->repos = memory_grown(users->repos, users->count + 1, sizeof *users->repos);
    users->repos[users->count] = (using_repo){.place = text_copy(place, strlen(place)),
                                              .is_core = layers_core(&users->lists->layers, place) != NULL,
                                              .repo = foreign_named(users->server, place, users->work, users->count)};
    users->count++;
}

/** Takes a line of the listing, and notes in `is_seen` which organization it is of; 0 for a line that is none. */
static int take_listed(user_list *users, const text_list *line, char *is_seen, text_list *listed) {
    const text_list *looked = &users->lists->layers.looked;
    if (line->count != 3 || !is_repo_name(line->items[0]) || !is_yes_or_no(line->items[1]) || !is_yes_or_no(line->items[2])) {
        return 0;
    }
    for (size_t at = 0; at < looked->count; at++) {
        if (owner_is(line->items[0], looked->items[at])) {
            is_seen[at] = 1;
            list_append(listed, line->items[0], strlen(line->items[0]));
            if (strcmp(line->items[1], "false") == 0 && strcmp(line->items[2], "false") == 0) {
                add_repo(users, line->items[0]);
            }
            return users->count <= MOST_REPOS;
        }
    }
    return 0;
}

static int is_listed(const text_list *listed, const char *place) {
    for (size_t at = 0; at < listed->count; at++) {
        if (is_same_name(listed->items[at], place)) {
            return 1;
        }
    }
    return 0;
}

static int is_looked_in(const text_list *looked, const char *place) {
    for (size_t at = 0; at < looked->count; at++) {
        if (owner_is(place, looked->items[at])) {
            return 1;
        }
    }
    return 0;
}

/** Whether each core repo still has the name layers.txt gives it, since under another it would pass for a user of itself. */
static int are_cores_listed(const layer_map *layers, const text_list *listed) {
    int is_each = 1;
    for (size_t at = 0; at < layers->repo_count; at++) {
        const layered_repo *repo = &layers->repos[at];
        if (repo->is_core && is_looked_in(&layers->looked, repo->place) && !is_listed(listed, repo->place)) {
            say("GitHub lists no %s, which layers.txt calls a core repo. Fix: give its line the name it has now", repo->place);
            is_each = 0;
        }
    }
    return is_each;
}

static int read_listing(user_list *users) {
    const text_list *looked = &users->lists->layers.looked;
    text held = {0};
    int is_sound = file_read(users->listing, &held) == FILE_READ;
    text_list lines = text_lines(held.bytes);
    text_list listed = {0};
    char *is_seen = memory_grown(NULL, looked->count + 1, 1);
    memset(is_seen, 0, looked->count + 1);
    for (size_t at = 0; at < lines.count && is_sound; at++) {
        text_list line = line_words(lines.items[at]);
        is_sound = line.count == 0 || take_listed(users, &line, is_seen, &listed);
        list_release(&line);
    }
    for (size_t at = 0; at < looked->count && is_sound; at++) {
        if (!is_seen[at]) {
            say("GitHub lists no public repo of %s, where layers.txt says to look", looked->items[at]);
            is_sound = 0;
        }
    }
    is_sound = is_sound && are_cores_listed(&users->lists->layers, &listed);
    if (!is_sound) {
        say("nobody can tell which repos may use a part, so nothing new passes. Fix: run this job again; when it stays so, mend "
            "layers.txt");
    }
    free(is_seen);
    list_release(&listed);
    list_release(&lines);
    text_release(&held);
    return is_sound;
}

static int is_listed_at(const foreign_repo *repo, const char *reference) {
    char *arguments = text_formatted("ls-tree --name-only \"%s\" -- " USES_FILE, reference);
    char *found = git_line(repo->folder, arguments);
    int is_there = found != NULL;
    free(found);
    free(arguments);
    return is_there;
}

static char *read_uses(using_repo *user, const name_list *names) {
    text held = {0};
    foreign_outcome outcome = git_foreign_file(user->repo.folder, user->tip, USES_FILE, LONGEST_USES, &held);
    char *why = outcome == FOREIGN_READ       ? uses_read(held.bytes, held.length, names, &user->uses)
                : outcome == FOREIGN_TOO_LONG ? text_formatted("it is longer than %zu bytes", LONGEST_USES)
                                              : text_formatted("git does not tell what it holds");
    text_release(&held);
    return why;
}

static void ask_repo(using_repo *user, const name_list *names) {
    user->tip = user->repo.is_fetched ? foreign_tip(&user->repo) : NULL;
    if (!user->repo.is_fetched) {
        user->state = USER_UNREADABLE;
        user->why = text_formatted("the repo cannot be fetched");
    } else if (user->tip != NULL && is_listed_at(&user->repo, user->tip)) {
        char *why = read_uses(user, names);
        user->state = why == NULL ? USER_READ : USER_UNREADABLE;
        user->why = why == NULL ? NULL : text_formatted(USES_FILE ": %s", why);
        free(why);
    }
}

static void fetch_all(user_list *users) {
    foreign_repo *repos = memory_grown(NULL, users->count + 1, sizeof *repos);
    for (size_t at = 0; at < users->count; at++) {
        repos[at] = users->repos[at].repo;
    }
    foreign_fetch(repos, users->count, 0);
    for (size_t at = 0; at < users->count; at++) {
        users->repos[at].repo = repos[at];
    }
    free(repos);
}

int users_ask(user_list *users) {
    if (users->is_asked) {
        return users->is_known;
    }
    users->is_asked = 1;
    users->is_known = read_listing(users);
    if (users->is_known) {
        fetch_all(users);
        for (size_t at = 0; at < users->count; at++) {
            ask_repo(&users->repos[at], &users->lists->names);
        }
    }
    return users->is_known;
}

void users_release(user_list *released) {
    for (size_t at = 0; at < released->count; at++) {
        free(released->repos[at].place);
        free(released->repos[at].why);
        foreign_release(&released->repos[at].repo);
        uses_release(&released->repos[at].uses);
    }
    free(released->repos);
    released->repos = NULL;
    released->count = 0;
}

const char *part_within(const char *key) {
    const char *joint = strchr(key, '/');
    joint = joint == NULL ? strrchr(key, '.') : joint;
    return joint == NULL ? NULL : joint + 1;
}

/** The files a line names, as they stand at one ref. */
typedef struct {
    text held[2];
    size_t count;
} source_files;

static void sources_release(source_files *released) {
    for (size_t at = 0; at < released->count; at++) {
        text_release(&released->held[at]);
    }
    released->count = 0;
}

/** Whether what stands behind a comment's sign in it is none of its code, by the comments of C, or there is no comment at all. */
static int has_known_comments(const char *path) {
    static const char *const ENDINGS[] = {".c",    ".h",   ".cc",  ".hh",   ".cpp",  ".hpp",   ".cxx", ".hxx", ".m",  ".mm",
                                          ".java", ".kt",  ".kts", ".ts",   ".tsx",  ".mts",   ".cts", ".js",  ".jsx", ".mjs",
                                          ".cjs",  ".rs",  ".go",  ".zig",  ".cs",   ".swift", ".gradle", ".groovy", ".scala",
                                          ".dart", ".json"};
    for (size_t at = 0; at < sizeof ENDINGS / sizeof ENDINGS[0]; at++) {
        if (ends_with(path, ENDINGS[at])) {
            return 1;
        }
    }
    return 0;
}

static char *read_sources(const using_repo *user, const used_part *part, const char *reference, source_files *into) {
    for (size_t at = 0; at < part->files.count; at++) {
        const char *path = part->files.items[at];
        if (!has_known_comments(path)) {
            return text_formatted("%s is in no language whose comments can be told from its code here", path);
        }
        foreign_outcome outcome =
            git_foreign_file(user->repo.folder, reference, path, LONGEST_SOURCE, &into->held[into->count]);
        into->count++;
        if (outcome != FOREIGN_READ) {
            return text_formatted("%s %s", path,
                                  outcome == FOREIGN_MISSING    ? "is not there"
                                  : outcome == FOREIGN_TOO_LONG ? "is too long to be read"
                                                                : "cannot be read");
        }
    }
    return NULL;
}

static int is_in_any(const source_files *files, int (*is_in)(const char *, const char *), const char *wanted) {
    for (size_t at = 0; at < files->count; at++) {
        if (is_in(files->held[at].bytes, wanted)) {
            return 1;
        }
    }
    return 0;
}

/** Whether the files name the whole a part stands in, which is a name or the id of a contract. */
static int is_whole_named(const source_files *files, const char *whole) {
    return is_in_any(files, code_names, whole) || (strchr(whole, '.') != NULL && is_in_any(files, code_holds_text, whole));
}

/** Whether the contract a line tells is one the part stands in, as far as anybody can know. */
static int is_contract_of(const used_part *part, const asked_use *asked) {
    return asked->contracts == NULL || list_holds(asked->contracts, part->contract);
}

static int is_used_by_name(const source_files *files, const used_part *part, const asked_use *asked) {
    const char *within = part_within(part->part);
    int is_contract_named = (asked->kinds & PART_SHAPE) != 0 && part->contract[0] != '\0' && is_contract_of(part, asked) &&
                            is_in_any(files, code_holds_text, part->contract);
    if (within == NULL) {
        return is_contract_named || is_in_any(files, code_names, part->part);
    }
    char *whole = text_copy(part->part, (size_t)(within - part->part) - 1);
    int is_used = is_in_any(files, code_names, within) && (is_contract_named || is_whole_named(files, whole));
    free(whole);
    return is_used;
}

static int is_any_named(const source_files *files, const text_list *names) {
    for (size_t at = 0; at < names->count; at++) {
        if (is_in_any(files, code_names, names->items[at])) {
            return 1;
        }
    }
    return 0;
}

static int is_used_in(const source_files *files, const used_part *part, const asked_use *asked) {
    return ((asked->kinds & PART_HEADER) != 0 && is_in_any(files, code_includes, part->part) &&
            (asked->functions == NULL || is_any_named(files, asked->functions))) ||
           ((asked->kinds & PART_CONTRACT) != 0 && is_in_any(files, code_holds_text, part->part)) ||
           ((asked->kinds & (PART_NAME | PART_SHAPE)) != 0 && is_used_by_name(files, part, asked));
}

/** What the files do not show, which the caller frees. */
static char *way_of_use(const used_part *part, const asked_use *asked) {
    if (asked->kinds == PART_HEADER) {
        return asked->functions == NULL ? text_formatted("does not include it")
                                        : text_formatted("does not both include it and name %s in code",
                                                         asked->functions->count == 1 ? asked->functions->items[0]
                                                                                      : "a function it declares");
    }
    if (part->contract[0] != '\0' && !is_contract_of(part, asked)) {
        return text_formatted("does not name it in code, and no text says that %s offers it", part->contract);
    }
    return text_formatted(asked->kinds == PART_CONTRACT ? "does not hold its id as a string" : "does not name it in code");
}

char *users_why_not(const using_repo *user, const used_part *part, const char *reference, const asked_use *asked) {
    source_files files = {0};
    char *why = read_sources(user, part, reference, &files);
    if (why == NULL && !is_used_in(&files, part, asked)) {
        char *paths = words_joined(&part->files, 0, part->files.count, "+");
        char *missing = way_of_use(part, asked);
        why = text_formatted("%s %s", paths, missing);
        free(missing);
        free(paths);
    }
    sources_release(&files);
    return why;
}

/** The same for the ref the line tells, its branch or the one its uses.txt stands on. */
static char *why_not_a_user(using_repo *user, const used_part *part, const asked_use *asked) {
    if (part->branch[0] == '\0') {
        return users_why_not(user, part, user->tip, asked);
    }
    char *reference = foreign_branch(&user->repo, part->branch);
    char *why = reference == NULL ? text_formatted("its branch %s is gone or cannot be fetched", part->branch)
                                  : users_why_not(user, part, reference, asked);
    free(reference);
    return why;
}

static void append_meaning(const name_list *names, size_t place, text_list *into) {
    const char *shown = names->items[names->items[place].meaning].shown;
    list_append(into, shown, strlen(shown));
}

/** What the repo serves: what it says, and the names in its own name and in the paths of the files. */
static text_list things_served(const name_list *names, const using_repo *user, const used_part *part) {
    text_list served = {0};
    hit_list held = {0};
    char *paths = words_joined(&part->files, 0, part->files.count, " ");
    char *whole = text_joined(user->place, " ", paths);
    for (size_t at = 0; at < user->uses.served_count; at++) {
        append_meaning(names, user->uses.served[at], &served);
    }
    names_find(names, VENDORS_ALONE, "", whole, strlen(whole), &held);
    for (size_t at = 0; at < held.count; at++) {
        append_meaning(names, held.items[at].name, &served);
    }
    hits_release(&held);
    free(whole);
    free(paths);
    return served;
}

static int are_different(const text_list *one, const text_list *other) {
    int is_any_shared = 0;
    for (size_t at = 0; at < one->count && !is_any_shared; at++) {
        is_any_shared = list_holds(other, one->items[at]);
    }
    return !is_any_shared;
}

/** The users found so far, each with what it serves. */
typedef struct {
    const using_repo **repos;
    text_list *served;
    size_t count;
} found_users;

/** @implNote What a file's path of a core repo tells is no vendor it serves, so two that say they serve nothing stay alike. */
static int serve_both_nothing(const using_repo *one, const using_repo *other) {
    return one->uses.serves_nothing && other->uses.serves_nothing;
}

/** Takes the user, and tells whether it and one before it are two different ones. */
static void take_user(found_users *found, const using_repo *user, text_list served, two_users *into) {
    for (size_t at = 0; at < found->count && into->found < 2; at++) {
        if (!serve_both_nothing(found->repos[at], user) && are_different(&found->served[at], &served)) {
            *into = (two_users){2, {found->repos[at], user}, into->short_of};
        }
    }
    if (into->found == 0) {
        into->found = 1;
        into->repos[0] = user;
    }
    found->repos = memory_grown(found->repos, found->count + 1, sizeof *found->repos);
    found->served = memory_grown(found->served, found->count + 1, sizeof *found->served);
    found->repos[found->count] = user;
    found->served[found->count++] = served;
}

static void fall_short(two_users *into, const using_repo *user, size_t line, const char *why) {
    char *told = text_formatted("%s, line %zu of its " USES_FILE ": %s", user->place, line, why);
    list_append(&into->short_of, told, strlen(told));
    free(told);
}

static void take_line(const user_list *users, using_repo *user, const used_part *part, const asked_use *asked, found_users *found,
                      two_users *into) {
    if (user->uses.serves_nothing && !user->is_core) {
        fall_short(into, user, part->line, "only a core repo may serve nothing and count, so it has to say whom it serves");
        return;
    }
    char *why = why_not_a_user(user, part, asked);
    if (why == NULL) {
        take_user(found, user, things_served(&users->lists->names, user, part), into);
    } else {
        fall_short(into, user, part->line, why);
    }
    free(why);
}

int users_name(const user_list *users, const char *key) {
    for (size_t at = 0; at < users->count; at++) {
        for (size_t line = 0; line < users->repos[at].uses.count; line++) {
            if (strcmp(users->repos[at].uses.parts[line].part, key) == 0) {
                return 1;
            }
        }
    }
    return 0;
}

two_users users_of(user_list *users, const char *core, const char *key, const asked_use *asked) {
    two_users two = {0};
    found_users found = {0};
    for (size_t at = 0; at < users->count && two.found < 2; at++) {
        using_repo *user = &users->repos[at];
        for (size_t line = 0; line < user->uses.count && user->state == USER_READ && !is_same_name(user->place, core); line++) {
            if (strcmp(user->uses.parts[line].part, key) == 0) {
                take_line(users, user, &user->uses.parts[line], asked, &found, &two);
            }
        }
    }
    if (two.found == 1 && found.count > 1) {
        list_append(&two.short_of, "those that use it do not serve different things", 47);
    }
    for (size_t at = 0; at < found.count; at++) {
        list_release(&found.served[at]);
    }
    free(found.served);
    free(found.repos);
    return two;
}

void two_users_release(two_users *released) {
    list_release(&released->short_of);
}

void users_say_unreadable(const user_list *users, const char *core) {
    for (size_t at = 0; at < users->count; at++) {
        const using_repo *user = &users->repos[at];
        if (user->state == USER_UNREADABLE && !is_same_name(user->place, core)) {
            say("%s may be a user that is missing, but nobody can tell: %s", user->place, user->why);
        }
    }
}
