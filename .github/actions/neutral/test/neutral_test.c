#include <stdio.h>

#include "answering_test.h"
#include "daily_test.h"
#include "failing_git.h"
#include "harness.h"
#include "judging_test.h"
#include "reading_test.h"

int main(int argument_count, char **arguments) {
    if (is_failing_git()) {
        return failing_git(argument_count, arguments);
    }
    if (argument_count != 3) {
        fputs("usage: neutral_test <the program> <an empty folder to work in>\n", stderr);
        return 2;
    }
    harness_begin(arguments[1], arguments[2]);
    failing_git_begin(arguments[0], arguments[2]);
    reading_test(arguments[2]);
    judging_test();
    daily_test();
    answering_test();
    printf("%d failures\n", failures_counted());
    return failures_counted() == 0 ? 0 : 1;
}
