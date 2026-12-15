import { UnreadableRepositoryError } from "./repository-reader.ts";

export type Finding = { level: "error" | "warning" | "notice"; message: string };

/**
 * What stopped a judgement, as a finding: a repo nobody could read proves nothing either way, so it fails only a push
 * to a working branch, as naula's `standard-unverifiable` does.
 */
export function findingOf(subject: string, error: unknown, workingBranchPush: boolean): Finding {
  const isOnlyUnproven = error instanceof UnreadableRepositoryError && !workingBranchPush;
  return { level: isOnlyUnproven ? "warning" : "error", message: `${subject}: ${(error as Error).message}` };
}

export function uncheckedFinding(subject: string, reason: string, task: string): Finding {
  return { level: "notice", message: `${subject} is unchecked: ${reason} (task ${task})` };
}

export function missingToolMessage(subject: string, word: string): string {
  return `${subject} names the tool "${word}", which is not in tools.json`;
}

/** A workflow command, its text escaped: a finding quotes other repos, whose line breaks could start a command. */
export function renderFinding({ level, message }: Finding): string {
  const escaped = message.replaceAll("%", "%25").replaceAll("\r", "%0D").replaceAll("\n", "%0A");
  return `::${level}::${escaped}`;
}
