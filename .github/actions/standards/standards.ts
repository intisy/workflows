/**
 * Runs the check of every standard the repository under test implements.
 *
 * A registry's definitions are read at its tip and only ever as data: a definition names a tool by a word, and what
 * the word runs is decided by `tools.json` beside this file, pinned by hash, never by the registry.
 */

import { existsSync, readFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { type Definition, parseDefinition } from "./definition.ts";
import { type Finding, findingOf, missingToolMessage, renderFinding, uncheckedFinding } from "./finding.ts";
import { INDEX_PATH, checkRegistry, definitionPath, requireLinkedDeclaration } from "./registry.ts";
import { type Implementation, type ImplementedStandard, parseRepositoryFile } from "./repository-file.ts";
import { type RepositoryReader, createGitHubReader } from "./repository-reader.ts";
import { type ToolTable, parseToolTable, runTool } from "./tools.ts";

export type Settings = {
  repositoryPath: string;
  temporaryPath: string;
  registryCheck: boolean;
  workingBranchPush: boolean;
};

type Judged = { findings: Finding[]; tools: string[] };

function readImplementations(repositoryPath: string): Implementation[] {
  const path = join(repositoryPath, "repo.json");
  return existsSync(path) ? parseRepositoryFile(readFileSync(path, "utf8")).implementations : [];
}

/**
 * The definition in a registry this repo also implements whose link leads to `entry`: a standard held in its own repo
 * is implemented at that repo, while its definition stays in the registry.
 */
async function findLinkingDefinition(
  entry: Implementation,
  name: string,
  implementations: Implementation[],
  reader: RepositoryReader,
): Promise<Definition | undefined> {
  for (const other of implementations.filter((candidate) => candidate.id !== entry.id)) {
    const text = await reader.file(other.at, definitionPath(name));
    const definition = text === undefined ? undefined : parseDefinition(text);
    if (definition?.link?.id === entry.id) return definition;
  }
  return undefined;
}

async function findDefinition(
  entry: Implementation,
  name: string,
  implementations: Implementation[],
  reader: RepositoryReader,
): Promise<Definition | undefined> {
  const text = await reader.file(entry.at, definitionPath(name));
  if (text !== undefined) return parseDefinition(text);
  if ((await reader.file(entry.at, INDEX_PATH)) !== undefined) {
    throw new Error(`the registry holds no ${definitionPath(name)} at its tip`);
  }
  return findLinkingDefinition(entry, name, implementations, reader);
}

async function judgeStandard(
  entry: Implementation,
  standard: ImplementedStandard,
  implementations: Implementation[],
  reader: RepositoryReader,
): Promise<Judged> {
  const subject = `${entry.id} ${standard.name}`;
  if (standard.waived !== undefined) {
    return { findings: [{ level: "notice", message: `${subject} is waived: ${standard.waived}` }], tools: [] };
  }
  const definition = await findDefinition(entry, standard.name, implementations, reader);
  if (definition === undefined) {
    const message = `${subject} has no check to run: no registry this repo implements defines it`;
    return { findings: [{ level: "notice", message }], tools: [] };
  }
  if (definition.link !== undefined) await requireLinkedDeclaration(definition.link, standard.name, reader);
  const { verification } = definition;
  return verification.kind === "unchecked"
    ? { findings: [uncheckedFinding(subject, verification.reason, verification.task)], tools: [] }
    : { findings: [], tools: [...new Set(verification.tools)] };
}

async function runNamedTool(
  word: string,
  standards: string,
  settings: Settings,
  table: ToolTable,
  reader: RepositoryReader,
): Promise<Finding> {
  const tool = table.get(word);
  if (tool === undefined) return { level: "error", message: missingToolMessage(standards, word) };
  if ("ranBy" in tool) {
    return { level: "notice", message: `${word} is not run here: ${standards} relies on ${tool.ranBy}` };
  }
  try {
    await runTool(tool, reader, settings);
    return { level: "notice", message: `${word} passed: it checks ${standards}` };
  } catch (error) {
    return { level: "error", message: `${word} failed (${(error as Error).message}): it checks ${standards}` };
  }
}

async function checkImplemented(settings: Settings, table: ToolTable, reader: RepositoryReader): Promise<Finding[]> {
  const implementations = readImplementations(settings.repositoryPath);
  if (implementations.length === 0) return [{ level: "notice", message: "this repo implements no standard" }];
  const findings: Finding[] = [];
  const standardsByTool = new Map<string, string[]>();
  for (const entry of implementations) {
    for (const standard of entry.standards) {
      try {
        const judged = await judgeStandard(entry, standard, implementations, reader);
        findings.push(...judged.findings);
        for (const word of judged.tools) {
          standardsByTool.set(word, [...(standardsByTool.get(word) ?? []), standard.name]);
        }
      } catch (error) {
        findings.push(findingOf(`${entry.id} ${standard.name}`, error, settings.workingBranchPush));
      }
    }
  }
  for (const [word, standards] of standardsByTool) {
    findings.push(await runNamedTool(word, standards.join(", "), settings, table, reader));
  }
  return findings;
}

export async function checkStandards(
  settings: Settings,
  table: ToolTable,
  reader: RepositoryReader,
): Promise<Finding[]> {
  const { workingBranchPush } = settings;
  const registryFindings = settings.registryCheck
    ? await checkRegistry(settings.repositoryPath, { table, reader, workingBranchPush })
    : [];
  try {
    return [...registryFindings, ...(await checkImplemented(settings, table, reader))];
  } catch (error) {
    return [...registryFindings, { level: "error", message: (error as Error).message }];
  }
}

export function isWorkingBranchPush(event: string, ref: string, branches: string[]): boolean {
  return event === "push" && branches.some((branch) => branch !== "" && ref === `refs/heads/${branch}`);
}

async function main(environment: NodeJS.ProcessEnv): Promise<number> {
  const developmentBranch = environment.DEVELOPMENT_BRANCH ?? "";
  const workingBranches = [environment.DEFAULT_BRANCH ?? "", developmentBranch];
  const { GITHUB_EVENT_NAME: event = "", GITHUB_REF: ref = "" } = environment;
  const settings = {
    repositoryPath: resolve(environment.REPOSITORY_PATH ?? "."),
    temporaryPath: environment.RUNNER_TEMP ?? tmpdir(),
    registryCheck: environment.STANDARDS_REGISTRY === "true",
    workingBranchPush: isWorkingBranchPush(event, ref, workingBranches),
  };
  const reader = createGitHubReader({
    apiUrl: environment.GITHUB_API_URL ?? "https://api.github.com",
    token: environment.STANDARDS_TOKEN ?? "",
    developmentBranch,
    fetch: globalThis.fetch,
  });
  const table = parseToolTable(readFileSync(join(import.meta.dirname, "tools.json"), "utf8"));
  const findings = await checkStandards(settings, table, reader);
  for (const finding of findings) process.stdout.write(`${renderFinding(finding)}\n`);
  return findings.some((finding) => finding.level === "error") ? 1 : 0;
}

if (process.argv[1] !== undefined && fileURLToPath(import.meta.url) === resolve(process.argv[1])) {
  process.exitCode = await main(process.env);
}
