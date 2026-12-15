import { existsSync, readFileSync } from "node:fs";
import { join } from "node:path";

export interface Theme {
  /** Six lower-case hex digits without the leading hash, the form shields.io takes. */
  accent: string;
  logo: string | null;
}

export const NEUTRAL_ACCENT = "57606a";

const TOKENS_PATH = "theme/tokens.json";
const LOGO_PATH = "theme/logo.svg";

function accentValue(text: string): unknown {
  try {
    const tokens = JSON.parse(text) as { color?: { accent?: { $value?: unknown } } } | null;
    return tokens?.color?.accent?.$value;
  } catch {
    return text.trim().slice(0, 40);
  }
}

function readAccent(root: string): string {
  const path = join(root, TOKENS_PATH);
  if (!existsSync(path)) return NEUTRAL_ACCENT;
  const value = accentValue(readFileSync(path, "utf8"));
  const hex = /^#([0-9a-f]{6})$/i.exec(String(value));
  if (hex) return hex[1].toLowerCase();
  process.stderr.write(`generate-readme: ${TOKENS_PATH}: color.accent '${String(value)}' is not #rrggbb, using ${NEUTRAL_ACCENT}\n`);
  return NEUTRAL_ACCENT;
}

export function readTheme(root: string): Theme {
  return { accent: readAccent(root), logo: existsSync(join(root, LOGO_PATH)) ? LOGO_PATH : null };
}
