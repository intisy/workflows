#include <stdio.h>
#include <string.h>

#include "check.h"
#include "lists.h"
#include "totals.h"

static const char USAGE[] = "usage: neutral-core check <checkout> <folder of the lists> [--main]\n"
                            "       neutral-core totals <checkout> <folder of the lists> <file of the earlier totals>\n"
                            "       neutral-core core-repos|known-repos|users <folder of the lists>\n";

static void print_repos(const layer_map *layers, int are_all) {
    for (size_t at = 0; at < layers->repo_count; at++) {
        if (are_all || layers->repos[at].is_core) {
            puts(layers->repos[at].place);
        }
    }
    for (size_t at = 0; are_all && at < layers->outside.count; at++) {
        puts(layers->outside.items[at]);
    }
}

/** Prints a name as every language spells it alike: without its underscores. */
static void print_plain(const char *name, size_t length) {
    putchar(' ');
    for (size_t at = 0; at < length; at++) {
        if (name[at] != '_') {
            putchar(name[at]);
        }
    }
}

/** Where the name of a part begins; NULL for any other offer. An id has neither an underscore nor a capital. */
static const char *part_of(const char *offered) {
    const char *joint = strpbrk(offered, "/");
    if (joint == NULL) {
        joint = strrchr(offered, '.');
        size_t length = joint == NULL ? 0 : (size_t)(joint - offered);
        joint = strcspn(offered, "_ABCDEFGHIJKLMNOPQRSTUVWXYZ") < length ? joint : NULL;
    }
    return joint == NULL ? NULL : joint + 1;
}

/**
 * One line for each user named, `<repo> <ref> <file> <name>`, for the job that looks whether the name is there. For a
 * part of a table, struct, enum or contract the name of that one follows, which has to be there too.
 */
static void print_users(const answer_list *answers) {
    for (size_t at = 0; at < answers->used_count; at++) {
        const char *offered = answers->used[at].offered;
        const char *part = part_of(offered);
        for (size_t user = 0; user < 2; user++) {
            const user_place *place = &answers->used[at].users[user];
            printf("%s %s %s", place->repo, place->ref, place->path);
            print_plain(part == NULL ? offered : part, strlen(part == NULL ? offered : part));
            if (part != NULL) {
                print_plain(offered, (size_t)(part - offered) - 1);
            }
            putchar('\n');
        }
    }
}

static int is_list(const char *asked) {
    return strcmp(asked, "core-repos") == 0 || strcmp(asked, "known-repos") == 0 || strcmp(asked, "users") == 0;
}

static int print_list(const char *asked, const char *folder) {
    decision_lists lists = {0};
    int is_read = lists_read(folder, &lists);
    if (is_read && strcmp(asked, "users") == 0) {
        print_users(&lists.answers);
    } else if (is_read) {
        print_repos(&lists.layers, strcmp(asked, "known-repos") == 0);
    }
    lists_release(&lists);
    return is_read ? 0 : 2;
}

int main(int argument_count, char **arguments) {
    if (argument_count == 3 && is_list(arguments[1])) {
        return print_list(arguments[1], arguments[2]);
    }
    int is_strict = argument_count == 5 && strcmp(arguments[4], "--main") == 0;
    int is_check = argument_count >= 4 && strcmp(arguments[1], "check") == 0 && (argument_count == 4 || is_strict);
    int is_count = argument_count == 5 && strcmp(arguments[1], "totals") == 0;
    if (!is_check && !is_count) {
        fputs(USAGE, stderr);
        return 2;
    }
    decision_lists lists = {0};
    int code = 2;
    if (lists_read(arguments[3], &lists)) {
        code = is_check ? check_run(arguments[2], &lists, is_strict) : totals_run(arguments[2], &lists, arguments[4]);
    }
    lists_release(&lists);
    return code;
}
