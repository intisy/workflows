import { createHash } from "node:crypto";

const STAMP = /\n<!-- Generated from [^\n]* sha256:([0-9a-f]{64}) -->\n$/;

function withPlainLineEndings(text: string): string {
  return text.replaceAll("\r\n", "\n");
}

function fingerprint(page: string): string {
  return createHash("sha256").update(page, "utf8").digest("hex");
}

/** The page with a hidden last line that names its sources and lets a later run see an edit made by hand. */
export function stampPage(text: string): string {
  const page = withPlainLineEndings(text);
  return `${page}\n<!-- Generated from .github/docs-config.yml and CONTENT.md: edit those, not this file. sha256:${fingerprint(page)} -->\n`;
}

/** Whether a committed page is as the generator wrote it; a page without a stamp was never stamped. */
export function stampOf(committed: string): "intact" | "broken" | "missing" {
  const page = withPlainLineEndings(committed);
  const stamp = STAMP.exec(page);
  if (!stamp) return "missing";
  return fingerprint(page.slice(0, stamp.index)) === stamp[1] ? "intact" : "broken";
}
