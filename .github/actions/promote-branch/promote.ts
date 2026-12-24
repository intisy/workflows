import { execFileSync } from "node:child_process";
import { appendFileSync, mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

/** `default` merges into the default branch; `development` fast-forwards the development branch to a person's tag. */
export type Target = "default" | "development";

export interface Branches {
  defaultBranch: string;
  developmentBranch: string;
}

export interface Options extends Branches {
  commit: string;
  into: Target;
  /** Leaves the merge commit unpushed, for a branch that takes only a checked one. */
  hold?: boolean;
}

/** The event that started the caller's run, as `github.event_name`, `github.ref` and `github.sha` give it. */
export interface RunEvent {
  name: string;
  ref: string;
  sha: string;
}

/** `commit` is the full sha the promote job acts on, resolved once here so no later step reads a ref again. */
export interface Decision {
  acts: boolean;
  reason: string;
  commit?: string;
}

export type RefusalKind = "stray-commit" | "push-refused" | "not-on-development" | "not-a-descendant";

export class PromotionRefused extends Error {
  readonly kind: RefusalKind;

  constructor(kind: RefusalKind, message: string) {
    super(message);
    this.kind = kind;
  }
}

const GENERATED_README = "README.md";
const OUTSIDE_README = `:(exclude)${GENERATED_README}`;

function git(cwd: string, args: string[], env?: NodeJS.ProcessEnv): string {
  return execFileSync("git", args, { cwd, encoding: "utf-8", stdio: "pipe", env }).trim();
}

function gitSucceeds(cwd: string, ...args: string[]): boolean {
  try {
    git(cwd, args);
    return true;
  } catch {
    return false;
  }
}

function isAncestor(cwd: string, ancestor: string, descendant: string): boolean {
  return gitSucceeds(cwd, "merge-base", "--is-ancestor", ancestor, descendant);
}

function remoteTip(cwd: string, branch: string): string {
  const ref = `refs/remotes/origin/${branch}`;
  if (!gitSucceeds(cwd, "rev-parse", "--verify", "--quiet", ref)) {
    throw new Error(`the remote has no branch ${branch}`);
  }
  return git(cwd, ["rev-parse", ref]);
}

function fetch(cwd: string): void {
  git(cwd, ["fetch", "--force", "--prune", "--tags", "origin"]);
}

function stderrOf(error: unknown): string {
  const stderr = (error as { stderr?: unknown }).stderr;
  return typeof stderr === "string" && stderr.trim() !== "" ? stderr.trim() : String(error);
}

/** The remote's own HEAD names the default branch, so a run whose event carries no repository still finds it. */
export function resolveDefaultBranch(cwd: string, input: string): string {
  if (input !== "") {
    return input;
  }
  const symref = git(cwd, ["ls-remote", "--symref", "origin", "HEAD"]).split("\n")[0] ?? "";
  const match = /^ref: refs\/heads\/(\S+)\s+HEAD$/.exec(symref);
  if (!match) {
    throw new Error("could not read the remote's default branch; pass default_branch");
  }
  return match[1];
}

/** The caller's input, else the DEVELOPMENT_BRANCH variable, else the default branch, which promotes nothing. */
export function resolveDevelopmentBranch(input: string, variable: string, defaultBranch: string): string {
  return input || variable || defaultBranch;
}

function isPushedByPerson(event: RunEvent): boolean {
  return (event.name === "push" && event.ref.startsWith("refs/tags/")) || event.name === "workflow_dispatch";
}

function resolveCommit(cwd: string, commit: string): string | undefined {
  try {
    return git(cwd, ["rev-parse", "--verify", "--quiet", `${commit}^{commit}`]);
  } catch {
    return undefined;
  }
}

function acting(cwd: string, commit: string, reason: string): Decision {
  const resolved = resolveCommit(cwd, commit);
  return resolved
    ? { acts: true, reason, commit: resolved }
    : { acts: false, reason: `'${commit}' does not name a commit` };
}

/**
 * A scheduled run's own commit is the default branch's tip, so a schedule promotes only a commit its caller names: the
 * one a job of that run wrote to the development branch and tested.
 */
function isScheduleOfItsOwnCommit(event: RunEvent, resolved: string): boolean {
  return event.name === "schedule" && resolved === event.sha;
}

export function decide(cwd: string, options: Options, event: RunEvent): Decision {
  const { defaultBranch, developmentBranch, into } = options;
  if (developmentBranch === defaultBranch) {
    return {
      acts: false,
      reason: `the development branch resolves to the default branch ${defaultBranch}, so there is nothing to promote; `
        + "set the DEVELOPMENT_BRANCH variable or the development_branch input",
    };
  }
  if (into === "development") {
    return isPushedByPerson(event)
      ? acting(cwd, options.commit, `${event.name} of ${event.ref} fast-forwards ${developmentBranch}`)
      : { acts: false, reason: `${event.name} of ${event.ref} is not a tag push or a dispatch` };
  }
  if (event.name === "push" && event.ref === `refs/heads/${developmentBranch}`) {
    return acting(cwd, options.commit, `a push to ${developmentBranch} promotes into ${defaultBranch}`);
  }
  if (event.name !== "schedule" && !isPushedByPerson(event)) {
    return { acts: false, reason: `${event.name} of ${event.ref} is not a push to ${developmentBranch}` };
  }
  fetch(cwd);
  const resolved = resolveCommit(cwd, options.commit);
  if (!resolved) {
    return { acts: false, reason: `'${options.commit}' does not name a commit` };
  }
  if (isScheduleOfItsOwnCommit(event, resolved)) {
    return { acts: false, reason: "a scheduled run promotes only a commit its caller names as commit" };
  }
  return isAncestor(cwd, resolved, remoteTip(cwd, developmentBranch))
    ? { acts: true, reason: `${resolved} is on ${developmentBranch} and promotes into ${defaultBranch}`, commit: resolved }
    : { acts: false, reason: `${options.commit} is not reachable from ${developmentBranch}` };
}

function lines(text: string): string[] {
  return text.split("\n").filter(line => line !== "");
}

interface Stray {
  sha: string;
  subject: string;
  carry: string;
  paths: string[];
}

function strayOf(cwd: string, sha: string, carry: string, changed: string[], differing: Set<string>): Stray {
  return {
    sha,
    subject: git(cwd, ["log", "-1", "--format=%s", sha]),
    carry,
    paths: changed.filter(path => differing.has(path)),
  };
}

/**
 * The newest merge on the default branch's first-parent line whose content outside the README is a development commit
 * the promoted commit holds: every promotion, and any merge that left the default branch equal to development. Every
 * commit before it was judged, or was content development held, when it was made.
 */
function lastPromotion(cwd: string, commit: string, defaultTip: string): string | undefined {
  return lines(git(cwd, ["rev-list", "--first-parent", "--merges", defaultTip, `^${commit}`]))
    .find(merge => isAncestor(cwd, `${merge}^2`, commit)
      && gitSucceeds(cwd, "diff", "--quiet", "--no-renames", merge, `${merge}^2`, "--", ".", OUTSIDE_README));
}

/**
 * The commits since the last promotion that the default branch holds and the promoted commit does not.
 *
 * @implNote The walk stops at the last promotion rather than leaning on history simplification, which at a promotion
 * TREESAME to both of its parents follows the first and so walks again what that promotion already judged.
 */
function sinceLastPromotion(cwd: string, commit: string, defaultTip: string, kind: string[]): string[] {
  const bound = lastPromotion(cwd, commit, defaultTip);
  return lines(git(cwd, ["rev-list", "--reverse", "--right-only", ...kind,
    `${commit}...${defaultTip}`, ...(bound ? [`^${bound}`] : []), "--", ".", OUTSIDE_README]));
}

/** Each such commit, unless the promoted commit holds its patch. */
function uncarriedCommits(cwd: string, commit: string, defaultTip: string, differing: Set<string>): Stray[] {
  return sinceLastPromotion(cwd, commit, defaultTip, ["--cherry-pick", "--no-merges"])
    .map(sha => strayOf(cwd, sha, `git cherry-pick ${sha}`,
      lines(git(cwd, ["diff-tree", "--no-renames", "--no-commit-id", "--name-only", "-r", sha, "--", ".",
        OUTSIDE_README])), differing));
}

/**
 * Each such merge, by the paths where its result differs from every parent: content made in the merge itself, which
 * no other commit carries. A promotion merge takes each path from one of its parents, so it names none.
 */
function mergesWithOwnContent(cwd: string, commit: string, defaultTip: string, differing: Set<string>): Stray[] {
  return sinceLastPromotion(cwd, commit, defaultTip, ["--merges"])
    .map(sha => strayOf(cwd, sha, `git cherry-pick -m 1 ${sha}`,
      lines(git(cwd, ["diff-tree", "--no-renames", "--no-commit-id", "--cc", "--name-only", "-r", sha, "--", ".",
        OUTSIDE_README])), differing));
}

/**
 * @implNote A commit made on the default branch is carried once the commit being promoted holds its patch (a
 * cherry-pick) or the same content at every path it changed (carried by hand), so a cherry-pick ends the refusal even
 * though the merge base does not move. Content the promoted commit lacks always counts, since the merge would drop it.
 */
function refuseStrayCommits(cwd: string, defaultTip: string, commit: string, developmentTip: string,
  defaultBranch: string, developmentBranch: string): void {
  try {
    git(cwd, ["merge-base", defaultTip, developmentTip]);
  } catch {
    throw new PromotionRefused("stray-commit",
      `${defaultBranch} and ${developmentBranch} share no history, so ${defaultBranch} cannot be checked for commits `
      + `made on it; join their histories by hand`);
  }
  const differing = new Set(lines(git(cwd, ["diff", "--no-renames", "--name-only", commit, defaultTip, "--", ".",
    OUTSIDE_README])));
  if (differing.size === 0) {
    return;
  }
  const stray = [
    ...uncarriedCommits(cwd, commit, defaultTip, differing),
    ...mergesWithOwnContent(cwd, commit, defaultTip, differing),
  ].filter(candidate => candidate.paths.length > 0);
  if (stray.length === 0) {
    return;
  }
  const named = stray.map(({ sha, subject, carry }) => `  ${sha} ${subject}\n    carry it with: ${carry}`);
  const paths = [...new Set(stray.flatMap(candidate => candidate.paths))];
  throw new PromotionRefused("stray-commit",
    `${defaultBranch} holds commits that ${developmentBranch} lacks and that change more than ${GENERATED_README}:\n`
    + `${named.join("\n")}\n`
    + `paths: ${paths.join(", ")}\n`
    + `carry each onto ${developmentBranch} and push it there; the next promotion then lands`);
}

/** The commit's tree with the README resolved to the default branch's own copy, or removed where it has none. */
function treeWithDefaultReadme(cwd: string, commit: string, defaultTip: string): string {
  const scratch = mkdtempSync(join(tmpdir(), "promote-index-"));
  const env = { ...process.env, GIT_INDEX_FILE: join(scratch, "index") };
  try {
    git(cwd, ["read-tree", commit], env);
    const entry = git(cwd, ["ls-tree", defaultTip, "--", GENERATED_README]);
    if (entry === "") {
      git(cwd, ["update-index", "--force-remove", "--", GENERATED_README], env);
    } else {
      const [mode, , blob] = entry.split(/\s+/);
      git(cwd, ["update-index", "--add", "--cacheinfo", `${mode},${blob},${GENERATED_README}`], env);
    }
    return git(cwd, ["write-tree"], env);
  } finally {
    rmSync(scratch, { recursive: true, force: true });
  }
}

/** Never forced: the server refusing a non-fast-forward is what stops two racing promotions both landing. */
function pushTo(cwd: string, commit: string, branch: string): void {
  try {
    git(cwd, ["push", "origin", `${commit}:refs/heads/${branch}`]);
  } catch (error) {
    throw new PromotionRefused("push-refused",
      `the push to ${branch} was refused, and ${branch} did not move; a race with another promotion is settled by `
      + `the next push. git said:\n${stderrOf(error)}`);
  }
}

function promoteIntoDefault(cwd: string, options: Options, commit: string): string {
  const { defaultBranch, developmentBranch } = options;
  const developmentTip = remoteTip(cwd, developmentBranch);
  const defaultTip = remoteTip(cwd, defaultBranch);
  if (!isAncestor(cwd, commit, developmentTip)) {
    throw new PromotionRefused("not-on-development",
      `${commit} is not on ${developmentBranch}, and only a commit there is promoted`);
  }
  if (isAncestor(cwd, commit, defaultTip)) {
    console.log(`${defaultBranch} already contains ${commit}`);
    return defaultTip;
  }
  refuseStrayCommits(cwd, defaultTip, commit, developmentTip, defaultBranch, developmentBranch);
  const tree = treeWithDefaultReadme(cwd, commit, defaultTip);
  const short = git(cwd, ["rev-parse", "--short", commit]);
  const merge = git(cwd, ["commit-tree", tree, "-p", defaultTip, "-p", commit,
    "-m", `chore: merge ${short} into ${defaultBranch}`]);
  if (!options.hold) pushTo(cwd, merge, defaultBranch);
  console.log(`${options.hold ? "held the promotion of" : "promoted"} ${commit} into ${defaultBranch} as ${merge}`);
  return merge;
}

function promoteIntoDevelopment(cwd: string, options: Options, commit: string): string {
  const { developmentBranch } = options;
  const developmentTip = remoteTip(cwd, developmentBranch);
  if (isAncestor(cwd, commit, developmentTip)) {
    console.log(`${developmentBranch} already contains ${commit}`);
    return developmentTip;
  }
  if (!isAncestor(cwd, developmentTip, commit)) {
    throw new PromotionRefused("not-a-descendant",
      `${commit} does not descend from ${developmentBranch}, so ${developmentBranch} cannot fast-forward to it; `
      + `tag a commit made on top of ${developmentBranch}`);
  }
  pushTo(cwd, commit, developmentBranch);
  console.log(`fast-forwarded ${developmentBranch} to ${commit}`);
  return commit;
}

/** Answers the target branch's tip after the promotion, which is unchanged when it already contained the commit. */
export function promote(cwd: string, options: Options): string {
  fetch(cwd);
  const commit = git(cwd, ["rev-parse", "--verify", `${options.commit}^{commit}`]);
  return options.into === "development"
    ? promoteIntoDevelopment(cwd, options, commit)
    : promoteIntoDefault(cwd, options, commit);
}

export function optionsFromEnv(cwd: string, env: NodeJS.ProcessEnv): Options {
  const into = env.INTO || "default";
  if (into !== "default" && into !== "development") {
    throw new Error(`into must be default or development, got '${into}'`);
  }
  const defaultBranch = resolveDefaultBranch(cwd, env.DEFAULT_BRANCH ?? "");
  return {
    defaultBranch,
    developmentBranch: resolveDevelopmentBranch(env.DEVELOPMENT_BRANCH ?? "", env.DEVELOPMENT_BRANCH_VARIABLE ?? "",
      defaultBranch),
    commit: env.COMMIT ?? "",
    into,
    ...(env.HOLD === "true" ? { hold: true } : {}),
  };
}

function runStep(env: NodeJS.ProcessEnv): void {
  const cwd = process.cwd();
  const options = optionsFromEnv(cwd, env);
  console.log(`default branch ${options.defaultBranch}, development branch ${options.developmentBranch}`);
  if (env.STEP === "decide") {
    const decision = decide(cwd, options,
      { name: env.EVENT_NAME ?? "", ref: env.EVENT_REF ?? "", sha: env.EVENT_SHA ?? "" });
    console.log(decision.acts ? decision.reason : `::notice::promotion skipped: ${decision.reason}`);
    appendFileSync(env.GITHUB_OUTPUT ?? "", `acts=${decision.acts}\ncommit=${decision.commit ?? ""}\n`);
    return;
  }
  const tip = promote(cwd, options);
  if (options.hold && !isAncestor(cwd, tip, remoteTip(cwd, options.defaultBranch))) {
    appendFileSync(env.GITHUB_OUTPUT ?? "", `held=${tip}\n`);
  }
}

if (process.argv[1] && import.meta.filename === process.argv[1]) {
  try {
    runStep(process.env);
  } catch (error) {
    const kind = error instanceof PromotionRefused ? `${error.kind}: ` : "";
    const message = error instanceof Error ? error.message : String(error);
    console.log(`::error::${kind}${message.replaceAll("%", "%25").replaceAll("\r", "%0D").replaceAll("\n", "%0A")}`);
    process.exit(1);
  }
}
