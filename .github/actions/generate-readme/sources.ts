import { dailyMeans } from "./chart.ts";
import type { DayValue } from "./chart.ts";
import type { Reader } from "./facts.ts";
import { releaseDownloads } from "./github.ts";
import type { RepositoryName } from "./github.ts";

const HALF_HOURS_PER_DAY = 48;

async function json(url: string): Promise<unknown> {
  const response = await fetch(url, {
    headers: { "User-Agent": "readme-generator" }, signal: AbortSignal.timeout(20000),
  });
  if (!response.ok) throw new Error(`HTTP ${response.status}`);
  return response.json();
}

function count(value: unknown, source: string): number {
  if (typeof value !== "number" || !Number.isInteger(value) || value < 0) {
    throw new Error(`${source}: '${String(value)}' is not a count`);
  }
  return value;
}

async function hangarDownloads(project: string, source: string): Promise<number> {
  const [owner, slug] = project.split("/");
  const data = await json(`https://hangar.papermc.io/api/v1/projects/${slug}`) as {
    namespace?: { owner?: string }; stats?: { downloads?: unknown };
  };
  if (data.namespace?.owner !== owner) {
    throw new Error(`${source}: the project belongs to '${String(data.namespace?.owner)}'`);
  }
  return count(data.stats?.downloads, source);
}

async function plainDownloads(url: string, source: string): Promise<number> {
  return count((await json(url) as { downloads?: unknown }).downloads, source);
}

function downloadReader(entry: string, repository: RepositoryName, token?: string): () => Promise<number> {
  const [source, id] = entry.split(/:(.*)/s);
  if (source === "github" && !id) return () => releaseDownloads(repository, token);
  if (source === "modrinth" && id) return () => plainDownloads(`https://api.modrinth.com/v2/project/${id}`, entry);
  if (source === "spigot" && id) return () => plainDownloads(`https://api.spiget.org/v2/resources/${id}`, entry);
  if (source === "hangar" && id) return () => hangarDownloads(id, entry);
  throw new Error(`unknown download source '${entry}' (known: github, modrinth:, hangar:, spigot:)`);
}

export function downloadReaders(entries: string[], repository: RepositoryName, token?: string): Reader[] {
  return entries.map((entry) => ({ key: `downloads:${entry}`, read: downloadReader(entry, repository, token) }));
}

async function serverReadings(bstatsId: string, days: number): Promise<unknown[]> {
  const readings = HALF_HOURS_PER_DAY * days;
  const points = await json(`https://bstats.org/api/v1/plugins/${bstatsId}/charts/servers/data?maxElements=${readings}`);
  if (!Array.isArray(points) || points.length === 0) throw new Error(`bstats:${bstatsId}: no readings`);
  return points;
}

export async function serversByDay(bstatsId: string, days: number): Promise<DayValue[]> {
  return dailyMeans(await serverReadings(bstatsId, days));
}

/** The mean of the last day, because single readings swing by a tenth within hours. */
export function serversReader(bstatsId: string): Reader {
  const source = `bstats:${bstatsId}`;
  return {
    key: `servers:${source}`,
    read: async () => {
      const points = await serverReadings(bstatsId, 1);
      const readings = points.map((point: unknown) => count(Array.isArray(point) ? point[1] : point, source));
      return Math.round(readings.reduce((sum, value) => sum + value, 0) / readings.length);
    },
  };
}
