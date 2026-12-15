import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { afterEach, describe, expect, it, vi } from "vitest";

import { generate } from "./generate-readme.ts";
import { stampPage } from "./stamp.ts";

const previousCwd = process.cwd();
let directory = "";

afterEach(() => {
  process.chdir(previousCwd);
  rmSync(directory, { recursive: true, force: true });
  vi.unstubAllGlobals();
  vi.restoreAllMocks();
});

interface Scene {
  files: Record<string, string>;
  release?: string;
  routes?: Record<string, unknown>;
  status?: number;
}

async function page(repository: string, { files, release, routes = {}, status = 404 }: Scene): Promise<string> {
  directory = mkdtempSync(join(tmpdir(), "layout-"));
  for (const [name, body] of Object.entries(files)) {
    mkdirSync(dirname(join(directory, name)), { recursive: true });
    writeFileSync(join(directory, name), body, "utf8");
  }
  process.chdir(directory);
  vi.spyOn(process.stderr, "write").mockReturnValue(true);
  const answers: Record<string, unknown> = { [`/repos/${repository}/tags`]: [], ...routes };
  if (release) {
    answers[`/repos/${repository}/tags`] = [{ name: release }];
    answers[`/repos/${repository}/releases/tags/${release}`] = { tag_name: release, assets: [] };
    answers[`/repos/${repository}/releases/latest`] = { tag_name: release, assets: [] };
  }
  vi.stubGlobal("fetch", async (input: unknown) => {
    const { pathname } = new URL(String(input));
    return pathname in answers
      ? new Response(JSON.stringify(answers[pathname]), { status: 200 })
      : new Response("{}", { status });
  });
  return (await generate(repository, { defaultBranch: "main", today: "2026-12-15" })).readme;
}

const APACHE = "Apache License 2.0\nVersion 2.0, January 2004\n";

