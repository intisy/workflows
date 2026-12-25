#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "git.h"
#include "pins.h"
#include "record.h"
#include "text.h"
#include "version.h"

#if defined(_WIN32)
#include <direct.h>
#define make_folder(path) _mkdir(path)
#define QUOTED_WHOLE "\""
#else
#include <sys/stat.h>
#define make_folder(path) mkdir(path, 0777)
#define QUOTED_WHOLE ""
#endif

#define FIRST "1111111111111111111111111111111111111111"
#define SECOND "2222222222222222222222222222222222222222"

static const char *program_path;
static const char *work_folder;
static int failures;
static int worlds;

static void expect(int holds, const char *what) {
    if (!holds) {
        fprintf(stderr, "FAILED: %s\n", what);
        failures++;
    }
}

static char *formatted(const char *format, ...) {
    char written[8192];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(written, sizeof written, format, arguments);
    va_end(arguments);
    return text_copy(written, strlen(written));
}

static int compared(const char *first, const char *second) {
    version one;
    version other;
    expect(version_read(first, &one) && version_read(second, &other), first);
    return version_compared(&one, &other);
}

static void reads_versions(void) {
    static const char *const others[] = {"", "1", "1.2", "1.2.3.4", "1.2.x", "v1.2.3", "1.2.3-rc", "1..3",
                                         "99999999999999999999999.0.0"};
    version read;
    for (size_t at = 0; at < sizeof others / sizeof others[0]; at++) {
        expect(!version_read(others[at], &read), others[at]);
    }
    expect(compared("0.10.0", "0.9.9") > 0 && compared("1.0.0", "0.99.0") > 0, "numbers are compared, not texts");
    expect(compared("1.2.3", "1.2.3") == 0 && compared("1.2.3", "1.2.4") < 0, "equal and below");
}

static void finds_a_number_by_what_stands_before_it(void) {
    number_place place;
    const char *cmake = "project(x)\n  set(HOST_VERSION 0.4.0)\nset(C_HOST_VERSION 0.2.0)\n";
    expect(number_find(cmake, "set(HOST_VERSION", &place) == NUMBER_FOUND && place.length == 5 &&
               strncmp(cmake + place.at, "0.4.0", 5) == 0,
           "a number behind a word");
    expect(number_find("{\"version\": \"1.2.3\"}", "{\"version\":", &place) == NUMBER_FOUND, "a number in quotes");
    expect(number_find("version = \"1.2.3\"\nversion = \"1.2.3\"\n", "version =", &place) == NUMBER_TWICE,
           "two such lines");
    expect(number_find("rust-version = \"1.2.3\"\n", "version =", &place) == NUMBER_MISSING, "the end of another word");
    expect(number_find("version = \"1.2.3-rc.1\"\n", "version =", &place) == NUMBER_MISSING, "more than a number");
}

static int is_read(const char *bytes) {
    released_record record = {0};
    int read = record_read(bytes, &record);
    record_release(&record);
    return read;
}

static void reads_a_record(void) {
    released_record record = {0};
    expect(record_read("# why\nprogram host 0.4.0 " FIRST " host/CMakeLists.txt set(HOST_VERSION\n"
                       "program new - - new.json \"version\":\nwithout * tests\nwithout host siblings/other\n",
                       &record) &&
               record.count == 2 && strcmp(record.programs[0].before, "set(HOST_VERSION") == 0,
           "a record");
    expect(record.programs[0].without.count == 2 && record.programs[1].without.count == 1, "what is left out");
    expect(is_released(&record.programs[0]) && !is_released(&record.programs[1]), "a program never released");
    record_release(&record);
    expect(!is_read(""), "no program");
    expect(!is_read("program host 0.4.0 " FIRST " CMakeLists.txt\n"), "nothing before the number");
    expect(!is_read("program host 0.4.0 6f6008cf CMakeLists.txt x\n"), "a short commit");
    expect(!is_read("program host 0.4.0 - CMakeLists.txt x\n"), "a number without a commit");
    expect(!is_read("program host 0.4.0 " FIRST " ../a x\n"), "a path out of the repo");
    expect(!is_read("program host 0.4.0 " FIRST " a x\nprogram host 0.4.0 " FIRST " a x\n"), "one id twice");
    expect(!is_read("program host 0.4.0 " FIRST " a x\nwithout guest tests\n"), "without for no program");
    expect(!is_read("programs host\n"), "an unknown line");
}

