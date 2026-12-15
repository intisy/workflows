/** Everything the generator knows about GitHub. Moving to another host replaces this file. */

export interface RepositoryName {
  owner: string;
  name: string;
}

export interface Release {
  tag: string;
  publishedAt: string;
  assets: { name: string; downloads: number }[];
}

export type LiveBadge = "release" | "stars" | "downloads" | "followers";

const SITE = "https://github.com";
const API = "https://api.github.com";
const SHIELDS = "https://img.shields.io/github";
const RELEASES_PER_PAGE = 100;

type Json = Record<string, unknown>;

function isObject(value: unknown): value is Json {
  return value !== null && typeof value === "object" && !Array.isArray(value);
}

function slug(repository: RepositoryName): string {
  return `${repository.owner}/${repository.name}`;
}

export function repositoryUrl(repository: RepositoryName): string {
  return `${SITE}/${slug(repository)}`;
}

export function releasesUrl(repository: RepositoryName): string {
  return `${repositoryUrl(repository)}/releases`;
}

export function releaseUrl(repository: RepositoryName, tag: string): string {
  return `${releasesUrl(repository)}/tag/${tag}`;
}

export function ownerUrl(owner: string): string {
  return `${SITE}/${owner}`;
}

export function badgeImage(badge: LiveBadge, repository: RepositoryName): string {
  switch (badge) {
    case "release": return `${SHIELDS}/v/release/${slug(repository)}`;
    case "stars": return `${SHIELDS}/stars/${slug(repository)}`;
    case "downloads": return `${SHIELDS}/downloads/${slug(repository)}/total`;
    case "followers": return `${SHIELDS}/followers/${repository.owner}`;
  }
}

class NotFound extends Error {}

async function api(path: string, token?: string): Promise<unknown> {
  const headers: Record<string, string> = { "User-Agent": "readme-generator" };
  if (token) headers.Authorization = "token " + token;
  const response = await fetch(API + path, { headers, signal: AbortSignal.timeout(10000) });
  if (response.status === 404) throw new NotFound(`HTTP 404 ${path}`);
  if (!response.ok) throw new Error(`HTTP ${response.status} ${path}`);
  return response.json();
}

function toRelease(data: Json): Release {
  const assets = Array.isArray(data.assets) ? data.assets.filter(isObject) : [];
  return {
    tag: String(data.tag_name ?? ""),
    publishedAt: String(data.published_at ?? ""),
    assets: assets.map((asset) => ({
      name: String(asset.name ?? ""), downloads: Number(asset.download_count ?? 0),
    })),
  };
}

export async function tags(repository: RepositoryName, token?: string): Promise<string[]> {
  const data = await api(`/repos/${slug(repository)}/tags`, token);
  if (!Array.isArray(data)) return [];
  return data.filter(isObject).map((entry) => String(entry.name ?? "")).filter(Boolean);
}

export async function defaultBranch(repository: RepositoryName, token?: string): Promise<string> {
  const data = await api(`/repos/${slug(repository)}`, token);
  return isObject(data) ? String(data.default_branch ?? "") : "";
}

async function releaseAt(path: string, repository: RepositoryName, token?: string): Promise<Release | null> {
  try {
    const data = await api(`/repos/${slug(repository)}/releases/${path}`, token);
    return isObject(data) ? toRelease(data) : null;
  } catch (error) {
    if (error instanceof NotFound) return null;
    throw error;
  }
}

export function release(repository: RepositoryName, tag: string, token?: string): Promise<Release | null> {
  return releaseAt(`tags/${tag.split("/").map(encodeURIComponent).join("/")}`, repository, token);
}

/** The release GitHub marks as latest, which the first entry of the tag list often is not. */
export function latestRelease(repository: RepositoryName, token?: string): Promise<Release | null> {
  return releaseAt("latest", repository, token);
}

export async function releaseDownloads(repository: RepositoryName, token?: string): Promise<number> {
  let total = 0;
  for (let page = 1; ; page += 1) {
    const data = await api(`/repos/${slug(repository)}/releases?per_page=${RELEASES_PER_PAGE}&page=${page}`, token);
    if (!Array.isArray(data)) throw new Error(`${slug(repository)}: the release list is not a list`);
    for (const entry of data.filter(isObject)) {
      for (const asset of toRelease(entry).assets) total += asset.downloads;
    }
    if (data.length < RELEASES_PER_PAGE) return total;
  }
}
