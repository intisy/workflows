#include <stdio.h>
#include <string.h>

#include "record.h"
#include "release.h"

static int usage(void) {
    fprintf(stderr, "usage: released-numbers check <checkout>\n"
                    "       released-numbers before <last release> <checkout>...\n"
                    "       released-numbers after <release> <what before printed>\n"
                    "Each judges the last commit of the checkouts by their " RECORD_FILE " and prints\n"
                    "`<id> <number> kept` or `raised` for every program. A release is told as a file with a line\n"
                    "`<id> <number>` for each program. `before` also refuses when the records do not say what the\n"
                    "last release holds, and `after` writes the release that was made from\n"
                    "those very commits into them.\n");
    return 2;
}

int main(int argument_count, char **arguments) {
    const char *command = argument_count > 1 ? arguments[1] : "";
    int is_accepted;
    if (strcmp(command, "check") == 0 && argument_count == 3) {
        is_accepted = release_checked(arguments[2]);
    } else if (strcmp(command, "before") == 0 && argument_count > 3) {
        is_accepted = release_begun(arguments[2], arguments + 3, (size_t)argument_count - 3);
    } else if (strcmp(command, "after") == 0 && argument_count == 4) {
        is_accepted = release_recorded(arguments[2], arguments[3]);
    } else {
        return usage();
    }
    return is_accepted ? 0 : 1;
}