describe("layout 2", () => {
  it("renders a gradle plugin whole", async () => {
    expect(await page("intisy/github-gradle", {
      release: "1.11.3",
      files: {
        ".github/docs-config.yml": "kind: gradle-plugin\nlayout: 2\n"
          + "description: Resolves Gradle dependencies straight from GitHub releases.\n",
        "CONTENT.md": "## Guide\n\nText.\n",
        "LICENSE.txt": APACHE,
      },
    })).toBe(stampPage(`# github-gradle

Resolves Gradle dependencies straight from GitHub releases.

[![Version](https://img.shields.io/github/v/release/intisy/github-gradle?style=flat&color=57606a&label=version)](https://github.com/intisy/github-gradle/releases/latest) [![Apache License 2.0](https://img.shields.io/badge/license-Apache_2.0-57606a?style=flat)](LICENSE.txt)

## Getting started

\`\`\`groovy
plugins {
    id "io.github.intisy.github-gradle" version "1.11.3"
}
\`\`\`

## Guide

Text.

## License

[Apache License 2.0](LICENSE.txt)
`));
  });

  const addon = "kind: addon\nlayout: 2\ndescription: A plugin.\ndiscord: https://discord.gg/x\nwiki_base: \"\"\n";

  it("shows an addon's numbers on one line", async () => {
    const readme = await page("Slimefun5/Slimefun5", {
      release: "5.3.3.8",
      files: { ".github/docs-config.yml": `${addon}bstats: 31272\ndownloads:\n  - modrinth:sf\n` },
      routes: {
        "/v2/project/sf": { downloads: 8886 },
        "/api/v1/plugins/31272/charts/servers/data": [[1, 198]],
      },
    });
    expect(readme).toContain("\n\n8,886 downloads, about 200 servers online.\n\n");
    expect(readme).toContain("Put the jar of the [latest release](https://github.com/Slimefun5/Slimefun5/releases/latest)"
      + " in your server's `plugins` folder and restart.");
    expect(readme).toContain("- [Discord](https://discord.gg/x)");
    expect(readme).toContain("## Servers\n\n<picture>");
    expect(readme).toContain('<img src=".github/readme-generated/servers-light.svg" alt="Servers online, last 90 days" width="720">');
  });

  it("leaves out numbers without a current value", async () => {
    const readme = await page("Slimefun5/Slimefun5", {
      release: "5.3.3.8",
      files: { ".github/docs-config.yml": `${addon}bstats: 31272\ndownloads:\n  - modrinth:sf\n` },
    });
    expect(readme).not.toMatch(/downloads|online|NaN|null|<picture>/);
  });

  it("introduces content that opens with an example", async () => {
    const readme = await page("o/r", {
      release: "1.2.0",
      files: {
        ".github/docs-config.yml": "kind: gradle-plugin\nlayout: 2\ndescription: A plugin.\n",
        "CONTENT.md": "```groovy\nx\n```\n",
      },
    });
    expect(readme).toContain("Once you have the plugin installed you can use it like so:\n\n```groovy\nx");
  });

  it("lets a start file replace the kind's start", async () => {
    const readme = await page("daukle/daukle", {
      release: "0.25.0",
      files: {
        ".github/docs-config.yml": "kind: generic\nlayout: 2\ndescription: A build tool.\n",
        "START.md": "Run `./daukle sync`.",
      },
    });
    expect(readme).toContain("## Getting started\n\nRun `./daukle sync`.");
  });

  it("shows no version and no start for an unreleased repo", async () => {
    const readme = await page("o/r", {
      files: { ".github/docs-config.yml": "kind: gradle-plugin\nlayout: 2\ndescription: A plugin.\n" },
    });
    expect(readme).not.toMatch(/1\.0\.0|Version|Getting started/);
  });

  it("takes the latest release, not the first tag", async () => {
    const readme = await page("Slimefun5/Slimefun5", {
      release: "5.3.3.8",
      routes: { "/repos/Slimefun5/Slimefun5/tags": [{ name: "v5.3.3" }, { name: "5.3.3.8" }] },
      files: { ".github/docs-config.yml": addon },
    });
    expect(readme).toContain(":5.3.3.8\")");
    expect(readme).not.toContain("v5.3.3");
  });

  it("says a status in words", async () => {
    const readme = await page("weivel/core", {
      files: { ".github/docs-config.yml": "kind: generic\nlayout: 2\nstatus: development\ndescription: An engine.\n" },
    });
    expect(readme).toContain("**In development.** Expect breaking changes.");
  });

  it("fails rather than publish a page without its version when the lookup breaks", async () => {
    await expect(page("o/r", {
      files: { ".github/docs-config.yml": "kind: gradle-plugin\nlayout: 2\ndescription: A plugin.\n" },
      release: undefined,
      routes: { "/repos/o/r/tags": [{ name: "1.2.0" }] },
      status: 503,
    })).rejects.toThrow("503");
  });

  const identity = JSON.stringify({ format: 2, name: "core", description: "From naula.", homepage: "https://a.b" });

  it("takes the sentence and the homepage from naula's repo.json", async () => {
    const readme = await page("weivel/core", {
      files: { ".github/docs-config.yml": "kind: generic\nlayout: 2\n", "repo.json": identity },
    });
    expect(readme).toContain("# core\n\nFrom naula.\n");
    expect(readme).toContain("- [Website](https://a.b)");
  });

  it("keeps repo.json out of the old layout", async () => {
    const readme = await page("weivel/core", {
      files: { ".github/docs-config.yml": "kind: generic\ndescription: From the config.\n", "repo.json": identity },
    });
    expect(readme).toContain("From the config.");
    expect(readme).not.toContain("From naula.");
  });

  it("renders the old layout without the key", async () => {
    const readme = await page("o/r", {
      release: "1.2.0",
      files: { ".github/docs-config.yml": "kind: gradle-plugin\ndescription: A plugin.\n" },
    });
    expect(readme).toContain("## What is r?");
  });
});
