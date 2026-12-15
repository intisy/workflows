import { existsSync, readFileSync, readdirSync } from "node:fs";
import { join } from "node:path";
import { type Definition, type Link, parseDefinition } from "./definition.ts";
import { type Finding, QuotingError, findingOf } from "./finding.ts";
import { parseRepositoryFile } from "./repository-file.ts";
import type { RepositoryReader } from "./repository-reader.ts";
import type { ToolTable } from "./tools.ts";

export const INDEX_PATH = "definitions/README.md";

export function definitionPath(name: string): string {
  return `definitions/${name}.md`;
}

type Registry = { declared: string[]; index: string; definitions: Map<string, string> };
type Judgement = { table: ToolTable; reader: RepositoryReader; workingBranchPush: boolean };

/** Throws unless the linked repo, whose own repo.json holds a linked standard's version, declares `name` at its tip. */
export async function requireLinkedDeclaration(link: Link, name: string, reader: RepositoryReader): Promise<void> {
  const text = await reader.file(link.at, "repo.json");
  const declared = text === undefined ? [] : parseRepositoryFile(text).standards;
  if (!declared.includes(name)) {
    throw new QuotingError(
      `its link's repo ${link.id} declares no standard "${name}" at its tip`,
      "the repo it links declares no such standard at its tip",
    );
  }
}

async function requireLinkedText(link: Link, reader: RepositoryReader): Promise<void> {
  if ((await reader.file(link.at, link.path)) === undefined) {
    throw new Error(`its link's repo ${link.id} holds no ${link.path} at its tip`);
  }
}

function readRegistry(repositoryPath: string): Registry {
  const read = (path: string): string => readFileSync(join(repositoryPath, path), "utf8");
  const names = readdirSync(join(repositoryPath, "definitions"))
    .filter((file) => file.endsWith(".md") && file !== "README.md")
    .map((file) => file.slice(0, -".md".length))
    .sort();
  return {
    declared: parseRepositoryFile(read("repo.json")).standards,
    index: existsSync(join(repositoryPath, INDEX_PATH)) ? read(INDEX_PATH) : "",
    definitions: new Map(names.map((name) => [name, read(definitionPath(name))])),
  };
}

function isIndexed(index: string, name: string): boolean {
  const fileName = new Set(index.match(/[\w./-]+\.md(?![\w-])/g));
  return fileName.has(`${name}.md`) || fileName.has(`./${name}.md`);
}

function undefinedNames(registry: Registry): Finding[] {
  return registry.declared
    .filter((name) => !registry.definitions.has(name))
    .map((name) => ({
      level: "error",
      message: `repo.json names "${name}", and ${definitionPath(name)} does not exist`,
    }));
}

function judgeTools(path: string, definition: Definition, table: ToolTable): Finding[] {
  const { verification } = definition;
  if (verification.kind === "unchecked") {
    return [{ level: "notice", message: `${path} is unchecked: ${verification.reason} (task ${verification.task})` }];
  }
  return verification.tools
    .filter((word) => !table.has(word))
    .map((word) => ({ level: "error", message: `${path} names the tool "${word}", which is not in tools.json` }));
}

async function judgeContent(registry: Registry, name: string, judgement: Judgement): Promise<Finding[]> {
  const path = definitionPath(name);
  const definition = parseDefinition(registry.definitions.get(name) ?? "");
  const findings = judgeTools(path, definition, judgement.table);
  if (definition.link === undefined) {
    if (!registry.declared.includes(name)) {
      findings.push({ level: "error", message: `${path} is neither named in repo.json nor carries a link` });
    }
    return findings;
  }
  try {
    await requireLinkedDeclaration(definition.link, name, judgement.reader);
    await requireLinkedText(definition.link, judgement.reader);
  } catch (error) {
    findings.push(findingOf(path, error, judgement.workingBranchPush));
  }
  return findings;
}

async function judgeDefinition(registry: Registry, name: string, judgement: Judgement): Promise<Finding[]> {
  const path = definitionPath(name);
  const unindexed: Finding[] = isIndexed(registry.index, name)
    ? []
    : [{ level: "error", message: `${path} is absent from ${INDEX_PATH}` }];
  try {
    return [...unindexed, ...(await judgeContent(registry, name, judgement))];
  } catch (error) {
    return [...unindexed, findingOf(path, error, judgement.workingBranchPush)];
  }
}

/** Judges the registry in the checkout itself, not at its tip, so a change is refused before it lands. */
export async function checkRegistry(repositoryPath: string, judgement: Judgement): Promise<Finding[]> {
  let registry: Registry;
  try {
    registry = readRegistry(repositoryPath);
  } catch (error) {
    return [findingOf("the registry", error, judgement.workingBranchPush)];
  }
  const findings = undefinedNames(registry);
  for (const name of registry.definitions.keys()) {
    findings.push(...(await judgeDefinition(registry, name, judgement)));
  }
  return findings;
}
