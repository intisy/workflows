import { existsSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { dirname } from "node:path";

export interface Fact {
  value: number;
  /** The day the value was read, as YYYY-MM-DD. */
  measured: string;
}

export type FactStore = Record<string, Fact>;

export interface Reader {
  key: string;
  read: () => Promise<number>;
}

export const FACTS_PATH = ".github/readme-facts.json";

const LONGEST_AGE_IN_DAYS = 14;
const MILLISECONDS_PER_DAY = 86_400_000;

export function readStore(path = FACTS_PATH): FactStore {
  return existsSync(path) ? JSON.parse(readFileSync(path, "utf8")) as FactStore : {};
}

export function writeStore(store: FactStore, path = FACTS_PATH): void {
  const sorted = Object.fromEntries(Object.entries(store).sort(([left], [right]) => (left < right ? -1 : 1)));
  mkdirSync(dirname(path), { recursive: true });
  writeFileSync(path, JSON.stringify(sorted, null, 2) + "\n", "utf8");
}

export async function refresh(
  store: FactStore, key: string, read: () => Promise<number>, today: string,
): Promise<FactStore> {
  try {
    return { ...store, [key]: { value: await read(), measured: today } };
  } catch (error) {
    const reason = error instanceof Error ? error.message : String(error);
    process.stderr.write(`generate-readme: ${key} could not be read (${reason}), keeping the last value\n`);
    return store;
  }
}

export async function refreshAll(store: FactStore, readers: Reader[], today: string): Promise<FactStore> {
  let refreshed = store;
  for (const { key, read } of readers) refreshed = await refresh(refreshed, key, read, today);
  return refreshed;
}

export function current(store: FactStore, key: string, today: string): number | null {
  const fact = store[key];
  if (!fact) return null;
  const age = (Date.parse(today) - Date.parse(fact.measured)) / MILLISECONDS_PER_DAY;
  return age <= LONGEST_AGE_IN_DAYS ? fact.value : null;
}

export function totalDownloads(store: FactStore, readers: Reader[], today: string): number | null {
  const values = readers.map(({ key }) => current(store, key, today)).filter((value) => value !== null);
  return values.length > 0 ? values.reduce((sum, value) => sum + value, 0) : null;
}
