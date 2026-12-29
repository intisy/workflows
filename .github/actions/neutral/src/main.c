#include <stdio.h>
#include <string.h>

#include "check.h"
#include "daily.h"
#include "source.h"

static const char USAGE[] =
    "usage: neutral names <value of NEUTRAL_NAMES> <judged repo> <repo of the change> <server> <new folder for the lists>\n"
    "       neutral organizations <lists> [<checkout> [--main]]\n"
    "       neutral check <checkout> <lists> <listing> <server> <new folder for the users> [--main]\n"
    "       neutral cores <lists> <listing> <server> <new folder for the users> <core repo>...\n"
    "       neutral users <lists> <listing> <server> <new folder for the users>\n";

typedef struct {
    const char *name;
    /** How many words it takes behind its name, `--main` not counted. */
    int fewest;
    int most;
    int (*run)(char **words, int count, int is_strict);
} command;

static int run_names(char **words, int count, int is_strict) {
    (void)count;
    (void)is_strict;
    return source_fetch(words[0], words[1], words[2], words[3], words[4]);
}

/** Prints the organizations to look in for users, none when a checkout is given that offers nothing new. */
static int run_organizations(char **words, int count, int is_strict) {
    decision_lists lists = {0};
    int is_anew = !lists_read(words[0], &lists) ? -1 : count == 1 ? 1 : check_offers_anew(words[1], &lists, is_strict);
    for (size_t at = 0; at < lists.layers.looked.count && is_anew == 1; at++) {
        puts(lists.layers.looked.items[at]);
    }
    lists_release(&lists);
    return is_anew < 0 ? 2 : 0;
}

/** Reads the lists and lends what asks the users of a part, by the words `<listing> <server> <folder>`. */
static int with_users(const char *folder, char **words, int (*run)(user_list *users, char **words, int count, int is_strict), char **more,
                      int count, int is_strict) {
    decision_lists lists = {0};
    user_list users = {.lists = &lists, .listing = words[0], .server = words[1], .work = words[2]};
    int code = lists_read(folder, &lists) ? run(&users, more, count, is_strict) : 2;
    users_release(&users);
    lists_release(&lists);
    return code;
}

static int judge_checkout(user_list *users, char **words, int count, int is_strict) {
    (void)count;
    return check_run(words[0], users->lists, is_strict, users);
}

static int judge_cores(user_list *users, char **words, int count, int is_strict) {
    (void)is_strict;
    return daily_cores(users, words, (size_t)count);
}

static int judge_users(user_list *users, char **words, int count, int is_strict) {
    (void)words;
    (void)count;
    (void)is_strict;
    return daily_users(users);
}

static int run_check(char **words, int count, int is_strict) {
    return with_users(words[1], words + 2, judge_checkout, words, count, is_strict);
}

static int run_cores(char **words, int count, int is_strict) {
    return with_users(words[0], words + 1, judge_cores, words + 4, count - 4, is_strict);
}

static int run_users(char **words, int count, int is_strict) {
    return with_users(words[0], words + 1, judge_users, words, count, is_strict);
}

int main(int argument_count, char **arguments) {
    static const command COMMANDS[] = {{"names", 5, 5, run_names},
                                       {"organizations", 1, 2, run_organizations},
                                       {"check", 5, 5, run_check},
                                       {"cores", 5, 100, run_cores},
                                       {"users", 4, 4, run_users}};
    int is_strict = argument_count > 1 && strcmp(arguments[argument_count - 1], "--main") == 0;
    int count = argument_count - 2 - is_strict;
    git_never_ask();
    for (size_t at = 0; at < sizeof COMMANDS / sizeof COMMANDS[0] && argument_count > 1; at++) {
        const command *asked = &COMMANDS[at];
        if (strcmp(asked->name, arguments[1]) == 0 && count >= asked->fewest && count <= asked->most) {
            return asked->run(arguments + 2, count, is_strict);
        }
    }
    fputs(USAGE, stderr);
    return 2;
}
