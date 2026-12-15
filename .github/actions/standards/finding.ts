import { UnreadableRepositoryError } from "./repository-reader.ts";

export type Finding = { level: "error" | "warning" | "notice"; message: string };

/** An error whose message may quote a private registry; `publicMessage` quotes nothing of it. */
export class QuotingError extends Error {
  readonly publicMessage: string;

  constructor(message: string, publicMessage: string) {
    super(message);
    this.publicMessage = publicMessage;
  }
}

/**
 * A repo nobody could read proves nothing either way, so it fails only a push to a working branch, as naula's
 * `standard-unverifiable` does.
 */
function levelOf(error: unknown, workingBranchPush: boolean): Finding["level"] {
  return error instanceof UnreadableRepositoryError && !workingBranchPush ? "warning" : "error";
}

function publicMessageOf(error: unknown): string {
  if (error instanceof QuotingError) return error.publicMessage;
  if (error instanceof UnreadableRepositoryError) {
    return "a repo it is read from could not be read: it is gone, did not answer, or the token may not read it";
  }
  return "its check could not be decided";
}

/** What stopped a judgement, in full: only for the registry's own run. */
export function findingOf(subject: string, error: unknown, workingBranchPush: boolean): Finding {
  return { level: levelOf(error, workingBranchPush), message: `${subject}: ${(error as Error).message}` };
}

/** What stopped a judgement in a consumer's run, whose log may be public while the registry is private. */
export function publicFindingOf(subject: string, error: unknown, workingBranchPush: boolean): Finding {
  return { level: levelOf(error, workingBranchPush), message: `${subject}: ${publicMessageOf(error)}` };
}

/** A workflow command, its text escaped: a finding quotes other repos, whose line breaks could start a command. */
export function renderFinding({ level, message }: Finding): string {
  const escaped = message.replaceAll("%", "%25").replaceAll("\r", "%0D").replaceAll("\n", "%0A");
  return `::${level}::${escaped}`;
}
