import { execFileSync, spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import { mkdirSync, mkdtempSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import type { RepositoryReader } from "./repository-reader.ts";

export type RunnableTool = { source: { repository: string; commit: string }; sha256: string; run: string[] };
export type ToolRunElsewhere = { ranBy: string };
export type Tool = RunnableTool | ToolRunElsewhere;
export type ToolTable = Map<string, Tool>;
export type ToolPaths = { repositoryPath: string; temporaryPath: string };

type UnprovenTool = Partial<RunnableTool & ToolRunElsewhere>;

const TOOL_DIRECTORY = "{tool}";
const REPOSITORY = /^[A-Za-z0-9][A-Za-z0-9-]*\/[A-Za-z0-9_-][A-Za-z0-9._-]*$/;
const COMMIT = /^[0-9a-f]{40}$/;
const SHA256 = /^[0-9a-f]{64}$/;

function isFilled(value: unknown): value is string {
  return typeof value === "string" && value !== "";
}

function isRunElsewhere(entry: UnprovenTool): entry is ToolRunElsewhere {
  return isFilled(entry.ranBy) && Object.keys(entry).length === 1;
}

function isRunnable(entry: UnprovenTool): entry is RunnableTool {
  return (
    entry.ranBy === undefined &&
    REPOSITORY.test(entry.source?.repository ?? "") &&
    COMMIT.test(entry.source?.commit ?? "") &&
    SHA256.test(entry.sha256 ?? "") &&
    Array.isArray(entry.run) &&
    entry.run.length > 0 &&
    entry.run.every(isFilled)
  );
}

export function parseToolTable(text: string): ToolTable {
  const table: ToolTable = new Map();
  for (const [word, entry] of Object.entries(JSON.parse(text) as Record<string, UnprovenTool>)) {
    if (!isRunElsewhere(entry) && !isRunnable(entry)) {
      throw new Error(`tools.json ${word} is neither { ranBy } nor { source: { repository, commit }, sha256, run }`);
    }
    table.set(word, entry);
  }
  return table;
}

function unpack(archive: Buffer, temporaryPath: string): string {
  const workPath = mkdtempSync(join(temporaryPath, "standards-tool-"));
  writeFileSync(join(workPath, "tool.tar.gz"), archive);
  mkdirSync(join(workPath, "tool"));
  execFileSync("tar", ["-xzf", "tool.tar.gz", "-C", "tool", "--strip-components=1"], { cwd: workPath });
  return join(workPath, "tool");
}

function environmentWithoutToken(): NodeJS.ProcessEnv {
  const environment = { ...process.env };
  delete environment.STANDARDS_TOKEN;
  return environment;
}

/** Runs a tool in the repo under test, `{tool}` in an argument being where it is unpacked; throws unless it exits 0. */
export async function runTool(tool: RunnableTool, reader: RepositoryReader, paths: ToolPaths): Promise<void> {
  const { repository, commit } = tool.source;
  const archive = await reader.archive(repository, commit);
  const sha256 = createHash("sha256").update(archive).digest("hex");
  if (sha256 !== tool.sha256) {
    throw new Error(`${repository} at ${commit} has the sha256 ${sha256}, and tools.json pins ${tool.sha256}`);
  }
  const toolPath = unpack(archive, paths.temporaryPath);
  const [program, ...programArguments] = tool.run.map((argument) => argument.replaceAll(TOOL_DIRECTORY, toolPath));
  const result = spawnSync(program, programArguments, {
    cwd: paths.repositoryPath,
    env: environmentWithoutToken(),
    stdio: ["ignore", "inherit", "inherit"],
  });
  if (result.error !== undefined) throw result.error;
  if (result.status !== 0) throw new Error(`exit ${result.status ?? result.signal}`);
}
