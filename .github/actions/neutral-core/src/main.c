#include <stdio.h>
#include <string.h>

#include "check.h"
#include "lists.h"
#include "outlived.h"
#include "totals.h"

static const char USAGE[] = "usage: neutral-core check <checkout> <folder of the lists> [--main]\n"
                            "       neutral-core totals <checkout> <folder of the lists> <file of the earlier totals>\n"
                            "       neutral-core outlived <checkout> <folder of the lists>\n"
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

/**
 * One line for each user named, `<repo> <ref> <file> <part> <whole> <contract> <list>`, for the job that looks
 * whether the file names the part, which is `-` for an offer that is none, and with it the whole or its contract.
 */
static void print_users(const answer_list *answers) {
    for (size_t at = 0; at < answers->used_count; at++) {
        const used_answer *answer = &answers->used[at];
        const char *joint = strrchr(answer->offered, '.');
        const char *told = answer->contract[0] != '\0' && joint != NULL ? joint + 1 : NULL;
        const char *part = told == NULL ? answers_part_of(answer->offered) : told;
        size_t whole = part == NULL ? strlen(answer->offered) : (size_t)(part - answer->offered) - 1;
        for (size_t user = 0; user < 2; user++) {
            const user_place *place = &answer->users[user];
            printf("%s %s %s", place->repo, place->ref, place->path);
            print_plain(part == NULL ? "-" : part, part == NULL ? 1 : strlen(part));
            print_plain(answer->offered, whole);
            printf(" %s answers.txt\n", answer->contract[0] == '\0' ? "-" : answer->contract);
        }
    }
}

static void print_two_who_name(const user_place users[2], const char *named) {
    for (size_t user = 0; user < 2; user++) {
        printf("%s %s %s -", users[user].repo, users[user].ref, users[user].path);
        print_plain(named, strlen(named));
        puts(" - through.txt");
    }
}

/** The path a header is included by: the folder `include/` is on the search path, so no user names it. */
static const char *included_as(const char *header) {
    static const char root[] = "include/";
    return strncmp(header, root, sizeof root - 1) == 0 ? header + sizeof root - 1 : header;
}

/** The same for the users of a header, who name its path, and for those of a function a core repo's file gives. */
static void print_users_through(const through_list *through) {
    for (size_t at = 0; at < through->given_count; at++) {
        print_two_who_name(through->given[at].users, included_as(through->given[at].header));
    }
    for (size_t at = 0; at < through->count; at++) {
        print_two_who_name(through->answers[at].users, through->answers[at].function);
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
        print_users_through(&lists.through);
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
    int is_outlived = argument_count == 4 && strcmp(arguments[1], "outlived") == 0;
    if (!is_check && !is_count && !is_outlived) {
        fputs(USAGE, stderr);
        return 2;
    }
    decision_lists lists = {0};
    int code = 2;
    if (lists_read(arguments[3], &lists)) {
        code = is_outlived ? outlived_run(arguments[2], &lists)
               : is_check  ? check_run(arguments[2], &lists, is_strict)
                           : totals_run(arguments[2], &lists, arguments[4]);
    }
    lists_release(&lists);
    return code;
}
