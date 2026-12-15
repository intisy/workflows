import { existsSync } from "node:fs";
import { join } from "node:path";

import { STATUSES } from "./layout.ts";

export interface PageSource {
  sentence: string;
  /** Whether repo.json and the config both carry the sentence. */
  sentenceIsTwice: boolean;
  /** CONTENT.md and START.md, as written. */
  prose: string[];
  configured: Record<string, string | string[]>;
  knownKeys: string[];
}

const LONGEST_SENTENCE = 120;
const MOST_BADGES = 4;

function withoutCode(markdown: string): string {
  return markdown.replace(/^(```+|~~~+)[^\n]*\n[\s\S]*?^\1[^\S\n]*$/gm, "").replace(/`[^`\n]*`/g, "");
}

function headingLevels(markdown: string): number[] {
  return [...withoutCode(markdown).matchAll(/^(#{1,6})\s/gm)].map((match) => match[1].length);
}

function sentenceFindings(sentence: string): string[] {
  if (!sentence) return ["sentence-missing: set `description` in the config"];
  return sentence.length > LONGEST_SENTENCE
    ? [`sentence-long: ${sentence.length} characters, at most ${LONGEST_SENTENCE}`] : [];
}

function linkFindings(text: string, root: string): string[] {
  const targets = [
    ...[...text.matchAll(/\]\(([^)\s]+)[^)]*\)/g)].map((match) => match[1]),
    ...[...text.matchAll(/(?:src|href|srcset)="([^"]+)"/g)].map((match) => match[1]),
  ];
  return targets
    .filter((target) => !/^([a-z][a-z0-9+.-]*:|#|\/\/)/i.test(target))
    .filter((target) => !existsSync(join(root, decodeURI(target.split("#")[0]))))
    .map((target) => `link-broken: ${target}`);
}

function headingFindings(readme: string): string[] {
  const levels = headingLevels(readme);
  return levels.flatMap((level, index) => (index > 0 && level > levels[index - 1] + 1
    ? [`heading-skipped: level ${level} follows level ${levels[index - 1]}`] : []));
}

function imageFindings(text: string): string[] {
  const markdown = [...text.matchAll(/!\[\s*\]\(([^)]*)\)/g)].map((match) => match[1]);
  const html = [...text.matchAll(/<img\b[^>]*>/g)].map((match) => match[0]).filter((tag) => !/\balt="[^"]+"/.test(tag));
  return [...markdown, ...html].map((image) => `alt-missing: ${image}`);
}

function keyFindings({ configured, knownKeys }: PageSource): string[] {
  const unknown = Object.keys(configured).filter((key) => !knownKeys.includes(key)).map((key) => `key-unknown: ${key}`);
  const { status } = configured;
  return status === undefined || STATUSES.includes(String(status))
    ? unknown : [...unknown, `key-unknown: status '${String(status)}' (known: ${STATUSES.join(", ")})`];
}

export function checkPage(readme: string, source: PageSource, root: string): string[] {
  const text = withoutCode(readme);
  const badgeCount = [...text.matchAll(/https:\/\/img\.shields\.io\//g)].length;
  return [
    ...sentenceFindings(source.sentence),
    ...(source.sentenceIsTwice ? ["sentence-twice: repo.json has the description, remove it from the config"] : []),
    ...[...readme.matchAll(/(?<!\$)\{\{\s*[\w.-]+\s*\}\}/g)].map((match) => `placeholder-left: ${match[0]}`),
    ...linkFindings(text, root),
    ...headingFindings(readme),
    ...source.prose.filter((prose) => headingLevels(prose).includes(1)).map(() => "second-title: the page already has its title"),
    ...imageFindings(text),
    ...(badgeCount > MOST_BADGES ? [`badges-many: ${badgeCount}, at most ${MOST_BADGES}`] : []),
    ...(/[\u2013\u2014]/.test(readme) ? ["dash: use a hyphen, a comma or two sentences"] : []),
    ...keyFindings(source),
  ];
}
