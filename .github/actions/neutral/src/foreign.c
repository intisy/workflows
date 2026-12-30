#include "foreign.h"

#include <stdlib.h>
#include <string.h>

#include "say.h"

#define DEVELOPMENT "refs/heads/development"
#define MAIN "refs/heads/main"

/** @implNote A fetch that brings less than a kilobyte a second for so long is given up, or one dead address would hold the job. */
#define PATIENCE "-c credential.helper= -c http.lowSpeedLimit=1000 -c http.lowSpeedTime=20 "
#define FETCH PATIENCE "fetch -q --no-tags "

/** @implNote Git refuses a branch that is not there, but not a pattern that fits none; whatever else fits is fetched and not read. */
#define TIPS "\"+refs/heads/developmen*t:refs/heads/developmen*t\" \"+refs/heads/ma*n:refs/heads/ma*n\""

foreign_repo foreign_named(const char *server, const char *place, const char *work, size_t number) {
    foreign_repo repo = {0};
    repo.address = text_formatted("%s/%s.git", server, place);
    repo.folder = text_formatted("%s/%zu", work, number);
    return repo;
}

static int is_safe_address(const char *address) {
    return strpbrk(address, "\"$`%\n\\") == NULL && address[0] != '-';
}

static int begin_repo(const char *folder) {
    if (!is_safe_address(folder)) {
        return 0;
    }
    char *arguments = text_formatted("init -q --bare \"%s\"", folder);
    int is_begun = git_code(".", arguments) == 0;
    free(arguments);
    return is_begun;
}

void foreign_fetch(foreign_repo *repos, size_t count, int with_contents) {
    git_task *tasks = memory_grown(NULL, count + 1, sizeof *tasks);
    for (size_t at = 0; at < count; at++) {
        int is_begun = is_safe_address(repos[at].address) && begin_repo(repos[at].folder);
        const char *filter = with_contents ? "" : "--filter=blob:none ";
        tasks[at] = (git_task){repos[at].folder,
                               is_begun ? text_formatted(FETCH "--depth=1 %s\"%s\" " TIPS, filter, repos[at].address)
                                        : text_formatted("rev-parse --verify -q refs/none"),
                               0};
    }
    git_run(tasks, count);
    for (size_t at = 0; at < count; at++) {
        repos[at].is_fetched = tasks[at].code == 0;
        free(tasks[at].arguments);
    }
    free(tasks);
}

static int clone_with(const foreign_repo *repo, const char *options) {
    if (!is_safe_address(repo->address) || !is_safe_address(repo->folder)) {
        return 0;
    }
    char *arguments = text_formatted(PATIENCE "clone -q %s\"%s\" \"%s\"", options, repo->address, repo->folder);
    int is_cloned = git_code(".", arguments) == 0;
    free(arguments);
    return is_cloned;
}

int foreign_clone(const foreign_repo *repo) {
    return clone_with(repo, "");
}

int foreign_clone_main(const foreign_repo *repo) {
    return clone_with(repo, "--depth=1 --no-tags --branch main ");
}

int foreign_has(const foreign_repo *repo, const char *reference) {
    char *arguments = text_formatted("rev-parse --verify -q \"%s^{commit}\"", reference);
    int is_there = git_code(repo->folder, arguments) == 0;
    free(arguments);
    return is_there;
}

const char *foreign_tip(const foreign_repo *repo) {
    if (foreign_has(repo, DEVELOPMENT)) {
        return DEVELOPMENT;
    }
    return foreign_has(repo, MAIN) ? MAIN : NULL;
}

static int fetch_branch(const foreign_repo *repo, const char *branch, const char *reference) {
    char *arguments = text_formatted(FETCH "--depth=1 --filter=blob:none \"%s\" \"+refs/heads/%s:%s\"", repo->address,
                                     branch, reference);
    int is_fetched = git_code(repo->folder, arguments) == 0;
    free(arguments);
    return is_fetched;
}

char *foreign_branch(foreign_repo *repo, const char *branch) {
    char *reference = text_joined("refs/told/", "", branch);
    if (list_holds(&repo->branches, branch)) {
        return reference;
    }
    if (!list_holds(&repo->missing, branch)) {
        int is_fetched = fetch_branch(repo, branch, reference);
        list_append(is_fetched ? &repo->branches : &repo->missing, branch, strlen(branch));
        if (is_fetched) {
            return reference;
        }
    }
    free(reference);
    return NULL;
}

landing foreign_landing(const foreign_repo *repo, const char *branch) {
    const char *tip = foreign_tip(repo);
    char *folder = text_joined(repo->folder, "-", "commits");
    char *fetch = text_formatted(FETCH "--filter=tree:0 \"%s\" \"+%s:refs/tip\" \"+refs/heads/%s:refs/told\"", repo->address,
                                 tip == NULL ? MAIN : tip, branch);
    int is_fetched = begin_repo(folder) && git_code(folder, fetch) == 0;
    int code = is_fetched ? git_code(folder, "merge-base --is-ancestor refs/told refs/tip") : -1;
    free(fetch);
    free(folder);
    return code == 0 ? LANDED : code == 1 ? NOT_LANDED : NOBODY_KNOWS;
}

static int append_history(const char *folder, const char *branch, text_list *into) {
    char *find = text_formatted("rev-parse --verify -q \"refs/told/%s\"", branch);
    char *log = text_formatted("log -z --no-mailmap --format=%%H \"refs/told/%s\"", branch);
    int is_told = git_code(folder, find) != 0 || git_items(folder, log, into);
    free(log);
    free(find);
    return is_told;
}

/** @implNote Listed and never asked for a commit, as git would fetch one it lacks, and GitHub hands out those of forks too. */
int foreign_histories(const foreign_repo *repo, text_list *development, text_list *main_branch) {
    char *folder = text_joined(repo->folder, "-", "histories");
    char *fetch = text_formatted(FETCH "--filter=tree:0 \"%s\" \"+refs/heads/developmen*t:refs/told/developmen*t\" "
                                 "\"+refs/heads/ma*n:refs/told/ma*n\"", repo->address);
    int is_fetched = is_safe_address(repo->address) && begin_repo(folder) && git_code(folder, fetch) == 0;
    int is_told = is_fetched && append_history(folder, "development", development) && append_history(folder, "main", main_branch);
    free(fetch);
    free(folder);
    return is_told;
}

static int is_commit_id(const char *written) {
    size_t length = strlen(written);
    return (length == 40 || length == 64) && strspn(written, "0123456789abcdef") == length;
}

static int answers(const foreign_repo *repo) {
    char *ask = text_formatted(PATIENCE "ls-remote -q \"%s\" HEAD", repo->address);
    int is_answered = git_code(repo->folder, ask) == 0;
    free(ask);
    return is_answered;
}

commit_outcome foreign_fetch_commit(const foreign_repo *repo, const char *commit) {
    if (!is_commit_id(commit)) {
        return COMMIT_IS_NO_ID;
    }
    if (!is_safe_address(repo->address) || !begin_repo(repo->folder)) {
        return COMMIT_NOT_REACHED;
    }
    char *fetch = text_formatted(FETCH "--depth=1 \"%s\" \"%s\"", repo->address, commit);
    int is_fetched = git_code(repo->folder, fetch) == 0;
    free(fetch);
    return is_fetched ? COMMIT_FETCHED : answers(repo) ? COMMIT_GONE : COMMIT_NOT_REACHED;
}

void foreign_release(foreign_repo *released) {
    free(released->address);
    free(released->folder);
    list_release(&released->branches);
    list_release(&released->missing);
    memset(released, 0, sizeof *released);
}
