import { QuotingError } from "./finding.ts";
import { FrontMatterError, type FrontMatterMapping, type FrontMatterValue, parseFrontMatter } from "./front-matter.ts";

export type Link = { id: string; at: string[]; path: string };
export type Verification =
  | { kind: "checked"; tools: string[] }
  | { kind: "unchecked"; reason: string; task: string };
export type Definition = { verification: Verification; link?: Link };

export const REPOSITORY_ID = /^git:(?:[0-9a-f]{40}|[0-9a-f]{64})$/;
const TASK_ID = /^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$/;

const FIELDS = ["check", "unchecked", "task", "link"];

function malformed(error: unknown, field: string): QuotingError {
  const place = FIELDS.includes(field) ? `"${field}" in its front matter` : "front matter";
  return new QuotingError((error as Error).message, `malformed ${place}`);
}

function within<Value>(field: string, parse: () => Value): Value {
  try {
    return parse();
  } catch (error) {
    throw malformed(error, field);
  }
}

function refuseUnknownFields(mapping: FrontMatterMapping, known: string[], subject: string): void {
  const unknown = Object.keys(mapping).find((key) => !known.includes(key));
  if (unknown !== undefined) throw new Error(`${subject} holds "${unknown}"; it takes only ${known.join(", ")}`);
}

function asMapping(value: FrontMatterValue, subject: string): FrontMatterMapping {
  if (typeof value === "string" || Array.isArray(value)) throw new Error(`${subject} is not a mapping`);
  return value;
}

function asString(value: FrontMatterValue | undefined, subject: string): string {
  if (typeof value !== "string" || value === "") throw new Error(`${subject} is not a string`);
  return value;
}

function asStrings(value: FrontMatterValue | undefined, subject: string): string[] {
  if (!Array.isArray(value) || value.length === 0) throw new Error(`${subject} is not a list of strings`);
  return value.map((item) => asString(item, `an item of ${subject}`));
}

function parseCheck(value: FrontMatterValue): string {
  const check = asMapping(value, "an item of check");
  refuseUnknownFields(check, ["tool", "findings"], "an item of check");
  if (check.findings !== undefined) asStrings(check.findings, "findings");
  return asString(check.tool, "an item's tool");
}

function parseChecked(fields: FrontMatterMapping): Verification {
  if (fields.unchecked !== undefined || fields.task !== undefined) {
    throw new Error("it holds check beside unchecked or task; a standard is checked or it is not");
  }
  if (!Array.isArray(fields.check) || fields.check.length === 0) throw new Error("check is not a list of tools");
  return { kind: "checked", tools: fields.check.map(parseCheck) };
}

function parseTask(value: FrontMatterValue | undefined): string {
  const task = asString(value, "task");
  if (!TASK_ID.test(task)) throw new Error(`task "${task}" is not a task id`);
  return task;
}

function parseUnchecked(fields: FrontMatterMapping): Verification {
  if (fields.unchecked === undefined || fields.task === undefined) {
    throw new Error("it holds neither check nor unchecked and task");
  }
  return {
    kind: "unchecked",
    reason: within("unchecked", () => asString(fields.unchecked, "unchecked")),
    task: within("task", () => parseTask(fields.task)),
  };
}

function parseLinkPath(value: FrontMatterValue | undefined): string {
  const path = asString(value, "link's path");
  const isPlain = !path.includes("\\") && path.split("/").every((segment) => !["", ".", ".."].includes(segment));
  if (!isPlain) throw new Error(`link's path "${path}" is not a plain relative path`);
  return path;
}

function parseLink(value: FrontMatterValue): Link {
  const link = asMapping(value, "link");
  refuseUnknownFields(link, ["id", "at", "path"], "link");
  const id = asString(link.id, "link's id");
  if (!REPOSITORY_ID.test(id)) throw new Error(`link's id "${id}" is not git:<root commit>`);
  return { id, at: asStrings(link.at, "link's at"), path: parseLinkPath(link.path) };
}

function parseVerification(fields: FrontMatterMapping): Verification {
  return fields.check === undefined ? parseUnchecked(fields) : within("check", () => parseChecked(fields));
}

function parseFields({ link, ...fields }: FrontMatterMapping): Definition {
  refuseUnknownFields(fields, FIELDS, "the front matter");
  const verification = parseVerification(fields);
  return link === undefined ? { verification } : { verification, link: within("link", () => parseLink(link)) };
}

/** Reads a definition's front matter; the prose beneath it is for people and is never read. */
export function parseDefinition(text: string): Definition {
  try {
    return parseFields(parseFrontMatter(text));
  } catch (error) {
    if (error instanceof QuotingError) throw error;
    throw malformed(error, error instanceof FrontMatterError ? error.field : "");
  }
}
