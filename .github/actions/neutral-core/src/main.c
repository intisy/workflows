#include <ctype.h>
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

/** The name as another language spells it: `next_page` as `nextPage`. */
static void print_camel_case(const char *name) {
    while (*name != '\0') {
        int is_joint = *name == '_' && name[1] != '\0';
        name += is_joint;
        putchar(is_joint ? toupper((unsigned char)*name) : *name);
        name++;
    }
}

/** What stands in a table or a struct, whose names have an underscore, is named alone by its users. */
static const char *name_in_use(const char *offered) {
    const char *dot = strrchr(offered, '.');
    const char *joint = strchr(offered, '_');
    return dot != NULL && joint != NULL && joint < dot ? dot + 1 : offered;
}

/**
 * One line for each user named, `<repo> <ref> <file> <name> <name in camel case>`, for the job that looks whether one
 * of the two stands there.
 */
static void print_users(const answer_list *answers) {
    for (size_t at = 0; at < answers->used_count; at++) {
        const char *name = name_in_use(answers->used[at].offered);
        for (size_t user = 0; user < 2; user++) {
            const user_place *place = &answers->used[at].users[user];
            printf("%s %s %s %s ", place->repo, place->ref, place->path, name);
            print_camel_case(name);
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
