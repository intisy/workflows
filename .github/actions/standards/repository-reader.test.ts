import { describe, expect, it } from "vitest";
import { UnreadableRepositoryError, createGitHubReader } from "./repository-reader.ts";

const API = "https://api.example.invalid";
const TIP = "d".repeat(40);

type Answers = Record<string, { status?: number; body?: unknown }>;

function readerAnswering(answers: Answers, token = "secret") {
  const requests: { url: string; authorization: string | null }[] = [];
  const reader = createGitHubReader({
    apiUrl: API,
    token,
    developmentBranch: "development",
    fetch: async (url, init) => {
      requests.push({ url: String(url), authorization: new Headers(init?.headers).get("authorization") });
      const answer = answers[String(url).slice(API.length)];
      if (answer === undefined) return new Response("{}", { status: 404 });
      const body = typeof answer.body === "string" ? answer.body : JSON.stringify(answer.body ?? {});
      return new Response(body, { status: answer.status ?? 200 });
    },
  });
  return { reader, requests };
}

const REPOSITORY = { "/repositories/100": { body: { default_branch: "main" } } };
const DEVELOPMENT = { "/repositories/100/branches/development": { body: { commit: { sha: TIP } } } };
const MAIN = { "/repositories/100/branches/main": { body: { commit: { sha: TIP } } } };
const FILE = { [`/repositories/100/contents/definitions/docs.md?ref=${TIP}`]: { body: "---\n" } };

describe("the GitHub reader", () => {
  it("reads a file at the development tip, by number, with the token", async () => {
    const { reader, requests } = readerAnswering({ ...REPOSITORY, ...DEVELOPMENT, ...FILE });

    expect(await reader.file(["github:100"], "definitions/docs.md")).toBe("---\n");
    expect(requests.every((request) => request.authorization === "Bearer secret")).toBe(true);
  });

  it("reads the default branch where the repo has no development branch", async () => {
    const { reader } = readerAnswering({ ...REPOSITORY, ...MAIN, ...FILE });

    expect(await reader.file(["github:100"], "definitions/docs.md")).toBe("---\n");
  });

  it("answers undefined for a file the tip does not hold, and asks for the tip once", async () => {
    const { reader, requests } = readerAnswering({ ...REPOSITORY, ...DEVELOPMENT });

    expect(await reader.file(["github:100"], "a.md")).toBeUndefined();
    expect(await reader.file(["github:100"], "b.md")).toBeUndefined();
    expect(requests).toHaveLength(4);
  });

  it("asks for a path as a path, whatever its characters mean in an address", async () => {
    const answer = { [`/repositories/100/contents/docs/a%3Fb%23c%25.md?ref=${TIP}`]: { body: "text" } };
    const { reader } = readerAnswering({ ...REPOSITORY, ...DEVELOPMENT, ...answer });

    expect(await reader.file(["github:100"], "docs/a?b#c%.md")).toBe("text");
  });

  it("sends no authorization without a token", async () => {
    const { reader, requests } = readerAnswering({ ...REPOSITORY, ...DEVELOPMENT, ...FILE }, "");
    await reader.file(["github:100"], "definitions/docs.md");

    expect(requests[0].authorization).toBeNull();
  });

  it("takes the next place where one cannot be read", async () => {
    const { reader } = readerAnswering({ ...REPOSITORY, ...DEVELOPMENT, ...FILE });

    expect(await reader.file(["gitea:7", "github:999", "github:100"], "definitions/docs.md")).toBe("---\n");
  });

  it("tells an unreadable repo from an absent file", async () => {
    const unreadable: Answers[] = [
      {},
      { "/repositories/100": { status: 403 } },
      { ...REPOSITORY, "/repositories/100/branches/development": { status: 500 } },
      { ...REPOSITORY, ...DEVELOPMENT, [`/repositories/100/contents/a.md?ref=${TIP}`]: { status: 403 } },
    ];
    for (const answers of unreadable) {
      const { reader } = readerAnswering(answers);

      await expect(reader.file(["github:100"], "a.md")).rejects.toBeInstanceOf(UnreadableRepositoryError);
    }
  });

  it("takes a failed connection for an unreadable repo", async () => {
    const reader = createGitHubReader({
      apiUrl: API,
      token: "",
      developmentBranch: "development",
      fetch: async () => {
        throw new TypeError("fetch failed");
      },
    });

    await expect(reader.file(["github:100"], "a.md")).rejects.toBeInstanceOf(UnreadableRepositoryError);
  });

  it("takes a connection lost within an answer for an unreadable repo", async () => {
    const body = new ReadableStream({ start: (controller) => controller.error(new TypeError("terminated")) });
    const reader = createGitHubReader({
      apiUrl: API,
      token: "",
      developmentBranch: "development",
      fetch: async () => new Response(body),
    });

    await expect(reader.file(["github:100"], "a.md")).rejects.toBeInstanceOf(UnreadableRepositoryError);
  });

  it("fetches an archive at its commit", async () => {
    const { reader } = readerAnswering({ [`/repos/example/tool/tarball/${TIP}`]: { body: "bytes" } });

    expect((await reader.archive("example/tool", TIP)).toString()).toBe("bytes");
    await expect(reader.archive("example/tool", "e".repeat(40))).rejects.toThrow(/404/);
  });
});
