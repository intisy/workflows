import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { afterEach, beforeEach, describe, expect, it } from "vitest";

import { checkPage } from "./check.ts";
import type { PageSource } from "./check.ts";

let root = "";

beforeEach(() => {
  root = mkdtempSync(join(tmpdir(), "check-"));
  writeFileSync(join(root, "LICENSE"), "MIT License");
});

afterEach(() => rmSync(root, { recursive: true, force: true }));

const clean: PageSource = {
  sentence: "Does one thing.", sentenceIsTwice: false, prose: ["## Guide\n\nText."], configured: { kind: "generic", layout: "2" }, knownKeys: ["kind", "layout", "status"],
};

function rules(readme: string, source: Partial<PageSource> = {}): string[] {
  return checkPage(readme, { ...clean, ...source }, root).map((finding) => finding.split(":")[0]);
}

const badge = "[![Version](https://img.shields.io/x)](https://example.com)";

describe("check", () => {
  it("has no findings for a clean page", () => {
    expect(rules(`# a\n\nDoes one thing.\n\n${badge}\n\n## Guide\n\n[MIT](LICENSE)\n`)).toEqual([]);
  });

  it("refuses a missing or a long sentence", () => {
    expect(rules("# a\n", { sentence: "" })).toEqual(["sentence-missing"]);
    expect(rules("# a\n", { sentence: "x".repeat(120) })).toEqual([]);
    expect(rules("# a\n", { sentence: "x".repeat(121) })).toEqual(["sentence-long"]);
  });

  it("refuses a sentence written in two places", () => {
    expect(rules("# a\n", { sentenceIsTwice: true })).toEqual(["sentence-twice"]);
  });

  it("refuses a placeholder left in the page", () => {
    expect(rules("# a\n\n{{ tag }}\n")).toEqual(["placeholder-left"]);
  });

  it("leaves an actions expression alone", () => {
    expect(rules("# a\n\n```yaml\nx: ${{ github.sha }}\n```\n")).toEqual([]);
  });

  it("refuses a link or image to a file that is not there", () => {
    expect(rules("# a\n\n[x](docs/no.md)\n\n<img src=\"no.svg\" alt=\"x\">\n")).toEqual(["link-broken", "link-broken"]);
    expect(rules("# a\n\n[x](#guide) [y](https://a.b) [z](mailto:a@b.c) [w](LICENSE#top)\n")).toEqual([]);
  });

  it("refuses a skipped heading level", () => {
    expect(rules("# a\n\n### c\n")).toEqual(["heading-skipped"]);
  });

  it("refuses content with its own title", () => {
    expect(rules("# a\n", { prose: ["# My title\n\nText."] })).toEqual(["second-title"]);
  });

  it("does not take a hash inside a code fence for a title", () => {
    expect(rules("# a\n\n```sh\n# comment\n### x\n```\n", { prose: ["```sh\n# comment\n```"] })).toEqual([]);
  });

  it("refuses an image without alternative text", () => {
    expect(rules("# a\n\n![](LICENSE)\n\n<img src=\"LICENSE\">\n")).toEqual(["alt-missing", "alt-missing"]);
  });

  it("refuses more than four badges", () => {
    expect(rules(`# a\n\n${Array(5).fill(badge).join(" ")}\n`)).toEqual(["badges-many"]);
  });

  it("refuses a long dash", () => {
    expect(rules("# a\n\none \u2014 two\n")).toEqual(["dash"]);
  });

  it("refuses an unknown key or status", () => {
    expect(rules("# a\n", { configured: { kind: "generic", statsu: "x" } })).toEqual(["key-unknown"]);
    expect(rules("# a\n", { configured: { status: "done" } })).toEqual(["key-unknown"]);
  });
});
