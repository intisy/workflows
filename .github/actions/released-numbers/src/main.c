#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "changes.h"
#include "git.h"
#include "judge.h"

static int usage(void) {
    fprintf(stderr, "usage: released-numbers check <checkout>\n"
                    "       released-numbers against <checkout> <file with `<id> <number>` lines>\n"
                    "       released-numbers record <checkout>\n"
                    "Every command judges the last commit of the checkout by its " RECORD_FILE ".\n"
                    "check prints `<id> <number> kept` or `raised` for each program, against also refuses when the\n"
                    "last release, given as those lines, holds what the record does not, and record writes the numbers\n"
                    "and that commit into the record as released.\n");
    return 2;
}

static void print_verdict(const released_program *program, const char *number, program_verdict verdict) {
    printf("%s %s %s", program->id, number, verdict == PROGRAM_KEPT ? "kept" : "raised");
    for (size_t at = 0; at < program->without.count; at++) {
        printf("%s%s", at == 0 ? " without " : " ", program->without.items[at]);
    }
    printf("\n");
}

/** Judges every program; `written`, when given, becomes the record with each raised program as released from `head`. */
static int judge_all(const char *repository, const char *head, const released_record *record, char **written) {
    int is_accepted = 1;
    for (size_t at = 0; at < record->count; at++) {
        const released_program *program = &record->programs[at];
        char *number = NULL;
        program_verdict verdict = program_judged(repository, record, program, head, &number);
        if (verdict == PROGRAM_REFUSED) {
            is_accepted = 0;
        } else {
            print_verdict(program, number, verdict);
        }
        if (verdict == PROGRAM_RAISED && written != NULL) {
            char *rewritten = record_rewritten(*written, program, number, head);
            free(*written);
            *written = rewritten;
        }
        free(number);
    }
    return is_accepted;
}

static int is_line_recorded(const char *line, const released_record *record) {
    text_list words = line_words(line);
    int is_recorded = words.count == 0;
    if (words.count == 2) {
        const released_program *program = record_program(record, words.items[0]);
        is_recorded = program != NULL && strcmp(program->number, words.items[1]) == 0;
    }
    if (!is_recorded) {
        fprintf(stderr, "released-numbers: the last release holds `%s`, which %s does not say\n", line, RECORD_FILE);
    }
    list_release(&words);
    return is_recorded;
}

static int is_release_recorded(const char *path, const released_record *record) {
    text held = {0};
    int is_recorded = file_read(path, &held) == FILE_READ;
    if (!is_recorded) {
        fprintf(stderr, "released-numbers: %s cannot be read\n", path);
    }
    text_list lines = text_lines(held.bytes);
    for (size_t at = 0; at < lines.count; at++) {
        is_recorded = is_line_recorded(lines.items[at], record) && is_recorded;
    }
    list_release(&lines);
    text_release(&held);
    return is_recorded;
}

static int write_record(const char *repository, const char *bytes) {
    char *path = text_joined(repository, "/", RECORD_FILE);
    FILE *file = fopen(path, "wb");
    int is_written = file != NULL && fwrite(bytes, 1, strlen(bytes), file) == strlen(bytes);
    is_written = file != NULL && fclose(file) == 0 && is_written;
    if (!is_written) {
        fprintf(stderr, "released-numbers: %s cannot be written\n", path);
    }
    free(path);
    return is_written;
}

static int judged(const char *command, const char *repository, const char *release, const char *head, char *bytes) {
    released_record record = {0};
    int is_accepted = record_read(bytes, &record);
    if (is_accepted && strcmp(command, "record") == 0) {
        char *written = text_joined(bytes, "", "");
        is_accepted = judge_all(repository, head, &record, &written) && write_record(repository, written);
        free(written);
    } else if (is_accepted) {
        is_accepted = release == NULL || is_release_recorded(release, &record);
        is_accepted = judge_all(repository, head, &record, NULL) && is_accepted;
    }
    record_release(&record);
    return is_accepted;
}

int main(int argument_count, char **arguments) {
    const char *command = argument_count > 1 ? arguments[1] : "";
    int is_against = strcmp(command, "against") == 0;
    if (argument_count != (is_against ? 4 : 3) ||
        (!is_against && strcmp(command, "check") != 0 && strcmp(command, "record") != 0)) {
        return usage();
    }
    const char *repository = arguments[2];
    char *head = git_line(repository, "rev-parse HEAD");
    char *bytes = head == NULL ? NULL : file_at(repository, head, RECORD_FILE);
    int is_accepted = 0;
    if (bytes == NULL) {
        fprintf(stderr, "released-numbers: %s holds no commit with a %s\n", repository, RECORD_FILE);
    } else {
        is_accepted = judged(command, repository, is_against ? arguments[3] : NULL, head, bytes);
    }
    free(head);
    free(bytes);
    return is_accepted ? 0 : 1;
}
