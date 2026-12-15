import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { afterEach, describe, expect, it, vi } from "vitest";

import { badgeImage, releaseDownloads, releaseUrl, repositoryUrl } from "./github.ts";

const here = dirname(fileURLToPath(import.meta.url));

afterEach(() => vi.unstubAllGlobals());

function answerPages(pages: unknown[]): void {
  vi.stubGlobal("fetch", async (input: unknown) => {
    const page = Number(new URL(String(input)).searchParams.get("page") ?? "1");
    return new Response(JSON.stringify(pages[page - 1] ?? []), { status: 200 });
  });
}

function releases(count: number, downloads: number): unknown[] {
  return Array.from({ length: count }, (_, index) => ({
    tag_name: String(index), assets: [{ name: "a.jar", download_count: downloads }],
  }));
}

describe("github", () => {
  const repository = { owner: "intisy", name: "github-gradle" };

  it("names every address of a repository", () => {
    expect(repositoryUrl(repository)).toBe("https://github.com/intisy/github-gradle");
    expect(releaseUrl(repository, "1.11.3")).toBe("https://github.com/intisy/github-gradle/releases/tag/1.11.3");
    expect(badgeImage("release", repository)).toBe("https://img.shields.io/github/v/release/intisy/github-gradle");
  });

  it("adds up the downloads of every release across pages", async () => {
    answerPages([releases(100, 1), releases(1, 5)]);
    expect(await releaseDownloads(repository)).toBe(105);
  });

  it("refuses a release list of another shape", async () => {
    answerPages([{ message: "moved" }]);
    await expect(releaseDownloads(repository)).rejects.toThrow("intisy/github-gradle");
  });

  it("names GitHub nowhere else in the generator", () => {
    const allowed = [/maven\.pkg\.github\.com/, /gradle_plugin_url/, /core_requirement/, /wiki_base/];
    const lines = readFileSync(join(here, "generate-readme.ts"), "utf8").split("\n")
      .filter((line) => /github\.com|img\.shields\.io\/github/.test(line))
      .filter((line) => !allowed.some((pattern) => pattern.test(line)));
    expect(lines).toEqual([]);
  });
});
