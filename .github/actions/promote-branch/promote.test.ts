import { execFileSync, spawnSync } from "node:child_process";
import { mkdirSync, mkdtempSync, readFileSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { describe, expect, it } from "vitest";
import {
  decide, type Options, promote, PromotionRefused, resolveDefaultBranch, resolveDevelopmentBranch, type RunEvent,
} from "./promote.ts";

// Deliberately not any branch name a real repository uses, so a name hardcoded in the action cannot pass.
const DEFAULT = "stable-line";
const DEVELOPMENT = "work-line";

function git(cwd: string, ...args: string[]): string {
  return execFileSync("git", args, { cwd, encoding: "utf-8", stdio: "pipe" }).trim();
}

function commit(cwd: string, file: string, body: string, message: string): string {
  mkdirSync(dirname(join(cwd, file)), { recursive: true });
  writeFileSync(join(cwd, file), body);
  git(cwd, "add", "--all");
  git(cwd, "commit", "-m", message);
  return git(cwd, "rev-parse", "HEAD");
}

interface Fixture {
  base: string;
  remote: string;
  /** Where the promotion runs, as a job's checkout; it never moves a branch itself. */
  runner: string;
  /** Where a developer works and pushes. */
  author: string;
}

function remoteBranch(remote: string, branch: string): string {
  return git(remote, "rev-parse", `refs/heads/${branch}`);
}

function cloneOf(base: string, remote: string, name: string): string {
  const clone = join(base, name);
  git(base, "clone", "--quiet", remote, clone);
  git(clone, "config", "user.email", "test@example.com");
  git(clone, "config", "user.name", "test");
  return clone;
}

// The default branch holds a generated README its development branch never receives, the shape rev 200 rules.
function fixture(): Fixture {
  const base = mkdtempSync(join(tmpdir(), "promote-branch-"));
  const remote = join(base, "origin.git");
  mkdirSync(remote);
  git(remote, "init", "--bare", `--initial-branch=${DEFAULT}`);

  const author = join(base, "author");
  mkdirSync(author);
  git(author, "init", `--initial-branch=${DEVELOPMENT}`);
  git(author, "config", "user.email", "test@example.com");
  git(author, "config", "user.name", "test");
  git(author, "remote", "add", "origin", remote);
  commit(author, "source.txt", "one\n", "init");
  git(author, "push", "--quiet", "-u", "origin", DEVELOPMENT);

  git(author, "checkout", "--quiet", "-b", DEFAULT);
  commit(author, "README.md", "generated\n", "docs: generate readme");
  git(author, "push", "--quiet", "-u", "origin", DEFAULT);

  git(author, "checkout", "--quiet", DEVELOPMENT);
  commit(author, "feature.txt", "three\n", "feat: newer work");
  git(author, "push", "--quiet", "origin", DEVELOPMENT);

  return { base, remote, runner: cloneOf(base, remote, "runner"), author };
}

function options(commitSha: string, into: Options["into"] = "default"): Options {
  return { defaultBranch: DEFAULT, developmentBranch: DEVELOPMENT, commit: commitSha, into };
}

function runEvent(name: string, ref: string, sha = ""): RunEvent {
  return { name, ref, sha };
}

function refusalOf(action: () => unknown): PromotionRefused {
  try {
    action();
  } catch (error) {
    if (error instanceof PromotionRefused) {
      return error;
    }
    throw error;
  }
  throw new Error("expected the promotion to be refused");
}

describe("promote into the default branch", () => {
  it("lands one merge commit: the tested commit as second parent, its tree with the default branch's README", () => {
    const { remote, runner } = fixture();
    const tested = remoteBranch(remote, DEVELOPMENT);
    const before = remoteBranch(remote, DEFAULT);

    promote(runner, options(tested));

    const after = remoteBranch(remote, DEFAULT);
    expect(git(remote, "rev-list", "--count", `${before}..${after}`)).toBe("2");
    expect(git(remote, "rev-list", "--count", "--first-parent", `${before}..${after}`)).toBe("1");
    expect(git(remote, "rev-parse", `${after}^1`)).toBe(before);
    expect(git(remote, "rev-parse", `${after}^2`)).toBe(tested);
    expect(git(remote, "diff", "--name-only", tested, after)).toBe("README.md");
    expect(git(remote, "show", `${after}:README.md`)).toBe("generated");
    expect(git(remote, "log", "-1", "--format=%s", after))
      .toBe(`chore: merge ${git(remote, "rev-parse", "--short", tested)} into ${DEFAULT}`);
  });

  it("holds the default branch's README over one the development branch carries", () => {
    const { remote, runner, author } = fixture();
    const tested = commit(author, "README.md", "written on development\n", "docs: a readme by hand");
    git(author, "push", "--quiet", "origin", DEVELOPMENT);

    promote(runner, options(tested));

    expect(git(remote, "show", `${DEFAULT}:README.md`)).toBe("generated");
  });

  it("holds the default branch's generated files and takes the hand-written ones beside them", () => {
    const { remote, runner, author } = fixture();
    git(author, "checkout", "--quiet", DEFAULT);
    commit(author, ".github/readme-generated/facts.json", "{}\n", "docs: generate readme");
    git(author, "push", "--quiet", "origin", DEFAULT);
    git(author, "checkout", "--quiet", DEVELOPMENT);
    commit(author, ".github/readme-generated/stray.svg", "by hand\n", "docs: a generated file by hand");
    const tested = commit(author, ".github/readme/picture.txt", "picture\n", "docs: a picture");
    git(author, "push", "--quiet", "origin", DEVELOPMENT);

    promote(runner, options(tested));

    expect(git(remote, "ls-tree", "-r", "--name-only", DEFAULT).split("\n")).toEqual([
      ".github/readme-generated/facts.json", ".github/readme/picture.txt", "README.md", "feature.txt", "source.txt",
    ]);
  });

  it("removes a README the default branch does not hold", () => {
    const { remote, runner, author } = fixture();
    git(author, "fetch", "--quiet", "origin");
    git(author, "push", "--quiet", "--force", "origin", `origin/${DEVELOPMENT}~1:refs/heads/${DEFAULT}`);
    const tested = commit(author, "README.md", "written on development\n", "docs: a readme by hand");
    git(author, "push", "--quiet", "origin", DEVELOPMENT);

    promote(runner, options(tested));

    expect(git(remote, "ls-tree", "--name-only", DEFAULT)).not.toContain("README.md");
  });

  it("succeeds without a push when the default branch already contains the commit", () => {
    const { remote, runner, author } = fixture();
    const older = remoteBranch(remote, DEVELOPMENT);
    const newer = commit(author, "feature.txt", "four\n", "feat: later work");
    git(author, "push", "--quiet", "origin", DEVELOPMENT);
    promote(runner, options(newer));
    const promoted = remoteBranch(remote, DEFAULT);

    expect(promote(runner, options(newer))).toBe(promoted);
    expect(promote(runner, options(older))).toBe(promoted);
    expect(remoteBranch(remote, DEFAULT)).toBe(promoted);
  });

  it("refuses a stray commit on the default branch and names it with its cherry-pick", () => {
    const { remote, runner, author } = fixture();
    git(author, "checkout", "--quiet", DEFAULT);
    const stray = commit(author, "source.txt", "fixed on the default branch\n", "fix: made on the wrong branch");
    commit(author, "README.md", "regenerated\n", "docs: regenerate readme");
    git(author, "push", "--quiet", "origin", DEFAULT);
    const before = remoteBranch(remote, DEFAULT);

    const refusal = refusalOf(() => promote(runner, options(remoteBranch(remote, DEVELOPMENT))));

    expect(refusal.kind).toBe("stray-commit");
    expect(refusal.message).toContain(`${stray} fix: made on the wrong branch`);
    expect(refusal.message).toContain(`git cherry-pick ${stray}`);
    expect(refusal.message).toContain("paths: source.txt");
    expect(refusal.message).not.toContain("docs: regenerate readme");
    expect(remoteBranch(remote, DEFAULT)).toBe(before);
  });

  function strayOnDefault(author: string): string {
    git(author, "checkout", "--quiet", DEFAULT);
    const stray = commit(author, "source.txt", "fixed on the default branch\n", "fix: made on the wrong branch");
    git(author, "push", "--quiet", "origin", DEFAULT);
    git(author, "checkout", "--quiet", DEVELOPMENT);
    return stray;
  }

  function pushDevelopment(author: string): string {
    git(author, "push", "--quiet", "origin", DEVELOPMENT);
    return git(author, "rev-parse", "HEAD");
  }

  it("lands once the stray commit is cherry-picked onto the development branch, as its refusal says", () => {
    const { remote, runner, author } = fixture();
    const stray = strayOnDefault(author);
    git(author, "cherry-pick", stray);
    const tested = pushDevelopment(author);

    promote(runner, options(tested));

    expect(git(remote, "rev-parse", `${DEFAULT}^2`)).toBe(tested);
    expect(git(remote, "show", `${DEFAULT}:source.txt`)).toBe("fixed on the default branch");
  });

  it("lands when the development branch changed the cherry-picked path again since", () => {
    const { remote, runner, author } = fixture();
    git(author, "cherry-pick", strayOnDefault(author));
    commit(author, "source.txt", "improved on development\n", "fix: improve the fix");
    const tested = pushDevelopment(author);

    promote(runner, options(tested));

    expect(git(remote, "show", `${DEFAULT}:source.txt`)).toBe("improved on development");
  });

  it("lands when the development branch carried the stray content by hand", () => {
    const { remote, runner, author } = fixture();
    strayOnDefault(author);
    writeFileSync(join(author, "feature.txt"), "more\n");
    commit(author, "source.txt", "fixed on the default branch\n", "fix: the same fix, with more");
    const tested = pushDevelopment(author);

    promote(runner, options(tested));

    expect(git(remote, "rev-parse", `${DEFAULT}^2`)).toBe(tested);
  });

  it("refuses a commit older than the cherry-pick, which would drop the stray content", () => {
    const { remote, runner, author } = fixture();
    const stray = strayOnDefault(author);
    const tested = git(author, "rev-parse", "HEAD");
    git(author, "cherry-pick", stray);
    pushDevelopment(author);
    const before = remoteBranch(remote, DEFAULT);

    const refusal = refusalOf(() => promote(runner, options(tested)));

    expect(refusal.kind).toBe("stray-commit");
    expect(refusal.message).toContain(`git cherry-pick ${stray}`);
    expect(remoteBranch(remote, DEFAULT)).toBe(before);
  });

  it("refuses a stray commit whose path the development branch changed differently", () => {
    const { remote, runner, author } = fixture();
    const stray = strayOnDefault(author);
    commit(author, "source.txt", "fixed differently on development\n", "fix: another fix");
    const tested = pushDevelopment(author);
    const before = remoteBranch(remote, DEFAULT);

    const refusal = refusalOf(() => promote(runner, options(tested)));

    expect(refusal.kind).toBe("stray-commit");
    expect(refusal.message).toContain(`git cherry-pick ${stray}`);
    expect(remoteBranch(remote, DEFAULT)).toBe(before);
  });

  function onDefault(author: string, act: () => void): string {
    git(author, "checkout", "--quiet", DEFAULT);
    git(author, "pull", "--quiet", "--ff-only", "origin", DEFAULT);
    act();
    git(author, "push", "--quiet", "origin", DEFAULT);
    const sha = git(author, "rev-parse", "HEAD");
    git(author, "checkout", "--quiet", DEVELOPMENT);
    return sha;
  }

  it("refuses a side branch merged into the default branch", () => {
    const { runner, author } = fixture();
    onDefault(author, () => {
      git(author, "checkout", "--quiet", "-b", "side");
      commit(author, "side.txt", "side\n", "feat: side");
      git(author, "checkout", "--quiet", DEFAULT);
      git(author, "merge", "--no-ff", "--quiet", "-m", "merge side", "side");
    });

    expect(refusalOf(() => promote(runner, options(pushDevelopment(author)))).message).toContain("paths: side.txt");
  });

  it("refuses content made only inside a merge on the default branch", () => {
    const { remote, runner, author } = fixture();
    const merge = onDefault(author, () => {
      git(author, "checkout", "--quiet", "-b", "side");
      commit(author, "side.txt", "side\n", "feat: side");
      git(author, "checkout", "--quiet", DEFAULT);
      git(author, "merge", "--no-ff", "--no-commit", "--quiet", "side");
      writeFileSync(join(author, "source.txt"), "only in the merge\n");
      git(author, "add", "--all");
      git(author, "commit", "--quiet", "-m", "merge side with a fix");
    });
    git(author, "cherry-pick", "side");
    const before = remoteBranch(remote, DEFAULT);

    const refusal = refusalOf(() => promote(runner, options(pushDevelopment(author))));

    expect(refusal.message).toContain(`git cherry-pick -m 1 ${merge}`);
    expect(refusal.message).toContain("paths: source.txt");
    expect(remoteBranch(remote, DEFAULT)).toBe(before);
  });

  it("lands twice once a merge's own content is carried, then development changes that path again", () => {
    const { remote, runner, author } = fixture();
    const merge = onDefault(author, () => {
      git(author, "checkout", "--quiet", "-b", "side");
      commit(author, "side.txt", "side\n", "feat: side");
      git(author, "checkout", "--quiet", DEFAULT);
      git(author, "merge", "--no-ff", "--no-commit", "--quiet", "side");
      writeFileSync(join(author, "source.txt"), "only in the merge\n");
      git(author, "add", "--all");
      git(author, "commit", "--quiet", "-m", "merge side with a fix");
    });
    git(author, "cherry-pick", "-m", "1", merge);
    promote(runner, options(pushDevelopment(author)));
    commit(author, "source.txt", "later on development\n", "fix: later");
    const tested = pushDevelopment(author);

    promote(runner, options(tested));

    expect(git(remote, "rev-parse", `${DEFAULT}^2`)).toBe(tested);
    expect(git(remote, "show", `${DEFAULT}:source.txt`)).toBe("later on development");
  });

  it("lands twice once a clean merge combining hunks is carried, then development changes the file again", () => {
    const { remote, runner, author } = fixture();
    commit(author, "old.txt", "line1\nline2\nline3\nline4\nline5\nline6\n", "feat: a file of lines");
    promote(runner, options(pushDevelopment(author)));
    const merge = onDefault(author, () => {
      git(author, "checkout", "--quiet", "-b", "side");
      commit(author, "old.txt", "line1\nSIDE\nline3\nline4\nline5\nline6\n", "feat: side hunk");
      git(author, "checkout", "--quiet", DEFAULT);
      commit(author, "old.txt", "line1\nline2\nline3\nline4\nline5\nMAIN\n", "fix: main hunk");
      git(author, "merge", "--no-ff", "--quiet", "-m", "merge side", "side");
    });
    git(author, "cherry-pick", "-m", "1", merge);
    git(author, "cherry-pick", `${merge}^1`);
    promote(runner, options(pushDevelopment(author)));
    commit(author, "old.txt", "line1\nSIDE\nline3\nDEV\nline5\nMAIN\n", "fix: dev hunk");
    const tested = pushDevelopment(author);

    promote(runner, options(tested));

    expect(git(remote, "rev-parse", `${DEFAULT}^2`)).toBe(tested);
  });

  it("never names a promotion merge: three promotions in a row, development touching every path", () => {
    const { runner, author } = fixture();
    for (const round of ["a", "b", "c"]) {
      writeFileSync(join(author, "source.txt"), `${round}\n`);
      writeFileSync(join(author, "README.md"), `${round}\n`);
      commit(author, "feature.txt", `${round}\n`, `feat: round ${round}`);
      promote(runner, options(pushDevelopment(author)));
    }
  });

  it("refuses a hand merge of development into the default branch that edits a path in the merge", () => {
    const { remote, runner, author } = fixture();
    onDefault(author, () => {
      git(author, "merge", "--no-ff", "--no-commit", "--quiet", `origin/${DEVELOPMENT}`);
      writeFileSync(join(author, "source.txt"), "hand edit in a merge\n");
      git(author, "add", "--all");
      git(author, "commit", "--quiet", "-m", "merge development by hand");
    });
    commit(author, "feature.txt", "later\n", "feat: later");
    const before = remoteBranch(remote, DEFAULT);

    expect(refusalOf(() => promote(runner, options(pushDevelopment(author)))).message).toContain("paths: source.txt");
    expect(remoteBranch(remote, DEFAULT)).toBe(before);
  });

  it("names only the stray commit that is not cherry-picked yet", () => {
    const { runner, author } = fixture();
    const picked = onDefault(author, () => commit(author, "source.txt", "first\n", "fix: first"));
    const left = onDefault(author, () => commit(author, "feature.txt", "second\n", "fix: second"));
    git(author, "cherry-pick", picked);

    const refusal = refusalOf(() => promote(runner, options(pushDevelopment(author))));

    expect(refusal.message).toContain(left);
    expect(refusal.message).not.toContain(picked);
  });

  it("refuses an older commit promoted after the default branch was merged into development", () => {
    const { remote, runner, author } = fixture();
    const older = git(author, "rev-parse", "HEAD");
    onDefault(author, () => commit(author, "source.txt", "stray\n", "fix: stray"));
    git(author, "fetch", "--quiet", "origin");
    git(author, "merge", "--no-ff", "--quiet", "-m", "merge the default branch", `origin/${DEFAULT}`);
    pushDevelopment(author);
    const before = remoteBranch(remote, DEFAULT);

    expect(refusalOf(() => promote(runner, options(older))).kind).toBe("stray-commit");
    expect(remoteBranch(remote, DEFAULT)).toBe(before);
  });

  it("lands twice: a picked stray promoted, then development changes its path again", () => {
    const { remote, runner, author } = fixture();
    git(author, "cherry-pick", strayOnDefault(author));
    promote(runner, options(pushDevelopment(author)));
    commit(author, "source.txt", "improved later\n", "fix: later work on the same path");
    const tested = pushDevelopment(author);

    promote(runner, options(tested));

    expect(git(remote, "rev-parse", `${DEFAULT}^2`)).toBe(tested);
    expect(git(remote, "show", `${DEFAULT}:source.txt`)).toBe("improved later");
  });

  it("skips a stale run for a commit already promoted, whatever the default branch gained since", () => {
    const { remote, runner, author } = fixture();
    const tested = remoteBranch(remote, DEVELOPMENT);
    promote(runner, options(tested));
    const stray = onDefault(author, () => commit(author, "source.txt", "stray\n", "fix: stray"));

    expect(promote(runner, options(tested))).toBe(stray);
  });

  it("refuses a default branch that shares no history with the development branch", () => {
    const { remote, runner, author } = fixture();
    git(author, "checkout", "--quiet", "--orphan", "unrelated");
    git(author, "rm", "-r", "--quiet", "--cached", ".");
    commit(author, "README.md", "generated elsewhere\n", "docs: an unrelated history");
    git(author, "push", "--quiet", "--force", "origin", `HEAD:refs/heads/${DEFAULT}`);
    const before = remoteBranch(remote, DEFAULT);

    const refusal = refusalOf(() => promote(runner, options(remoteBranch(remote, DEVELOPMENT))));

    expect(refusal.kind).toBe("stray-commit");
    expect(refusal.message).toContain("share no history");
    expect(remoteBranch(remote, DEFAULT)).toBe(before);
  });

  it("refuses a commit that is not on the development branch", () => {
    const { remote, runner, author } = fixture();
    git(author, "checkout", "--quiet", "-b", "side");
    const aside = commit(author, "side.txt", "aside\n", "feat: work elsewhere");
    git(author, "push", "--quiet", "origin", "side");
    const before = remoteBranch(remote, DEFAULT);

    expect(refusalOf(() => promote(runner, options(aside))).kind).toBe("not-on-development");
    expect(remoteBranch(remote, DEFAULT)).toBe(before);
  });

  it("writes nothing to the development branch", () => {
    const { remote, runner } = fixture();
    const development = remoteBranch(remote, DEVELOPMENT);

    promote(runner, options(development));

    expect(remoteBranch(remote, DEVELOPMENT)).toBe(development);
  });

  // The default branch moves between the promotion's fetch and its push, as a racing promotion would move it: the
  // reference-transaction hook fires as the fetch updates the runner's view, and moves the remote one step further.
  it("never forces: a default branch that moved after the fetch refuses the push and keeps the racing commit", () => {
    const { base, remote, runner } = fixture();
    const racer = cloneOf(base, remote, "racer");
    git(racer, "checkout", "--quiet", DEFAULT);
    commit(racer, "README.md", "regenerated once\n", "docs: regenerate readme");
    git(racer, "push", "--quiet", "origin", DEFAULT);
    const racing = commit(racer, "README.md", "regenerated twice\n", "docs: regenerate readme again");
    git(racer, "push", "--quiet", "origin", `${racing}:refs/heads/racing`);

    const remotePath = remote.replaceAll("\\", "/");
    writeFileSync(join(runner, ".git", "hooks", "reference-transaction"), [
      "#!/bin/sh",
      "[ \"$1\" = committed ] || exit 0",
      "while read -r old new ref; do",
      `  if [ "$ref" = refs/remotes/origin/${DEFAULT} ]; then`,
      "    rm -f \"$0\"",
      `    git --git-dir="${remotePath}" update-ref refs/heads/${DEFAULT} ${racing}`,
      "  fi",
      "done",
      "",
    ].join("\n"), { mode: 0o755 });

    const refusal = refusalOf(() => promote(runner, options(remoteBranch(remote, DEVELOPMENT))));

    expect(refusal.kind).toBe("push-refused");
    expect(remoteBranch(remote, DEFAULT)).toBe(racing);
  });
});

describe("promote into the development branch", () => {
  it("fast-forwards the development branch to a commit made on top of it", () => {
    const { remote, runner, author } = fixture();
    const tagged = commit(author, "feature.txt", "tagged\n", "feat: released work");
    git(author, "push", "--quiet", "origin", `${tagged}:refs/tags/build-1`);
    const defaultTip = remoteBranch(remote, DEFAULT);

    expect(promote(runner, options(tagged, "development"))).toBe(tagged);
    expect(remoteBranch(remote, DEVELOPMENT)).toBe(tagged);
    expect(remoteBranch(remote, DEFAULT)).toBe(defaultTip);
  });

  it("refuses a commit that does not descend from the development branch", () => {
    const { remote, runner, author } = fixture();
    git(author, "checkout", "--quiet", "-b", "side", `${DEVELOPMENT}~1`);
    const aside = commit(author, "side.txt", "aside\n", "feat: work elsewhere");
    git(author, "push", "--quiet", "origin", `${aside}:refs/tags/build-2`);
    const before = remoteBranch(remote, DEVELOPMENT);

    expect(refusalOf(() => promote(runner, options(aside, "development"))).kind).toBe("not-a-descendant");
    expect(remoteBranch(remote, DEVELOPMENT)).toBe(before);
  });
});

describe("decide", () => {
  it("acts on a push to the development branch", () => {
    const { runner } = fixture();
    expect(decide(runner, options("HEAD"), runEvent("push", `refs/heads/${DEVELOPMENT}`)).acts).toBe(true);
  });

  it("skips a push to any other branch and a pull request, saying why", () => {
    const { runner } = fixture();
    const other = decide(runner, options("HEAD"), runEvent("push", "refs/heads/feature/x"));
    expect(other).toEqual({ acts: false, reason: `push of refs/heads/feature/x is not a push to ${DEVELOPMENT}` });
    expect(decide(runner, options("HEAD"), runEvent("pull_request", "refs/pull/1/merge")).acts).toBe(false);
  });

  it("acts on a tag on the development branch and skips one off it", () => {
    const { remote, runner } = fixture();
    const onDevelopment = remoteBranch(remote, DEVELOPMENT);
    const offDevelopment = remoteBranch(remote, DEFAULT);
    const tag = runEvent("push", "refs/tags/v1");

    expect(decide(runner, options(onDevelopment), tag).acts).toBe(true);
    expect(decide(runner, options(offDevelopment), tag).acts).toBe(false);
    expect(decide(runner, options(onDevelopment), runEvent("workflow_dispatch", `refs/heads/${DEVELOPMENT}`))
      .acts).toBe(true);
  });

  it("skips a commit that does not resolve, on every path that acts", () => {
    const { runner } = fixture();
    const missing = options("no-such-commit");
    expect(decide(runner, missing, runEvent("push", `refs/heads/${DEVELOPMENT}`)).acts).toBe(false);
    expect(decide(runner, missing, runEvent("workflow_dispatch", `refs/heads/${DEVELOPMENT}`)).acts).toBe(false);
    expect(decide(runner, options("no-such-commit", "development"), runEvent("push", "refs/tags/build-1")).acts)
      .toBe(false);
  });

  it("skips everything when the development branch resolves to the default branch", () => {
    const { runner } = fixture();
    const same = { ...options("HEAD"), developmentBranch: DEFAULT };
    expect(decide(runner, same, runEvent("push", `refs/heads/${DEFAULT}`)).acts).toBe(false);
  });

  it("fast-forwards the development branch only on a tag push or a dispatch", () => {
    const { runner } = fixture();
    const into = options("HEAD", "development");
    expect(decide(runner, into, runEvent("push", "refs/tags/build-1")).acts).toBe(true);
    expect(decide(runner, into, runEvent("push", `refs/heads/${DEVELOPMENT}`)).acts).toBe(false);
  });
});

// A schedule runs on the default branch, so its own commit is that branch's tip and never a development commit.
function scheduled(remote: string): RunEvent {
  return runEvent("schedule", `refs/heads/${DEFAULT}`, remoteBranch(remote, DEFAULT));
}

describe("a scheduled run", () => {
  it("acts for the commit its caller names on the development branch", () => {
    const { remote, runner } = fixture();
    const regenerated = remoteBranch(remote, DEVELOPMENT);
    expect(decide(runner, options(regenerated), scheduled(remote)).acts).toBe(true);
  });

  it("skips when its caller names no commit, even when its own commit is on the development branch", () => {
    const { remote, runner } = fixture();
    const own = remoteBranch(remote, DEVELOPMENT);
    expect(decide(runner, options(own), runEvent("schedule", `refs/heads/${DEFAULT}`, own)))
      .toEqual({ acts: false, reason: "a scheduled run promotes only a commit its caller names as commit" });
  });

  it("skips a named commit that is not on the development branch", () => {
    const { remote, runner, author } = fixture();
    git(author, "checkout", "--quiet", "-b", "side");
    const aside = commit(author, "side.txt", "aside\n", "feat: work elsewhere");
    git(author, "push", "--quiet", "origin", "side");
    expect(decide(runner, options(aside), scheduled(remote)).acts).toBe(false);
  });

  it("promotes the commit a ref named when decided, not where the ref points by the time the promote job runs", () => {
    const { remote, runner, author } = fixture();
    const tested = remoteBranch(remote, DEVELOPMENT);
    const named = `origin/${DEVELOPMENT}`;
    const decision = decide(runner, options(named), scheduled(remote));
    commit(author, "feature.txt", "untested\n", "feat: pushed while the tests ran");
    git(author, "push", "--quiet", "origin", DEVELOPMENT);

    expect(decision).toMatchObject({ acts: true, commit: tested });
    promote(runner, options(decision.commit ?? named));

    expect(git(remote, "rev-parse", `${DEFAULT}^2`)).toBe(tested);
    expect(git(remote, "show", `${DEFAULT}:feature.txt`)).not.toBe("untested");
  });

  it("skips an empty commit, as a regenerate that committed nothing hands on", () => {
    const { remote, runner } = fixture();
    expect(decide(runner, options(""), scheduled(remote)).acts).toBe(false);
  });

  it("never fast-forwards the development branch", () => {
    const { remote, runner } = fixture();
    expect(decide(runner, options(remoteBranch(remote, DEVELOPMENT), "development"), scheduled(remote)).acts)
      .toBe(false);
  });

  it("promotes exactly the named commit when the development branch moved past it while it was tested", () => {
    const { remote, runner, author } = fixture();
    const regenerated = remoteBranch(remote, DEVELOPMENT);
    commit(author, "feature.txt", "untested\n", "feat: pushed while the tests ran");
    git(author, "push", "--quiet", "origin", DEVELOPMENT);

    promote(runner, options(regenerated));

    expect(git(remote, "rev-parse", `${DEFAULT}^2`)).toBe(regenerated);
    expect(git(remote, "show", `${DEFAULT}:feature.txt`)).toBe("three");
  });
});

describe("branch resolution", () => {
  it("takes the input, else the variable, else the default branch", () => {
    expect(resolveDevelopmentBranch("given", "variable", DEFAULT)).toBe("given");
    expect(resolveDevelopmentBranch("", "variable", DEFAULT)).toBe("variable");
    expect(resolveDevelopmentBranch("", "", DEFAULT)).toBe(DEFAULT);
  });

  it("reads the default branch from the remote when none is given", () => {
    const { runner } = fixture();
    expect(resolveDefaultBranch(runner, "")).toBe(DEFAULT);
    expect(resolveDefaultBranch(runner, "named")).toBe("named");
  });
});

// Node strips the types itself in the action, and refuses syntax vitest's transform accepts, so the entry point is
// run the way the action runs it.
describe("the action's entry point", () => {
  it("runs under node and writes the decision as a step output", () => {
    const { base, runner } = fixture();
    const output = join(base, "output");
    writeFileSync(output, "");

    execFileSync(process.execPath, [join(import.meta.dirname, "promote.ts")], {
      cwd: runner,
      stdio: "pipe",
      env: {
        ...process.env,
        STEP: "decide",
        DEFAULT_BRANCH: "",
        DEVELOPMENT_BRANCH: "",
        DEVELOPMENT_BRANCH_VARIABLE: DEVELOPMENT,
        COMMIT: "HEAD",
        INTO: "default",
        EVENT_NAME: "push",
        EVENT_REF: `refs/heads/${DEVELOPMENT}`,
        GITHUB_OUTPUT: output,
      },
    });

    expect(readFileSync(output, "utf-8")).toBe(`acts=true\ncommit=${git(runner, "rev-parse", "HEAD")}\n`);
  });

  interface EntryPointRun {
    status: number | null;
    stdout: string;
    output: string;
  }

  function runEntryPoint(fixtureOf: Fixture, env: NodeJS.ProcessEnv): EntryPointRun {
    const output = join(fixtureOf.base, "output");
    writeFileSync(output, "");
    const result = spawnSync(process.execPath, [join(import.meta.dirname, "promote.ts")], {
      cwd: fixtureOf.runner,
      encoding: "utf-8",
      env: {
        ...process.env,
        DEFAULT_BRANCH: "",
        DEVELOPMENT_BRANCH: "",
        DEVELOPMENT_BRANCH_VARIABLE: DEVELOPMENT,
        INTO: "default",
        EVENT_NAME: "schedule",
        EVENT_REF: `refs/heads/${DEFAULT}`,
        GITHUB_OUTPUT: output,
        ...env,
      },
    });
    return { status: result.status, stdout: result.stdout, output: readFileSync(output, "utf-8") };
  }

  it("decides a scheduled run by the commit it was handed against the run's own", () => {
    const scheduledFixture = fixture();
    const regenerated = remoteBranch(scheduledFixture.remote, DEVELOPMENT);

    const named = runEntryPoint(scheduledFixture,
      { STEP: "decide", COMMIT: regenerated, EVENT_SHA: remoteBranch(scheduledFixture.remote, DEFAULT) });
    const unnamed = runEntryPoint(scheduledFixture, { STEP: "decide", COMMIT: regenerated, EVENT_SHA: regenerated });

    expect(named.output).toBe(`acts=true\ncommit=${regenerated}\n`);
    expect(unnamed.output).toBe("acts=false\ncommit=\n");
  });

  it("still refuses a stray commit on the default branch when a scheduled run promotes", () => {
    const scheduledFixture = fixture();
    const { remote, author } = scheduledFixture;
    git(author, "checkout", "--quiet", DEFAULT);
    const stray = commit(author, "source.txt", "fixed on the default branch\n", "fix: made on the wrong branch");
    git(author, "push", "--quiet", "origin", DEFAULT);
    const before = remoteBranch(remote, DEFAULT);

    const result = runEntryPoint(scheduledFixture,
      { STEP: "promote", COMMIT: remoteBranch(remote, DEVELOPMENT), EVENT_SHA: before });

    expect(result.status).toBe(1);
    expect(result.stdout).toContain(`::error::stray-commit: `);
    expect(result.stdout).toContain(`git cherry-pick ${stray}`);
    expect(remoteBranch(remote, DEFAULT)).toBe(before);
  });
});
