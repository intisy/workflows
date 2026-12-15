export interface RepositoryReader {
  /** A file's text at the tip of the first of `places` that can be read; undefined where the tip holds no such file. */
  file(places: string[], path: string): Promise<string | undefined>;
  /** The gzipped tar of a repo, named owner/name, at a commit. */
  archive(repository: string, commit: string): Promise<Buffer>;
}

/** The repo itself was not read, so nothing is known of what it holds. */
export class UnreadableRepositoryError extends Error {}

export type GitHubSettings = {
  apiUrl: string;
  token: string;
  developmentBranch: string;
  fetch: typeof globalThis.fetch;
};

type Answer = { status: number; body: Buffer };

const NUMBERED_PLACE = /^github:([1-9][0-9]*)$/;
const REQUEST_TIMEOUT_MILLISECONDS = 30_000;
const JSON_MEDIA_TYPE = "application/vnd.github+json";
const RAW_MEDIA_TYPE = "application/vnd.github.raw+json";

export function createGitHubReader(settings: GitHubSettings): RepositoryReader {
  const tips = new Map<string, Promise<string>>();

  async function request(path: string, accept: string): Promise<Answer> {
    const headers: Record<string, string> = { accept, "x-github-api-version": "2022-11-28" };
    if (settings.token !== "") headers.authorization = `Bearer ${settings.token}`;
    const signal = AbortSignal.timeout(REQUEST_TIMEOUT_MILLISECONDS);
    try {
      const response = await settings.fetch(`${settings.apiUrl}${path}`, { headers, signal });
      return { status: response.status, body: Buffer.from(await response.arrayBuffer()) };
    } catch (error) {
      throw new UnreadableRepositoryError(`${path} was not answered: ${(error as Error).message}`);
    }
  }

  async function requestFound(path: string, accept: string): Promise<string | undefined> {
    const { status, body } = await request(path, accept);
    if (status === 404) return undefined;
    if (status !== 200) throw new UnreadableRepositoryError(`${path} answered ${status}`);
    return body.toString("utf8");
  }

  async function tipOfBranch(repository: string, branch: string): Promise<string | undefined> {
    if (branch === "") return undefined;
    const answer = await requestFound(`${repository}/branches/${encodeURIComponent(branch)}`, JSON_MEDIA_TYPE);
    return answer === undefined ? undefined : (JSON.parse(answer) as { commit: { sha: string } }).commit.sha;
  }

  async function findTip(repository: string): Promise<string> {
    const answer = await requestFound(repository, JSON_MEDIA_TYPE);
    if (answer === undefined) {
      throw new UnreadableRepositoryError(`${repository} answered 404: it is gone, or the token may not read it`);
    }
    const defaultBranch = (JSON.parse(answer) as { default_branch: string }).default_branch;
    const tip =
      (await tipOfBranch(repository, settings.developmentBranch)) ?? (await tipOfBranch(repository, defaultBranch));
    if (tip === undefined) throw new UnreadableRepositoryError(`${repository} has no branch to read`);
    return tip;
  }

  function tipOf(repository: string): Promise<string> {
    const tip = tips.get(repository) ?? findTip(repository);
    tips.set(repository, tip);
    return tip;
  }

  async function fileAt(place: string, path: string): Promise<string | undefined> {
    const number = NUMBERED_PLACE.exec(place)?.[1];
    if (number === undefined) throw new UnreadableRepositoryError(`${place} is not a github:<number> place`);
    const repository = `/repositories/${number}`;
    const tip = await tipOf(repository);
    const address = path.split("/").map(encodeURIComponent).join("/");
    return requestFound(`${repository}/contents/${address}?ref=${tip}`, RAW_MEDIA_TYPE);
  }

  return {
    async file(places, path) {
      const failures: string[] = [];
      for (const place of places) {
        try {
          return await fileAt(place, path);
        } catch (error) {
          if (!(error instanceof UnreadableRepositoryError)) throw error;
          failures.push(error.message);
        }
      }
      throw new UnreadableRepositoryError(`${places.join(", ")} could not be read: ${failures.join("; ")}`);
    },

    async archive(repository, commit) {
      const path = `/repos/${repository}/tarball/${commit}`;
      const { status, body } = await request(path, JSON_MEDIA_TYPE);
      if (status !== 200) throw new Error(`${path} answered ${status}`);
      return body;
    },
  };
}
