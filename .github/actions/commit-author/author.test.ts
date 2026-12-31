import { execFileSync, spawnSync } from "node:child_process";
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { pathToFileURL } from "node:url";
import { afterEach, describe, expect, it } from "vitest";

const BOT = { name: "github-actions[bot]", email: "41898282+github-actions[bot]@users.noreply.github.com" };
const PERSON = { name: "octocat", email: "1+octocat@users.noreply.github.com" };
const OWNER = { account: "105643708", name: "intisy (Finn Birich)", email: "finn@birich.de" };

const script = execFileSync(process.execPath,
  [".github/self-test/step-run.ts", ".github/actions/commit-author/action.yml", "steps", "Name the author"],
  { encoding: "utf8" });

const scratch: string[] = [];

afterEach(() => {
  scratch.splice(0).forEach(path => rmSync(path, { recursive: true, force: true }));
});

function folder(): string {
  const path = mkdtempSync(join(tmpdir(), "commit-author-"));
  scratch.push(path);
  return path;
}

function git(cwd: string, args: string[], input?: string): string {
  return execFileSync("git", args, { cwd, input, encoding: "utf8", stdio: "pipe" }).trim();
}

/** Written as a raw object, since `git commit` would tidy the very names these tests are about. */
function commit(cwd: string, author: { name: string; email: string }): void {
  const tree = git(cwd, ["mktree"], "");
  const parent = spawnSync("git", ["rev-parse", "--verify", "--quiet", "HEAD"], { cwd, encoding: "utf8" }).stdout.trim();
  const who = `${author.name} <${author.email}> 1700000000 +0000`;
  const object = `tree ${tree}\n${parent ? `parent ${parent}\n` : ""}author ${who}\ncommitter ${who}\n\nchange\n`;
  const sha = git(cwd, ["hash-object", "-t", "commit", "-w", "--stdin", "--literally"], object);
  git(cwd, ["update-ref", "HEAD", sha]);
}

function repository(...authors: { name: string; email: string }[]): string {
  const cwd = folder();
  git(cwd, ["init", "--quiet", "--initial-branch=main"]);
  authors.forEach(author => commit(cwd, author));
  return cwd;
}

function nameAuthor(cwd: string, actor: string, account = "7") {
  const environment = join(folder(), "environment");
  writeFileSync(environment, "");
  const result = spawnSync("bash", ["-c", script], {
    cwd,
    encoding: "utf8",
    env: {
      ...process.env,
      ACTOR: actor,
      ACTOR_ID: account,
      REF: "HEAD",
      GITHUB_ENV: environment,
      GITHUB_ACTION_PATH: resolve(".github/actions/commit-author"),
    },
  });
  return { status: result.status, output: result.stdout, written: readFileSync(environment, "utf8") };
}

function variables(name: string, email: string): string {
  return `GIT_AUTHOR_NAME=${name}\nGIT_AUTHOR_EMAIL=${email}\n`;
}

describe("commit-author", () => {
  it("names a person who triggered the run, in the noreply form", () => {
    const result = nameAuthor(repository(PERSON), "somebody");

    expect(result.written).toBe(variables("somebody", "7+somebody@users.noreply.github.com"));
  });

  it("names a listed account that triggered the run by its listed name and address", () => {
    const result = nameAuthor(repository(PERSON), "intisy", OWNER.account);

    expect(result.written).toBe(variables(OWNER.name, OWNER.email));
  });

  it("names a listed account by its listed address where it authored under its noreply form", () => {
    const unlisted = { name: "intisy", email: `${OWNER.account}+intisy@users.noreply.github.com` };

    const result = nameAuthor(repository(PERSON, unlisted, BOT), BOT.name);

    expect(result.written).toBe(variables(OWNER.name, OWNER.email));
  });

  it("names the newest author who is no bot where a bot triggered the run", () => {
    const older = { name: "older", email: "older@example.com" };
    const assistant = { name: "Claude", email: "noreply@anthropic.com" };

    const result = nameAuthor(repository(older, PERSON, assistant, BOT), BOT.name);

    expect(result.written).toBe(variables(PERSON.name, PERSON.email));
  });

  it("passes over the bot under the name and address it has without its suffix", () => {
    const unmarked = { name: "github-actions", email: "41898282+github-actions@users.noreply.github.com" };

    const result = nameAuthor(repository(PERSON, unmarked), BOT.name);

    expect(result.written).toBe(variables(PERSON.name, PERSON.email));
  });

  it("finds that author behind the one commit of a shallow checkout", () => {
    const origin = repository(PERSON, BOT);
    const clone = folder();
    git(clone, ["clone", "--quiet", "--depth=1", pathToFileURL(origin).href, "."]);

    const result = nameAuthor(clone, BOT.name);

    expect(result.written).toBe(variables(PERSON.name, PERSON.email));
  });

  it("refuses where only bots authored the branch", () => {
    const result = nameAuthor(repository(BOT, BOT), BOT.name);

    expect(result.status).toBe(1);
    expect(result.output).toContain("::error::");
    expect(result.written).toBe("");
  });

  it("keeps a line break in an author's name from setting another variable", () => {
    const hostile = { name: "octo\rGIT_COMMITTER_NAME=intruder", email: PERSON.email };

    const result = nameAuthor(repository(hostile), BOT.name);

    expect(result.written).toBe(variables("octoGIT_COMMITTER_NAME=intruder", PERSON.email));
  });
});
