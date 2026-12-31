import { REPOSITORY_ID } from "./definition.ts";

export type ImplementedStandard = { name: string; waived?: string };
export type Implementation = { id: string; at: string[]; standards: ImplementedStandard[] };
export type RepositoryFile = { standards: string[]; implementations: Implementation[] };

/** naula's importName grammar, which also keeps a name from leaving the definitions folder. */
const STANDARD_NAME = /^[a-z0-9]+(?:[.-][a-z0-9]+)*$/;

type Fields = Record<string, unknown>;

function asFields(value: unknown, subject: string): Fields {
  if (typeof value !== "object" || value === null || Array.isArray(value)) {
    throw new Error(`${subject} is not an object`);
  }
  return value as Fields;
}

function asList(value: unknown, subject: string): unknown[] {
  if (!Array.isArray(value)) throw new Error(`${subject} is not a list`);
  return value;
}

function nameIn(fields: Fields, subject: string): string {
  if (typeof fields.name !== "string" || !STANDARD_NAME.test(fields.name)) {
    throw new Error(`${subject} has no name a standard can have`);
  }
  return fields.name;
}

function parseImplemented(value: unknown, subject: string): ImplementedStandard {
  const fields = asFields(value, subject);
  const name = nameIn(fields, subject);
  if (typeof fields.waived === "string" && fields.waived !== "") return { name, waived: fields.waived };
  if (typeof fields.version !== "number") throw new Error(`${subject} (${name}) states neither version nor waived`);
  return { name };
}

/** The number a host gives the repo, or its bare address, which the reader passes over. */
function parsePlace(value: unknown, subject: string): string {
  const { url, number } = asFields(value, subject);
  const place = number ?? url;
  if (typeof place !== "string" || place === "") throw new Error(`${subject} is not a place`);
  return place;
}

function parseImplementation(value: unknown, index: number): Implementation {
  const subject = `implements[${index}]`;
  const { id, at, standards } = asFields(value, subject);
  if (typeof id !== "string" || !REPOSITORY_ID.test(id)) throw new Error(`${subject} has no id of git:<root commit>`);
  const places = asList(at, `${subject}.at`);
  if (places.length === 0) throw new Error(`${subject}.at names no place`);
  const items = asList(standards, `${subject}.standards`);
  if (items.length === 0) throw new Error(`${subject}.standards names no standard`);
  return {
    id,
    at: places.map((place, position) => parsePlace(place, `${subject}.at[${position}]`)),
    standards: items.map((item, position) => parseImplemented(item, `${subject}.standards[${position}]`)),
  };
}

function parseOwned(value: unknown, index: number): string {
  const subject = `standards[${index}]`;
  return nameIn(asFields(value, subject), subject);
}

/** Reads only what a repo.json says of standards; whether the rest is well formed is naula's to judge. */
export function parseRepositoryFile(text: string): RepositoryFile {
  try {
    const fields = asFields(JSON.parse(text), "the file");
    return {
      standards: asList(fields.standards ?? [], "standards").map(parseOwned),
      implementations: asList(fields.implements ?? [], "implements").map(parseImplementation),
    };
  } catch (error) {
    throw new Error(`repo.json cannot be read: ${(error as Error).message}`);
  }
}
