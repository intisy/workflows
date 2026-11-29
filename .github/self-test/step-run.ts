// Prints the `run: |` block of one named step of a workflow job, for a self-test to run the very text the workflow
// ships. Usage: node step-run.ts <workflow file> <job id> <step name>. Reads the layout this repository's workflows
// use (two-space indents, a literal block scalar), since a runner image may carry no YAML parser.
import { readFileSync } from "node:fs";

const [file, job, step] = process.argv.slice(2);
const lines = readFileSync(file, "utf8").replace(/\r\n/g, "\n").split("\n");
const indentOf = (line: string): number => line.length - line.trimStart().length;

const jobLine = lines.indexOf(`  ${job}:`);
const stepLine = lines.findIndex((line, index) => index > jobLine && line.trim() === `- name: ${step}`);
const runLine = lines.findIndex((line, index) => index > stepLine && line.trim() === "run: |");
if (jobLine < 0 || stepLine < 0 || runLine < 0) {
  console.error(`${file} has no job ${job} with a step '${step}' that runs a block`);
  process.exit(1);
}

const body = [];
for (const line of lines.slice(runLine + 1)) {
  if (line.trim() !== "" && indentOf(line) <= indentOf(lines[runLine])) {
    break;
  }
  body.push(line);
}
const indent = Math.min(...body.filter(line => line.trim() !== "").map(indentOf));
process.stdout.write(`${body.map(line => line.slice(indent)).join("\n").trimEnd()}\n`);
