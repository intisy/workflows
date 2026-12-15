/**
 * Render every listed repository with two generators on the same recorded API answers.
 *
 * Usage: node compare.ts --base <directory> --repos <file> --clones <directory>
 */

import { execFileSync } from "node:child_process";
import { existsSync, readFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";

interface Generator {
  generate(repository: string, options: { token?: string }): Promise<{ readme: string }>;
}

interface Answer {
  status: number;
  body: string;
}

const liveFetch = globalThis.fetch;

function option(name: string): string {
  const index = process.argv.indexOf(`--${name}`);
  const value = index === -1 ? undefined : process.argv[index + 1];
  if (!value) throw new Error(`--${name} is missing`);
  return resolve(value);
}

async function load(directory: string): Promise<Generator> {
  return await import(pathToFileURL(join(directory, "generate-readme.ts")).href) as Generator;
}

function clone(repository: string, clones: string): string {
  const target = join(clones, repository.replace("/", "__"));
  if (!existsSync(target)) {
    execFileSync("git", ["clone", "--quiet", "--depth", "1", `https://github.com/${repository}.git`, target]);
  }
  return target;
}

function record(answers: Map<string, Answer>): typeof fetch {
  return async (input, init) => {
    const response = await liveFetch(input, init);
    const body = await response.text();
    answers.set(String(input), { status: response.status, body });
    return new Response(body, { status: response.status });
  };
}

function replay(answers: Map<string, Answer>, unrecorded: string[]): typeof fetch {
  return async (input) => {
    const answer = answers.get(String(input));
    if (!answer) {
      unrecorded.push(String(input));
      throw new Error(`not recorded: ${String(input)}`);
    }
    return new Response(answer.body, { status: answer.status });
  };
}

function firstDifference(before: string, after: string): string {
  const left = before.split("\n");
  const right = after.split("\n");
  const line = left.findIndex((text, index) => text !== right[index]);
  const at = line === -1 ? left.length : line;
  return `line ${at + 1}\n  before: ${left[at] ?? "(none)"}\n  after:  ${right[at] ?? "(none)"}`;
}

const base = await load(option("base"));
const current = await load(dirname(fileURLToPath(import.meta.url)));
const clones = option("clones");
const repositories = readFileSync(option("repos"), "utf8").split(/\r?\n/).filter(Boolean);
const token = process.env.GITHUB_TOKEN;
let different = 0;

for (const repository of repositories) {
  process.chdir(clone(repository, clones));
  const answers = new Map<string, Answer>();
  const unrecorded: string[] = [];
  globalThis.fetch = record(answers);
  const before = (await base.generate(repository, { token })).readme;
  globalThis.fetch = replay(answers, unrecorded);
  const after = (await current.generate(repository, { token })).readme;
  if (before === after && unrecorded.length === 0) {
    process.stdout.write(`same ${repository}\n`);
    continue;
  }
  different += 1;
  process.stdout.write(`DIFFERENT ${repository} ${unrecorded.join(" ")} ${firstDifference(before, after)}\n`);
}

process.stdout.write(`${repositories.length - different} same, ${different} different\n`);
process.exitCode = different === 0 ? 0 : 1;