static void rewrites_one_program_only(void) {
    released_record record = {0};
    const char *held = "# 0.4.0\nprogram  o  0.4.0 " FIRST "  o/0.4.0 v\r\nprogram new - - n v\nwithout * tests";
    expect(record_read(held, &record), "the record to rewrite");
    char *first = record_rewritten(held, &record.programs[0], "0.5.0", SECOND);
    expect(strcmp(first, "# 0.4.0\nprogram  o  0.5.0 " SECOND "  o/0.4.0 v\r\nprogram new - - n v\nwithout * tests") ==
               0,
           "every other byte is kept");
    char *second = record_rewritten(held, &record.programs[1], "0.1.0", SECOND);
    expect(strstr(second, "program new 0.1.0 " SECOND " n v\n") != NULL, "a first release");
    free(first);
    free(second);
    record_release(&record);
}

static void reads_pins(void) {
    pin_list pins = {0};
    expect(pins_read("{\"format\": 3, \"note\": \"a \\\"dependencies\\\": [\", \"other\": {\"dependencies\": 1},\n"
                     " \"dependencies\": [{\"id\": \"git:1\", \"at\": [\"x\", {\"path\": \"no\"}],"
                     " \"commit\": \"c1\",\n"
                     " \"path\": \"siblings/a\", \"nested\": [\"b\",\n \"c\"]},"
                     " {\"path\": \"siblings/d\", \"commit\": \"c2\", \"id\": \"git:2\"}]}",
                     &pins) &&
               pins.places.count == 2,
           "two pins");
    expect(strcmp(pins_at(&pins, "siblings/a"), "git:1 at c1 with [\"b\",\"c\"]") == 0,
           "a pin with what lies below it");
    expect(pins_at(&pins, "siblings/d") != NULL && pins_at(&pins, "siblings") == NULL, "a pin by its place");
    pins_release(&pins);
    expect(pins_read("{\"format\": 3}", &pins) && pins.places.count == 0, "no dependencies");
    expect(!pins_read("{\"dependencies\": [{\"id\": \"git:1\", \"path\": \"a\"}]}", &pins), "a pin without a commit");
    expect(!pins_read("{\"dependencies\": [{\"id\": \"git:1\"", &pins) && !pins_read("not json", &pins), "no JSON");
    expect(!pins_read("{\"format\": \"3, \"dependencies\": []}", &pins), "a broken file is not one without pins");
    pins_release(&pins);
}

/* Whole repositories, judged by the program itself. */

typedef struct {
    char *folder;
    char *repository;
} world;

static void git(const world *held, const char *arguments) {
    char *command = formatted("git -C \"%s\" -c user.name=test -c user.email=test@example.invalid "
                              "-c core.hooksPath=none -c core.autocrlf=false -c commit.gpgsign=false %s",
                              held->repository, arguments);
    if (system(command) != 0) {
        fprintf(stderr, "cannot run %s\n", command);
        exit(1);
    }
    free(command);
}

static void write_to(const char *folder, const char *name, const char *bytes) {
    char *path = text_joined(folder, "/", name);
    FILE *file = fopen(path, "wb");
    if (file == NULL || fwrite(bytes, 1, strlen(bytes), file) != strlen(bytes) || fclose(file) != 0) {
        fprintf(stderr, "cannot write %s\n", path);
        exit(1);
    }
    free(path);
}

static void put(const world *held, const char *name, const char *bytes) {
    write_to(held->repository, name, bytes);
}

static void commit(const world *held) {
    git(held, "add -A");
    git(held, "commit -q --allow-empty -m change");
}

static void put_numbers(const world *held, const char *host, const char *guest) {
    char *numbers = formatted("set(HOST_VERSION %s)\nset(GUEST_VERSION %s)\n", host, guest);
    put(held, "numbers.cmake", numbers);
    free(numbers);
}

static void put_pin(const world *held, const char *commit_of_it) {
    char *pins = formatted("{\"format\": 3, \"dependencies\": [{\"id\": \"git:1\", \"commit\": \"%s\", "
                           "\"path\": \"siblings/other\"}]}",
                           commit_of_it);
    put(held, "repo.json", pins);
    free(pins);
}

