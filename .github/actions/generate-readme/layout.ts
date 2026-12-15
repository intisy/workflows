import { current, totalDownloads } from "./facts.ts";
import type { FactStore, Reader } from "./facts.ts";
import type { Context } from "./generate-readme.ts";
import { badgeImage, releasesUrl } from "./github.ts";
import type { Theme } from "./theme.ts";

export interface PageInputs {
  theme: Theme;
  facts: FactStore;
  downloads: Reader[];
  servers: Reader | null;
  today: string;
  /** The repo's START.md, or an empty string. */
  start: string;
  /** The rendered examples section, or null. */
  examples: string | null;
  /** Whether the two chart images exist beside the page. */
  chart: boolean;
}

export const CHART_TITLE = "Servers online, last 90 days";
export const CHART_PATHS = { light: ".github/readme-generated/servers-light.svg", dark: ".github/readme-generated/servers-dark.svg" };

type Part = string | null;

const STATUS_TEXT: Record<string, string> = {
  development: "**In development.** Expect breaking changes.",
  maintenance: "**Maintenance only.** Fixes, no new features.",
  archived: "**Archived.** No longer maintained.",
};

export const STATUSES = Object.keys(STATUS_TEXT);

function fenced(language: string, lines: string[]): string {
  return ["```" + language, ...lines, "```"].join("\n");
}

function latestRelease(ctx: Context): string {
  return `${releasesUrl(ctx.repositoryName)}/latest`;
}

function logo(ctx: Context, theme: Theme): Part {
  return theme.logo ? `<img src="${theme.logo}" alt="${ctx.title} logo" height="96">` : null;
}

function versionBadge(ctx: Context, accent: string): Part {
  if (!ctx.release) return null;
  const image = `${badgeImage("release", ctx.repositoryName)}?style=flat&color=${accent}&label=version`;
  return `[![Version](${image})](${latestRelease(ctx)})`;
}

function licenceBadge(ctx: Context, accent: string): Part {
  if (!ctx.licenseName || !ctx.licenseFile) return null;
  const slug = ctx.licenseSlug.replaceAll("-", "--");
  return `[![${ctx.licenseName}](https://img.shields.io/badge/license-${slug}-${accent}?style=flat)](${ctx.licenseFile})`;
}

function badges(ctx: Context, accent: string): Part {
  return [versionBadge(ctx, accent), licenceBadge(ctx, accent)].filter(Boolean).join(" ") || null;
}

function numbers({ facts, downloads, servers, today }: PageInputs): Part {
  const total = totalDownloads(facts, downloads, today);
  const online = servers ? current(facts, servers.key, today) : null;
  const parts = [
    total === null ? null : `${total.toLocaleString("en-US")} downloads`,
    online === null ? null : `about ${Math.round(online / 10) * 10} servers online`,
  ].filter(Boolean);
  return parts.length > 0 ? `${parts.join(", ")}.` : null;
}

function chart(inputs: PageInputs): Part {
  if (!inputs.chart) return null;
  return [
    "## Servers",
    "",
    "<picture>",
    `  <source media="(prefers-color-scheme: dark)" srcset="${CHART_PATHS.dark}">`,
    `  <img src="${CHART_PATHS.light}" alt="${CHART_TITLE}" width="720">`,
    "</picture>",
  ].join("\n");
}

function requirements(ctx: Context): Part {
  const items = ctx.getList("requirements");
  return items.length > 0 ? `Requires ${items.join(", ")}.` : null;
}

const STARTS: Record<string, (ctx: Context) => Part> = {
  "gradle-plugin": (ctx) => fenced("groovy", [
    "plugins {", `    id "${ctx.pluginId}" version "${ctx.tag}"`, "}",
  ]),
  "java-library": (ctx) => fenced("groovy", [
    "plugins {", `    id "${ctx.get("gradle_plugin_id")}" version "${ctx.get("dependency_plugin_version")}"`, "}",
    "",
    "dependencies {", `    githubImplementation "${ctx.org}:${ctx.artifact}:${ctx.tag}"`, "}",
  ]),
  "npm-package": (ctx) => (ctx.package.name ? fenced("bash", [`npm install ${String(ctx.package.name)}`]) : null),
  addon: (ctx) => `Put the jar of the [latest release](${latestRelease(ctx)}) in your server's \`plugins\` folder and restart.`,
};

function start(ctx: Context, startFile: string): Part {
  const text = startFile || (ctx.release ? STARTS[ctx.kindName]?.(ctx) : null);
  return text ? `## Getting started\n\n${text}` : null;
}

function content(ctx: Context): Part {
  if (!ctx.content) return null;
  const intro = ctx.content.startsWith("```") ? ctx.get("content_intro") : "";
  return intro ? `${intro}\n\n${ctx.content}` : ctx.content;
}

function developers(ctx: Context): Part {
  if (ctx.kindName !== "addon" || !ctx.release) return null;
  return `## For developers\n\nDepend on it with [github-gradle](${ctx.get("gradle_plugin_url")}):\n\n` + fenced("kotlin", [
    "plugins {", `    id("${ctx.get("gradle_plugin_id")}") version "${ctx.get("gradle_plugin")}"`, "}",
    "",
    "dependencies {", `    "githubCompileOnly"("${ctx.org}:${ctx.artifact}:${ctx.tag}")`, "}",
  ]);
}

function links(ctx: Context): Part {
  const homepage = String(ctx.identity.homepage ?? "");
  const entries = ctx.getList("links").map((entry) => entry.split(/:\s+(.*)/s)).map(([label, url]) => [label, url]);
  if (homepage) entries.unshift(["Website", homepage]);
  if (ctx.get("discord")) entries.push(["Discord", ctx.get("discord")]);
  return entries.length > 0 ? "## Links\n\n" + entries.map(([label, url]) => `- [${label}](${url})`).join("\n") : null;
}

function licence(ctx: Context): Part {
  return ctx.licenseName && ctx.licenseFile ? `## License\n\n[${ctx.licenseName}](${ctx.licenseFile})` : null;
}

export function renderLayoutTwo(ctx: Context, inputs: PageInputs): string {
  return [
    logo(ctx, inputs.theme),
    `# ${ctx.title}`,
    ctx.description,
    badges(ctx, inputs.theme.accent),
    STATUS_TEXT[ctx.get("status")] ?? null,
    numbers(inputs),
    requirements(ctx),
    start(ctx, inputs.start),
    content(ctx),
    inputs.examples,
    chart(inputs),
    developers(ctx),
    links(ctx),
    licence(ctx),
  ].filter(Boolean).join("\n\n");
}
