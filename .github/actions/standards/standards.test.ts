import { execFileSync, spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, symlinkSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { afterEach, beforeEach, describe, expect, it } from "vitest";
import { type Finding, renderFinding } from "./finding.ts";
import { type RepositoryReader, UnreadableRepositoryError } from "./repository-reader.ts";
import { checkStandards, isWorkingBranchPush } from "./standards.ts";
import { type ToolTable, parseToolTable } from "./tools.ts";

const REGISTRY = "github:100";
const LINKED = "github:200";
const REGISTRY_ID = `git:${"a".repeat(40)}`;
const LINKED_ID = `git:${"b".repeat(40)}`;
const TOOL_SOURCE = { repository: "example/tool", commit: "c".repeat(40) };

const DOCS = "---\ncheck:\n  - tool: prose\n    findings: [dead-link]\n  - tool: layout\n---\n# docs\n";
const NAMING = "---\ncheck:\n  - tool: layout\n---\n# naming\n";
const BUILDS = "---\nunchecked: no migrator exists yet\ntask: ORG-11\n---\n# builds\n";
const INTERFACES = [
  "---",
  "check:",
  "  - tool: prose",
  "link:",
  `  id: ${LINKED_ID}`,
  `  at: [${LINKED}]`,
  "  path: docs/standard.md",
  "---",
  "# interfaces",
  "",
].join("\n");

const TABLE: ToolTable = parseToolTable(
  JSON.stringify({ prose: { ranBy: "example/prose.yml" }, layout: { ranBy: "example/layout.yml" } }),
);

type Files = Record<string, string>;

/** Serves the given repositories by place; a place it does not know is unreadable, as a private one is without access. */
function readerOf(repositories: Record<string, Files>, archive?: Buffer): RepositoryReader {
  return {
    async file(places, path) {
      const known = places.find((place) => place in repositories);
      if (known === undefined) throw new UnreadableRepositoryError(`${places.join(", ")} could not be read`);
      return repositories[known][path];
    },
    async archive() {
      if (archive === undefined) throw new Error("no archive is served");
      return archive;
    },
  };
}

function declaring(...names: string[]): string {
  return JSON.stringify({ format: 4, standards: names.map((name) => ({ name, version: 1, oldest: 1 })) });
}

function addressed(number: string): object {
  return { url: "https://host.invalid/example/repo.git", number };
}

function implementing(id: string, at: string, ...standards: unknown[]): object {
  return { id, at: [addressed(at)], standards };
}

function follows(name: string): object {
  return { name, version: 1 };
}

const linkedFiles: Files = { "repo.json": declaring("interfaces"), "docs/standard.md": "# interfaces\n" };

const registry: Files = {
  "repo.json": declaring("docs", "naming", "builds"),
  "definitions/README.md": "- [docs](docs.md)\n- [naming](naming.md)\n- [builds](builds.md)\n- [interfaces](interfaces.md)\n",
  "definitions/docs.md": DOCS,
  "definitions/naming.md": NAMING,
  "definitions/builds.md": BUILDS,
  "definitions/interfaces.md": INTERFACES,
};

let work: string;

beforeEach(() => {
  work = mkdtempSync(join(tmpdir(), "standards-"));
  mkdirSync(join(work, "repository"));
});

afterEach(() => rmSync(work, { recursive: true, force: true }));

function place(files: Files): void {
  for (const [path, text] of Object.entries(files)) {
    const target = join(work, "repository", path);
    mkdirSync(join(target, ".."), { recursive: true });
    writeFileSync(target, text);
  }
}

type Overrides = { table?: ToolTable; registryCheck?: boolean; workingBranchPush?: boolean };

function check(reader: RepositoryReader, overrides: Overrides = {}): Promise<Finding[]> {
  return checkStandards(
    {
      repositoryPath: join(work, "repository"),
      temporaryPath: work,
      registryCheck: overrides.registryCheck ?? false,
      workingBranchPush: overrides.workingBranchPush ?? false,
    },
    overrides.table ?? TABLE,
    reader,
  );
}

function checkImplementing(entries: unknown[], reader: RepositoryReader, overrides?: Overrides): Promise<Finding[]> {
  place({ "repo.json": JSON.stringify({ format: 4, implements: entries }) });
  return check(reader, overrides);
}

function messages(findings: Finding[], level: Finding["level"]): string[] {
  return findings.filter((finding) => finding.level === level).map((finding) => finding.message);
}

describe("the standards a repo implements", () => {
  const known = readerOf({ [REGISTRY]: registry, [LINKED]: linkedFiles });

  it("takes exactly the tools the definitions name, each once however many name it", async () => {
    const findings = await checkImplementing(
      [implementing(REGISTRY_ID, REGISTRY, follows("docs"), follows("naming"))],
      known,
    );

    expect(messages(findings, "error")).toEqual([]);
    expect(messages(findings, "notice")).toEqual([
      "prose is not run here: docs relies on example/prose.yml",
      "layout is not run here: docs, naming relies on example/layout.yml",
    ]);
  });

  it("runs nothing for a waived standard and reports it", async () => {
    const waived = { name: "docs", waived: "client work" };
    const findings = await checkImplementing([implementing(REGISTRY_ID, REGISTRY, waived)], known);

    expect(findings).toEqual([{ level: "notice", message: "docs is waived" }]);
  });

  it("reports an unchecked standard with its task and runs nothing", async () => {
    const findings = await checkImplementing([implementing(REGISTRY_ID, REGISTRY, follows("builds"))], known);

    expect(findings).toEqual([{ level: "notice", message: "builds is unchecked (task ORG-11)" }]);
  });

  it("fails on a tool word missing from the table, an inherited property name included", async () => {
    for (const word of ["absent", "constructor"]) {
      const reader = readerOf({
        [REGISTRY]: { ...registry, "definitions/docs.md": `---\ncheck:\n  - tool: ${word}\n---\n` },
      });
      const findings = await checkImplementing([implementing(REGISTRY_ID, REGISTRY, follows("docs"))], reader);

      expect(messages(findings, "error")).toEqual([expect.stringContaining("docs names a tool that is not in tools.json")]);
    }
  });

  it("fails on a name its registry holds no definition of", async () => {
    const findings = await checkImplementing([implementing(REGISTRY_ID, REGISTRY, follows("absent"))], known);

    expect(messages(findings, "error")).toEqual([expect.stringContaining("absent (definitions/absent.md): its registry holds no such definition")]);
  });

  it("follows a link to the repo that declares the standard", async () => {
    const findings = await checkImplementing([implementing(REGISTRY_ID, REGISTRY, follows("interfaces"))], known);

    expect(messages(findings, "error")).toEqual([]);
    expect(messages(findings, "notice")).toEqual(["prose is not run here: interfaces relies on example/prose.yml"]);
  });

  it("finds the definition of a standard implemented at the linked repo itself", async () => {
    const findings = await checkImplementing(
      [
        implementing(REGISTRY_ID, REGISTRY, { name: "docs", waived: "none" }),
        implementing(LINKED_ID, LINKED, follows("interfaces")),
      ],
      known,
    );

    expect(messages(findings, "error")).toEqual([]);
    expect(messages(findings, "notice")).toContain("prose is not run here: interfaces relies on example/prose.yml");
  });

  it("fails on a link whose repo does not declare the name", async () => {
    const reader = readerOf({ [REGISTRY]: registry, [LINKED]: { "repo.json": declaring("other") } });
    const findings = await checkImplementing([implementing(REGISTRY_ID, REGISTRY, follows("interfaces"))], reader);

    expect(messages(findings, "error")).toEqual([expect.stringContaining("the repo it links declares no such standard")]);
  });

  it("reports a standard whose repo is no registry and which none links, running nothing", async () => {
    const reader = readerOf({ [LINKED]: { "repo.json": declaring("kit") } });
    const findings = await checkImplementing([implementing(LINKED_ID, LINKED, follows("kit"))], reader);

    expect(findings).toEqual([{ level: "notice", message: expect.stringContaining("no registry") }]);
  });

  it("fails on an unreadable registry on a working branch push and warns elsewhere", async () => {
    const entries = [implementing(REGISTRY_ID, REGISTRY, follows("docs"))];

    const pushed = await checkImplementing(entries, readerOf({}), { workingBranchPush: true });
    const elsewhere = await checkImplementing(entries, readerOf({}));

    expect(pushed).toEqual([{ level: "error", message: expect.stringContaining("could not be read") }]);
    expect(elsewhere).toEqual([{ level: "warning", message: expect.stringContaining("could not be read") }]);
  });

  it("refuses a repository path that does not exist or is a file", async () => {
    const path = join(work, "repository");
    rmSync(path, { recursive: true });
    const absent = await check(readerOf({}));
    writeFileSync(path, "");
    const file = await check(readerOf({}));

    for (const findings of [absent, file]) {
      expect(findings).toEqual([{ level: "error", message: expect.stringContaining("is not a directory") }]);
    }
  });

  it("finds nothing to check in a repo that has no repo.json or implements no standard", async () => {
    expect(await check(readerOf({}))).toEqual([{ level: "notice", message: "this repo implements no standard" }]);
    expect(await checkImplementing([], readerOf({}))).toHaveLength(1);
  });

  it("refuses a repo.json it cannot read the implemented standards of", async () => {
    const entry = { id: REGISTRY_ID, at: [addressed(REGISTRY)] };
    const unreadable = [
      [{ ...entry, version: 3 }],
      [{ ...entry, standards: [] }],
      [{ ...entry, standards: [{ name: "docs" }] }],
      [{ ...entry, standards: [{ name: "../docs", version: 1 }] }],
      [{ ...entry, at: [], standards: [follows("docs")] }],
      [{ ...entry, at: [REGISTRY], standards: [follows("docs")] }],
      "docs",
    ];
    for (const entries of unreadable) {
      const findings = await checkImplementing(entries as unknown[], known);

      expect(messages(findings, "error"), JSON.stringify(entries)).toHaveLength(1);
    }
  });
});

describe("what a consumer's public log says", () => {
  const SECRET = "confidential";
  const link = (id: string, at: string, path: string): string =>
    `check:\n  - tool: prose\nlink:\n  id: ${id}\n  at: ["${at}"]\n  path: ${path}`;

  async function log(frontMatter: string, linked: Files = linkedFiles): Promise<string> {
    const definition = `---\n${frontMatter}\n---\n# ${SECRET}\n`;
    const reader = readerOf({ [REGISTRY]: { ...registry, "definitions/docs.md": definition }, [LINKED]: linked });
    const findings = await checkImplementing([implementing(REGISTRY_ID, REGISTRY, follows("docs"))], reader);
    return findings.map(renderFinding).join("\n");
  }

  it.each([
    ["an unchecked reason", `unchecked: ${SECRET}\ntask: ORG-1`, "docs is unchecked (task ORG-1)"],
    ["a check's findings", `check:\n  - tool: prose\n    findings: [${SECRET}]`, "docs relies on"],
    ["a tool the table lacks", `check:\n  - tool: ${SECRET}`, "docs names a tool that is not in tools.json"],
    ["an unknown field", `${SECRET}: x`, "malformed front matter"],
    ["an unknown field within check", `check:\n  - tool: prose\n    ${SECRET}: x`, 'malformed "check"'],
    ["a string that is not plain", `unchecked: ${SECRET}: x\ntask: ORG-1`, 'malformed "unchecked"'],
    ["a line that is no entry", `check:\n  ${SECRET}`, 'malformed "check"'],
    ["a syntax error under an unknown field", `${SECRET}: "`, "malformed front matter"],
    ["a malformed task", `unchecked: x\ntask: ${SECRET} x`, 'malformed "task"'],
    ["a link's id", link(SECRET, LINKED, "a.md"), 'malformed "link"'],
    ["a link's path", link(LINKED_ID, LINKED, `../${SECRET}`), 'malformed "link"'],
    ["an unreadable linked repo", link(LINKED_ID, `github:${SECRET}`, "a.md"), "could not be read"],
  ])("withholds %s, naming the standard", async (_case, frontMatter, state) => {
    const output = await log(frontMatter);

    expect(output).not.toContain(SECRET);
    expect(output).not.toContain(LINKED_ID);
    expect(output).toContain("docs");
    expect(output).toContain(state);
  });

  it("withholds what a linked repo declares, well formed or not", async () => {
    const linkToRepository = link(LINKED_ID, LINKED, "docs/standard.md");
    for (const repositoryJson of [declaring(SECRET), `{ ${SECRET}`]) {
      const output = await log(linkToRepository, { "repo.json": repositoryJson });

      expect(output).toMatch(/^::error::docs /);
      expect(output).not.toContain(SECRET);
      expect(output).not.toContain(LINKED_ID);
    }
  });
});

describe("a tool run here", () => {
  const SCRIPT = [
    'import { appendFileSync, readFileSync } from "node:fs";',
    'appendFileSync(process.argv[2], `${process.env.STANDARDS_TOKEN ?? "no token"}\\n`);',
    'process.exit(JSON.parse(readFileSync("repo.json", "utf8")).refused === true ? 1 : 0);',
  ].join("\n");

  function pack(): Buffer {
    mkdirSync(join(work, "packed", "example-tool"), { recursive: true });
    writeFileSync(join(work, "packed", "example-tool", "check.mjs"), SCRIPT);
    execFileSync("tar", ["-czf", "tool.tar.gz", "example-tool"], { cwd: join(work, "packed") });
    return readFileSync(join(work, "packed", "tool.tar.gz"));
  }

  function tableRunning(sha256: string): ToolTable {
    const runnable = { source: TOOL_SOURCE, sha256, run: ["node", "{tool}/check.mjs", join(work, "ran")] };
    return parseToolTable(JSON.stringify({ prose: runnable, layout: runnable }));
  }

  function sha256Of(bytes: Buffer): string {
    return createHash("sha256").update(bytes).digest("hex");
  }

  async function runLayout(repositoryJson: object, archive: Buffer, sha256: string): Promise<Finding[]> {
    const entries = [implementing(REGISTRY_ID, REGISTRY, follows("docs"), follows("naming"))];
    place({ "repo.json": JSON.stringify({ format: 4, implements: entries, ...repositoryJson }) });
    const bothOnLayout = { ...registry, "definitions/docs.md": NAMING };
    return check(readerOf({ [REGISTRY]: bothOnLayout }, archive), { table: tableRunning(sha256) });
  }

  it("is unpacked and run once in the repo, without the token", async () => {
    const archive = pack();
    process.env.STANDARDS_TOKEN = "secret";
    try {
      const findings = await runLayout({}, archive, sha256Of(archive));

      expect(findings).toEqual([{ level: "notice", message: expect.stringContaining("layout passed") }]);
      expect(readFileSync(join(work, "ran"), "utf8")).toBe("no token\n");
    } finally {
      delete process.env.STANDARDS_TOKEN;
    }
  });

  it("fails the job when it refuses the repo", async () => {
    const archive = pack();
    const findings = await runLayout({ refused: true }, archive, sha256Of(archive));

    expect(messages(findings, "error")).toEqual([expect.stringContaining("layout failed (exit 1)")]);
  });

  it("is never run when its archive is not the one pinned", async () => {
    const findings = await runLayout({}, pack(), "0".repeat(64));

    expect(messages(findings, "error")).toEqual([expect.stringContaining("0".repeat(64))]);
    expect(existsSync(join(work, "ran"))).toBe(false);
  });

  it("fails the job when its archive cannot be fetched, on any branch", async () => {
    place({ "repo.json": JSON.stringify({ implements: [implementing(REGISTRY_ID, REGISTRY, follows("naming"))] }) });
    const findings = await check(readerOf({ [REGISTRY]: registry }), { table: tableRunning("0".repeat(64)) });

    expect(messages(findings, "error")).toEqual([expect.stringContaining("no archive is served")]);
  });
});

describe("the registry check", () => {
  const linked = readerOf({ [LINKED]: linkedFiles });

  async function refusals(changes: Files, reader = linked, removed: string[] = []): Promise<string[]> {
    const files = Object.fromEntries(
      Object.entries({ ...registry, ...changes }).filter(([path]) => !removed.includes(path)),
    );
    place(files);
    return messages(await check(reader, { registryCheck: true }), "error");
  }

  it("passes a whole registry and reports its unchecked standard", async () => {
    place(registry);
    const findings = await check(linked, { registryCheck: true });

    expect(messages(findings, "error")).toEqual([]);
    expect(messages(findings, "notice")).toContain(
      "definitions/builds.md is unchecked: no migrator exists yet (task ORG-11)",
    );
  });

  it("refuses a repo.json name with no definition", async () => {
    expect(await refusals({ "repo.json": declaring("docs", "naming", "builds", "pins") })).toEqual([
      expect.stringContaining('names "pins", and definitions/pins.md does not exist'),
    ]);
  });

  it("refuses a definition neither named in repo.json nor carrying a link", async () => {
    expect(await refusals({ "repo.json": declaring("docs", "naming") })).toEqual([
      expect.stringContaining("definitions/builds.md is neither named in repo.json nor carries a link"),
    ]);
  });

  it("refuses a link whose repo does not declare the name at its tip", async () => {
    const reader = readerOf({ [LINKED]: { "repo.json": declaring("other") } });

    expect(await refusals({}, reader)).toEqual([expect.stringContaining('declares no standard "interfaces"')]);
  });

  it("refuses a link whose path the linked repo does not hold at its tip", async () => {
    const reader = readerOf({ [LINKED]: { "repo.json": declaring("interfaces") } });

    expect(await refusals({}, reader)).toEqual([
      expect.stringContaining(`definitions/interfaces.md: its link's repo ${LINKED_ID} holds no docs/standard.md`),
    ]);
  });

  it("refuses a tool missing from the table", async () => {
    expect(await refusals({ "definitions/naming.md": "---\ncheck:\n  - tool: absent\n---\n" })).toEqual([
      expect.stringContaining('"absent", which is not in tools.json'),
    ]);
  });

  it("refuses a definition with neither check nor unchecked and task", async () => {
    for (const text of ["# naming\n", "---\n---\n", "---\nunchecked: later\n---\n", "---\ntask: ORG-1\n---\n"]) {
      expect(await refusals({ "definitions/naming.md": text }), text).toEqual([
        expect.stringContaining("definitions/naming.md"),
      ]);
    }
  });

  it("refuses a definition absent from the index, another name's ending not counting as it", async () => {
    const index = "- [docs](docs.md)\n- [builds](builds.md)\n- [interfaces](interfaces.md)\n- [x](file-naming.md)\n";

    expect(await refusals({ "definitions/README.md": index })).toEqual([
      expect.stringContaining("definitions/naming.md is absent from definitions/README.md"),
    ]);
  });

  it("refuses a registry with no index, no definitions or no repo.json", async () => {
    expect(await refusals({}, linked, ["definitions/README.md"])).toHaveLength(4);
    rmSync(join(work, "repository", "definitions"), { recursive: true });
    expect(messages(await check(linked, { registryCheck: true }), "error")).not.toEqual([]);
    rmSync(join(work, "repository", "repo.json"));
    expect(messages(await check(linked, { registryCheck: true }), "error")).not.toEqual([]);
  });

  it("warns of a linked repo it cannot read, and fails on a working branch push", async () => {
    place(registry);

    const elsewhere = await check(readerOf({}), { registryCheck: true });
    const pushed = await check(readerOf({}), { registryCheck: true, workingBranchPush: true });

    expect(messages(elsewhere, "error")).toEqual([]);
    expect(messages(elsewhere, "warning")).toEqual([expect.stringContaining("could not be read")]);
    expect(messages(pushed, "error")).toEqual([expect.stringContaining("could not be read")]);
  });

  it("is off unless asked for", async () => {
    place({ "repo.json": declaring("pins") });

    expect(messages(await check(linked), "error")).toEqual([]);
  });
});

describe("the tool table", () => {
  const runnable = { source: TOOL_SOURCE, sha256: "0".repeat(64), run: ["node"] };

  it("reads the committed table", () => {
    const table = parseToolTable(readFileSync(join(import.meta.dirname, "tools.json"), "utf8"));

    expect([...table.keys()]).toEqual(["naula", "tarn", "shared-ci", "neutral-core"]);
    expect(table.get("shared-ci")).toEqual({ ranBy: "intisy/workflows/.github/workflows/test.yml" });
  });

  it("refuses an entry that is neither shape, both, or not pinned in full", () => {
    const refused = [
      {},
      { ranBy: "" },
      { ...runnable, ranBy: "example/a.yml" },
      { ...runnable, sha256: "0" },
      { ...runnable, run: [] },
      { ...runnable, source: { ...TOOL_SOURCE, commit: "main" } },
      { ...runnable, source: { ...TOOL_SOURCE, repository: "../tool" } },
    ];
    for (const entry of refused) {
      expect(() => parseToolTable(JSON.stringify({ prose: entry })), JSON.stringify(entry)).toThrow(/tools\.json prose/);
    }
  });
});

describe("the run as the step makes it", () => {
  it("takes only a push to the default or the development branch for a working branch push", () => {
    const branches = ["main", "development"];

    expect(isWorkingBranchPush("push", "refs/heads/development", branches)).toBe(true);
    expect(isWorkingBranchPush("push", "refs/heads/main", branches)).toBe(true);
    expect(isWorkingBranchPush("push", "refs/heads/feature", branches)).toBe(false);
    expect(isWorkingBranchPush("push", "refs/tags/main", branches)).toBe(false);
    expect(isWorkingBranchPush("pull_request", "refs/heads/main", branches)).toBe(false);
    expect(isWorkingBranchPush("push", "refs/heads/", [""])).toBe(false);
  });

  it("escapes a finding, so text read from a registry can start no workflow command", () => {
    expect(renderFinding({ level: "notice", message: "50%\r\n::error::x" })).toBe("::notice::50%25%0D%0A::error::x");
  });

  function runStep(script = join(import.meta.dirname, "standards.ts")): { status: number | null; output: string } {
    const result = spawnSync(process.execPath, [script], {
      env: { ...process.env, REPOSITORY_PATH: join(work, "repository"), STANDARDS_REGISTRY: "false", RUNNER_TEMP: work },
      encoding: "utf8",
    });
    return { status: result.status, output: result.stdout };
  }

  it("exits 0 with nothing to check and 1 on an error", () => {
    expect(runStep()).toEqual({ status: 0, output: "::notice::this repo implements no standard\n" });

    place({ "repo.json": "{" });
    const failed = runStep();

    expect(failed.status).toBe(1);
    expect(failed.output).toMatch(/^::error::repo\.json/);
  });

  it("runs when it is started through a link to its directory", () => {
    symlinkSync(import.meta.dirname, join(work, "linked"), "junction");
    place({ "repo.json": "{" });

    expect(runStep(join(work, "linked", "standards.ts")).status).toBe(1);
  });
});