static void put_record(const world *held, const char *host_number, const char *more) {
    char *head = git_line(held->repository, "rev-parse HEAD");
    char *record = formatted("program host %s %s numbers.cmake set(HOST_VERSION\n"
                             "program guest 0.2.0 %s numbers.cmake set(GUEST_VERSION\nwithout * tests\n%s",
                             host_number, head, head, more);
    put(held, "released.txt", record);
    free(record);
    free(head);
}

/** Two programs released from the first commit, which the second records. */
static world world_begun(const char *more) {
    world held;
    held.folder = formatted("%s/%d", work_folder, ++worlds);
    held.repository = text_joined(held.folder, "/", "repository");
    make_folder(held.folder);
    make_folder(held.repository);
    git(&held, "init -q -b development");
    char *tests = text_joined(held.repository, "/", "tests");
    make_folder(tests);
    free(tests);
    put(&held, "code.c", "int code;\n");
    put(&held, "tests/code_test.c", "int test;\n");
    put_numbers(&held, "0.9.0", "0.2.0");
    put_pin(&held, "c1");
    commit(&held);
    put_record(&held, "0.9.0", more);
    commit(&held);
    return held;
}

static void world_end(world *held) {
    free(held->folder);
    free(held->repository);
}

static void drop_carriage_returns(char *bytes) {
    char *kept = bytes;
    for (; *bytes != '\0'; bytes++) {
        *kept = *bytes;
        kept += *bytes != '\r';
    }
    *kept = '\0';
}

static void expect_said(const world *held, const char *arguments, int wanted_green, const char *wanted,
                        const char *what) {
    text said = {0};
    char *output = text_joined(held->folder, "/", "said.txt");
    char *line = formatted(QUOTED_WHOLE "\"%s\" %s > \"%s\" 2>&1" QUOTED_WHOLE, program_path, arguments, output);
    int is_green = system(line) == 0;
    file_read(output, &said);
    drop_carriage_returns(said.bytes);
    int is_as_wanted = is_green == wanted_green && strstr(said.bytes, wanted) != NULL;
    expect(is_as_wanted, what);
    if (!is_as_wanted) {
        fprintf(stderr, "it said:\n%s", said.bytes);
    }
    free(line);
    free(output);
    text_release(&said);
}

static void checked(const world *held, int wanted_green, const char *wanted, const char *what) {
    char *arguments = formatted("check \"%s\"", held->repository);
    expect_said(held, arguments, wanted_green, wanted, what);
    free(arguments);
}

/** Runs `before` or `after` for the checkout, and a second one when given, with a release of these lines. */
static void released(const world *held, const world *second, const char *command, const char *lines, int wanted_green,
                     const char *wanted, const char *what) {
    write_to(held->folder, "release.txt", lines);
    char *more = second == NULL ? formatted("") : formatted("\"%s\"", second->repository);
    char *arguments = formatted("%s \"%s/release.txt\" \"%s\" %s", command, held->folder, held->repository, more);
    expect_said(held, arguments, wanted_green, wanted, what);
    free(arguments);
    free(more);
}

static void accepted(const world *held, const char *wanted, const char *what) {
    checked(held, 1, wanted, what);
}

static void refused(const world *held, const char *wanted, const char *what) {
    checked(held, 0, wanted, what);
}

static void refuses_a_change_under_a_released_number(void) {
    world held = world_begun("");
    accepted(&held, "host 0.9.0 kept without tests\nguest 0.2.0 kept", "nothing changed");
    put(&held, "code.c", "int other;\n");
    commit(&held);
    refused(&held, "host changed since 0.9.0 was released and still has that number:\n    code.c\n"
                   "  Fix: raise the number behind `set(HOST_VERSION` in numbers.cmake",
            "a changed file");
    put_numbers(&held, "0.10.0", "0.2.0");
    commit(&held);
    refused(&held, "guest changed since 0.2.0", "one of two raised");
    put_numbers(&held, "0.10.0", "0.2.1");
    commit(&held);
    accepted(&held, "host 0.10.0 raised", "both raised, one past nine");
    put_numbers(&held, "0.8.0", "0.2.1");
    commit(&held);
    refused(&held, "host: its number is below the released one", "a lowered number");
    world_end(&held);
}

