import { describe, expect, it } from "vitest";
import { parseDefinition } from "./definition.ts";

const ID = `git:${"a".repeat(40)}`;

function definition(...lines: string[]): string {
  return ["---", ...lines, "---", "# a standard", "check: prose, never read", ""].join("\n");
}

describe("parseDefinition", () => {
  it("reads the tools of a checked standard, its findings being documentation", () => {
    const text = definition("# how it is held", "check:", "  - tool: naula", "    findings: [a, 'b']", "  - tool: \"tarn\"");

    expect(parseDefinition(text)).toEqual({ verification: { kind: "checked", tools: ["naula", "tarn"] } });
  });

  it("reads a sequence at its key's own indentation and a list written as a block", () => {
    expect(parseDefinition(definition("check:", "- tool: naula", "  findings:", "    - a", "    - b"))).toEqual({
      verification: { kind: "checked", tools: ["naula"] },
    });
  });

  it("reads an unchecked standard and CRLF endings", () => {
    const text = definition("unchecked: the client's stack, not ours", "task: ORG-15").replaceAll("\n", "\r\n");

    expect(parseDefinition(text)).toEqual({
      verification: { kind: "unchecked", reason: "the client's stack, not ours", task: "ORG-15" },
    });
  });

  it("reads a link beside the check", () => {
    const text = definition("check:", "  - tool: kit", "link:", `  id: ${ID}`, '  at: ["github:1"]', "  path: docs/a.md");

    expect(parseDefinition(text).link).toEqual({ id: ID, at: ["github:1"], path: "docs/a.md" });
  });

  it.each(["../a.md", "a/../b.md", "/a.md", "a\\b.md", "C:\\a.md", "./a.md", "a//b.md", "a/"])(
    "refuses the link path %s, which is not a plain relative one",
    (path) => {
      const link = ["link:", `  id: ${ID}`, "  at: [github:1]", `  path: ${path}`];

      expect(() => parseDefinition(definition("check:", "  - tool: a", ...link))).toThrow(/relative path/);
    },
  );

  it.each([
    ["no front matter", "# a standard\n"],
    ["front matter never closed", "---\ncheck:\n  - tool: naula\n"],
    ["an unknown field", definition("unchecked: later", "task: A-1", "version: 2")],
    ["a field twice", definition("unchecked: later", "unchecked: never", "task: A-1")],
    ["both check and unchecked", definition("check:", "  - tool: naula", "unchecked: later", "task: A-1")],
    ["a task beside check", definition("check:", "  - tool: naula", "task: A-1")],
    ["no task", definition("unchecked: later")],
    ["no reason", definition("unchecked:", "task: A-1")],
    ["a check with no tool", definition("check:", "  - findings: [a]")],
    ["a check of nothing", definition("check: []")],
    ["a check that carries a command", definition("check:", "  - tool: naula", "    run: rm")],
    ["a link by owner and name", definition("check:", "  - tool: a", "link:", "  id: intisy/x", "  at: [github:1]", "  path: a.md")],
    ["a link with no at", definition("check:", "  - tool: a", "link:", `  id: ${ID}`, "  path: a.md")],
    ["a block scalar", definition("unchecked: >-", "  later", "task: A-1")],
    ["an anchor", definition("unchecked: &a later", "task: A-1")],
    ["an unquoted colon", definition("unchecked: later: much", "task: A-1")],
    ["an unquoted comment", definition("unchecked: later # much", "task: A-1")],
    ["a tab indentation", definition("check:", "\t- tool: naula")],
    ["a stray indentation", definition("check:", "  - tool: naula", "   - tool: tarn")],
    ["an unclosed list", definition("check:", "  - tool: naula", "    findings: [a, b")],
  ])("refuses %s", (_case, text) => {
    expect(() => parseDefinition(text)).toThrow();
  });
});
