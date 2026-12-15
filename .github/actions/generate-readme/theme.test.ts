import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";

import { NEUTRAL_ACCENT, readTheme } from "./theme.ts";

let root = "";

beforeEach(() => {
  root = mkdtempSync(join(tmpdir(), "theme-"));
  mkdirSync(join(root, "theme"));
});

afterEach(() => {
  rmSync(root, { recursive: true, force: true });
  vi.restoreAllMocks();
});

function tokens(value: unknown): void {
  writeFileSync(join(root, "theme", "tokens.json"), JSON.stringify(value));
}

describe("theme", () => {
  it("reads color.accent from a design tokens file", () => {
    tokens({ color: { accent: { $type: "color", $value: "#3B82F6" } } });
    expect(readTheme(root).accent).toBe("3b82f6");
  });

  it("gives a repo without a theme the neutral accent and no logo", () => {
    expect(readTheme(join(root, "missing"))).toEqual({ accent: NEUTRAL_ACCENT, logo: null });
  });

  it("falls back and warns on an unusable accent", () => {
    const stderr = vi.spyOn(process.stderr, "write").mockReturnValue(true);
    tokens({ color: { accent: { $value: "oklch(0.6 0.2 250)" } } });
    expect(readTheme(root).accent).toBe("57606a");
    expect(String(stderr.mock.calls[0][0])).toMatch(/theme\/tokens\.json.*oklch\(0\.6 0\.2 250\)/);
  });

  it("finds the logo", () => {
    writeFileSync(join(root, "theme", "logo.svg"), "<svg/>");
    expect(readTheme(root).logo).toBe("theme/logo.svg");
  });
});
