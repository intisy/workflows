import { describe, expect, it } from "vitest";

import { stampOf, stampPage } from "./stamp.ts";

const page = stampPage("# a\n\nText.\n");

describe("stamp", () => {
  it("finds a page as it was written, with either line ending", () => {
    expect(stampOf(page)).toBe("intact");
    expect(stampOf(page.replaceAll("\n", "\r\n"))).toBe("intact");
  });

  it("stamps a page made from a Windows checkout", () => {
    const stamped = stampPage("# a\r\n\r\nText.\n");
    expect(stamped).not.toContain("\r");
    expect(stampOf(stamped)).toBe("intact");
  });

  it("sees a word changed by hand", () => {
    expect(stampOf(page.replace("Text", "Test"))).toBe("broken");
  });

  it("says when a page was never stamped", () => {
    expect(stampOf("# a\n")).toBe("missing");
    expect(stampOf("")).toBe("missing");
  });

  it("hides the stamp in a comment that names the sources", () => {
    expect(page).toMatch(/\n<!-- Generated from .*CONTENT\.md.* -->\n$/);
  });
});