static void counts_what_a_program_is_built_from(void) {
    world held = world_begun("");
    put(&held, "tests/code_test.c", "int other;\n");
    commit(&held);
    accepted(&held, "host 0.9.0 kept", "a test is not in the program");
    put_numbers(&held, "0.9.1", "0.2.0");
    commit(&held);
    accepted(&held, "guest 0.2.0 kept", "the number of a neighbour in the same file");
    put(&held, "numbers.cmake", "set(HOST_VERSION 0.9.1)\nset(GUEST_VERSION 0.2.0)\nset(FAST ON)\n");
    commit(&held);
    refused(&held, "    numbers.cmake", "anything else in that file");
    world_end(&held);
}

static void sees_moves_modes_and_removals(void) {
    world held = world_begun("");
    git(&held, "mv code.c tests/code.c");
    commit(&held);
    refused(&held, "    code.c", "a file moved out of the program");
    world_end(&held);
    held = world_begun("");
    git(&held, "update-index --chmod=+x code.c");
    git(&held, "commit -q -m change");
    refused(&held, "    code.c", "a mode");
    world_end(&held);
}

static void compares_pins_and_not_what_else_stands_beside_them(void) {
    world held = world_begun("without guest siblings/other\n");
    put(&held, "repo.json", "{\"format\": 3, \"description\": \"new\", \"dependencies\": [{\"commit\": \"c1\","
                            " \"id\": \"git:1\", \"path\": \"siblings/other\"}]}");
    commit(&held);
    accepted(&held, "host 0.9.0 kept", "another description");
    put_pin(&held, "c2");
    commit(&held);
    refused(&held, "    siblings/other, pinned to something else", "another commit of a sibling");
    put_numbers(&held, "0.9.1", "0.2.0");
    commit(&held);
    accepted(&held, "guest 0.2.0 kept without tests siblings/other", "a sibling the guest is built without");
    put(&held, "repo.json", "{\"format\": 3, \"dependencies\": \"none\"}");
    put_numbers(&held, "0.9.0", "0.2.0");
    commit(&held);
    refused(&held, "what changed since its release cannot be told", "pins that cannot be read");
    world_end(&held);
}

static void refuses_a_record_that_is_not_true(void) {
    world held = world_begun("");
    put_record(&held, "0.8.0", "");
    commit(&held);
    refused(&held, "says another number than released.txt", "a number the released commit does not say");
    put_record(&held, "0.9.0", "without host nowhere\n");
    commit(&held);
    refused(&held, "built without nowhere, which is neither a path nor a pin", "a path that is not there");
    put(&held, "released.txt", "program host 0.9.0 " FIRST " numbers.cmake set(HOST_VERSION\n");
    commit(&held);
    refused(&held, "is not in this repository", "a commit that is not there");
    put(&held, "released.txt", "program host - - numbers.cmake set(LOST_VERSION\n");
    commit(&held);
    refused(&held, "numbers.cmake holds no number", "a number that is not there");
    git(&held, "rm -q released.txt");
    git(&held, "commit -q -m change");
    refused(&held, "holds no commit with a released.txt", "no record");
    world_end(&held);
}

static void tells_a_cut_history_from_a_wrong_record(void) {
    world held = world_begun("");
    char *whole = held.repository;
    held.repository = text_joined(held.folder, "/", "shallow");
    char *arguments = formatted("git clone -q --depth 1 \"file://%s%s\" \"%s\"", whole[0] == '/' ? "" : "/", whole,
                                held.repository);
    expect(system(arguments) == 0, "a clone of the last commit alone");
    refused(&held, "has no whole history", "a cut history");
    free(arguments);
    free(whole);
    world_end(&held);
}

static char *record_of(const world *held) {
    text record = {0};
    char *path = text_joined(held->repository, "/", "released.txt");
    file_read(path, &record);
    free(path);
    return record.bytes;
}

