/**
 * Reads the YAML subset a definition's front matter is written in: block mappings and sequences, one-line lists, and
 * plain or quoted one-line strings. Anything else is refused rather than guessed at, so no field is silently misread.
 */

export type FrontMatterMapping = { [key: string]: FrontMatterValue };
export type FrontMatterValue = string | FrontMatterValue[] | FrontMatterMapping;

/** Refuses a line, whose text the message may quote; `field` is the top-level key the line stands under. */
export class FrontMatterError extends Error {
  readonly field: string;

  constructor(message: string, field: string) {
    super(message);
    this.field = field;
  }
}

type Line = { number: number; indent: number; text: string; field: string };
type Cursor = { lines: Line[]; position: number };

const DELIMITER = "---";
const ENTRY = /^([A-Za-z][\w-]*):(?:\s+(.*))?$/;
const TOP_LEVEL_KEY = /^[^\s:-][^\s:]*(?=:)/;
const LIST_ITEM = /\s*("[^"]*"|'(?:[^']|'')*'|[^,"'[\]]+?)\s*(?:,|$)/y;
const DOUBLE_QUOTED = /^"[^"\\]*"$/;
const SINGLE_QUOTED = /^'(?:[^']|'')*'$/;
const NOT_PLAIN = /^[&*!|>%@`{}[\]#"',]|^[-?:](?:\s|$)|:(?:\s|$)|\s#/;

function refuse(line: Line, reason: string): never {
  throw new FrontMatterError(`front matter line ${line.number}: ${reason}`, line.field);
}

function readLine(text: string, number: number, field: string): Line {
  const content = text.trim();
  const indentation = text.slice(0, text.length - text.trimStart().length);
  const line = { number, indent: indentation.length, text: content, field };
  if (content !== "" && /[^ ]/.test(indentation)) refuse(line, "is indented with something other than spaces");
  return line;
}

function frontMatterLines(text: string): Line[] {
  const lines = text.split(/\r?\n/);
  if (lines[0] !== DELIMITER) throw new Error("it has no front matter");
  const end = lines.indexOf(DELIMITER, 1);
  if (end === -1) throw new Error(`its front matter is never closed by ${DELIMITER}`);
  let field = "";
  return lines
    .slice(1, end)
    .map((line, index) => {
      field = TOP_LEVEL_KEY.exec(line)?.[0] ?? field;
      return readLine(line, index + 2, field);
    })
    .filter((line) => line.text !== "" && !line.text.startsWith("#"));
}

function parseString(line: Line, text: string): string {
  if (DOUBLE_QUOTED.test(text)) return text.slice(1, -1);
  if (SINGLE_QUOTED.test(text)) return text.slice(1, -1).replaceAll("''", "'");
  if (NOT_PLAIN.test(text)) refuse(line, `"${text}" is not a plain string; write it on one line in quotes`);
  return text;
}

function parseList(line: Line, text: string): string[] {
  if (!text.endsWith("]")) refuse(line, "the list is not closed on its line");
  const inner = text.slice(1, -1).trim();
  const items: string[] = [];
  let position = 0;
  while (position < inner.length) {
    LIST_ITEM.lastIndex = position;
    const item = LIST_ITEM.exec(inner);
    if (item === null) refuse(line, "the list is not one of plain or quoted strings");
    items.push(parseString(line, item[1]));
    position = LIST_ITEM.lastIndex;
  }
  return items;
}

function parseInline(line: Line, text: string): FrontMatterValue {
  return text.startsWith("[") ? parseList(line, text) : parseString(line, text);
}

function isSequenceItem(line: Line): boolean {
  return line.text.startsWith("- ");
}

function lineAt(cursor: Cursor, indent: number): Line | undefined {
  const line = cursor.lines[cursor.position];
  return line?.indent === indent ? line : undefined;
}

function parseNested(cursor: Cursor, key: Line): FrontMatterValue {
  const next = cursor.lines[cursor.position];
  const isNested =
    next !== undefined && (next.indent > key.indent || (next.indent === key.indent && isSequenceItem(next)));
  if (!isNested) refuse(key, "has no value");
  return isSequenceItem(next) ? parseSequence(cursor, next.indent) : parseMapping(cursor, next.indent);
}

function parseMapping(cursor: Cursor, indent: number): FrontMatterMapping {
  const mapping: FrontMatterMapping = {};
  for (let line = lineAt(cursor, indent); line !== undefined; line = lineAt(cursor, indent)) {
    if (isSequenceItem(line)) break;
    const entry = ENTRY.exec(line.text);
    if (entry === null) refuse(line, `"${line.text}" is not a "key: value"`);
    const [, key, value] = entry;
    if (Object.hasOwn(mapping, key)) refuse(line, `"${key}" is written twice`);
    cursor.position += 1;
    mapping[key] = value === undefined ? parseNested(cursor, line) : parseInline(line, value);
  }
  return mapping;
}

function parseItem(cursor: Cursor, line: Line): FrontMatterValue {
  const text = line.text.slice(1).trimStart();
  if (ENTRY.test(text)) {
    const indent = line.indent + line.text.length - text.length;
    cursor.lines[cursor.position] = { ...line, indent, text };
    return parseMapping(cursor, indent);
  }
  cursor.position += 1;
  return parseInline(line, text);
}

function parseSequence(cursor: Cursor, indent: number): FrontMatterValue[] {
  const items: FrontMatterValue[] = [];
  for (let line = lineAt(cursor, indent); line !== undefined; line = lineAt(cursor, indent)) {
    if (!isSequenceItem(line)) break;
    items.push(parseItem(cursor, line));
  }
  return items;
}

export function parseFrontMatter(text: string): FrontMatterMapping {
  const cursor = { lines: frontMatterLines(text), position: 0 };
  const mapping = parseMapping(cursor, 0);
  const unread = cursor.lines[cursor.position];
  if (unread !== undefined) refuse(unread, `"${unread.text}" belongs to nothing above it; check its indentation`);
  return mapping;
}