static void records_a_release(void) {
    world held = world_begun("");
    put(&held, "code.c", "int other;\n");
    commit(&held);
    released(&held, NULL, "after", "host 0.9.0\nguest 0.2.0\n", 0, "host changed since", "a refused state");
    put(&held, "code.c", "int code;\n");
    put_numbers(&held, "1.0.0", "0.2.0");
    commit(&held);
    released(&held, NULL, "after", "host 0.9.0\nguest 0.2.0\n", 0,
             "host: the release holds 0.9.0, and its checkout says 1.0.0",
             "a release with another number");
    released(&held, NULL, "after", "host 1.0.0\n", 0, "guest: the release holds none", "a release without one of them");
    released(&held, NULL, "after", "host 1.0.0\nguest 0.2.0\nstranger 0.1.0\n", 0,
             "stranger stands in the released.txt of none",
             "a release with a stranger");
    git(&held, "diff --quiet HEAD");
    char *head = git_line(held.repository, "rev-parse HEAD");
    released(&held, NULL, "after", "host 1.0.0\nguest 0.2.0\n", 1, "host 1.0.0 raised", "a release");
    char *record = record_of(&held);
    char *host = formatted("program host 1.0.0 %s ", head);
    char *guest = strstr(record, "program guest 0.2.0 ");
    expect(strstr(record, host) != NULL && guest != NULL && strstr(guest, head) == NULL,
           "the raised one gets the commit, the kept one keeps its own");
    commit(&held);
    accepted(&held, "host 1.0.0 kept", "the record is no change of a program");
    released(&held, NULL, "before", "host 1.0.0\nguest 0.2.0\n", 1, "host 1.0.0 kept", "the next release begins");
    free(host);
    free(record);
    free(head);
    world_end(&held);
}

static void begins_only_after_a_recorded_release(void) {
    world held = world_begun("program new - - code.c int code\n");
    put(&held, "code.c", "int code 0.1.0;\n");
    put_numbers(&held, "0.9.1", "0.2.1");
    commit(&held);
    released(&held, NULL, "before", "host 0.9.0\nguest 0.2.0\n", 1, "new 0.1.0 raised",
             "the release the record tells of");
    released(&held, NULL, "before", "host 0.9.1\nguest 0.2.0\n", 0,
             "host: the last release holds 0.9.1, and its checkout says 0.9.0",
             "a release nobody recorded");
    released(&held, NULL, "before", "host 0.9.0\nguest 0.2.0\nnew 0.1.0\n", 0,
             "new: the last release holds 0.1.0, and its checkout says it was never released",
             "a first release nobody recorded");
    released(&held, NULL, "before", "host 0.9.0\n", 0, "guest: the last release holds none", "a record of no release");
    released(&held, NULL, "before", "host 0.9.0\nguest 0.2.0\nstranger 0.1.0\n", 0,
             "stranger stands in the released.txt of none",
             "a program in no record");
    released(&held, NULL, "before", "host 0.9.0\nhost 0.9.0\n", 0, "one line `<id> <number>` for each", "one id twice");
    released(&held, NULL, "before", "\n", 0, "names no program", "an empty release");
    expect_said(&held, "before nowhere.txt .", 0, "cannot be read", "no such file");
    world_end(&held);
}

static void judges_all_checkouts_of_a_release(void) {
    world first = world_begun("");
    world second = world_begun("");
    released(&first, &second, "before", "host 0.9.0\nguest 0.2.0\n", 0,
             "host stands in the released.txt of more than one",
             "one id in two records");
    put(&second, "numbers.cmake", "third 0.3.0\n");
    commit(&second);
    char *head = git_line(second.repository, "rev-parse HEAD");
    char *record = formatted("program third 0.3.0 %s numbers.cmake third\n", head);
    put(&second, "released.txt", record);
    commit(&second);
    released(&first, &second, "before", "host 0.9.0\nguest 0.2.0\nthird 0.3.0\n", 1, "third 0.3.0 kept",
             "two checkouts");
    put(&second, "code.c", "int other;\n");
    commit(&second);
    put_numbers(&first, "1.0.0", "0.2.0");
    commit(&first);
    released(&first, &second, "after", "host 1.0.0\nguest 0.2.0\nthird 0.3.0\n", 0, "third changed since",
             "one of them refused");
    git(&first, "diff --quiet HEAD");
    free(record);
    free(head);
    world_end(&first);
    world_end(&second);
}

int main(int argument_count, char **arguments) {
    if (argument_count != 3) {
        return 2;
    }
    program_path = arguments[1];
    work_folder = arguments[2];
    reads_versions();
    finds_a_number_by_what_stands_before_it();
    reads_a_record();
    rewrites_one_program_only();
    reads_pins();
    refuses_a_change_under_a_released_number();
    counts_what_a_program_is_built_from();
    sees_moves_modes_and_removals();
    compares_pins_and_not_what_else_stands_beside_them();
    refuses_a_record_that_is_not_true();
    tells_a_cut_history_from_a_wrong_record();
    records_a_release();
    begins_only_after_a_recorded_release();
    judges_all_checkouts_of_a_release();
    printf("%d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
