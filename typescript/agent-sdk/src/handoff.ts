/**
 * Agent → Claude Code handoff emit path.
 *
 * `createHandoffBundle` writes a **distilled** bundle to the agent-memory
 * module's `handoff_bundle` table (never a transcript, never secrets — the
 * reducer enforces a 32 KiB payload cap server-side, room for a memory
 * snapshot) and returns the
 * unguessable `bundleId` plus the copy-pasteable `/handoff <id>` resume line
 * the human runs in their local Claude Code session.
 *
 * The bundle id is generated HERE (crypto UUID) rather than by the module,
 * following the client-generated-id convention (`checkpoint_id`, export
 * `request_id`): the emitter must show the resume line synchronously, and a
 * reducer cannot return data. The server validates length/charset/uniqueness.
 */
import { randomUUID } from 'node:crypto';
import { awaitReducer } from './tools/reducer-helpers.js';
import type { IdentityLike } from './user-tokens.js';

/** Minimal structural shape of the memory-module connection this needs. */
export interface HandoffConnectionLike {
  reducers: {
    createHandoffBundle(args: {
      bundleId: string;
      kind: string;
      summary: string;
      artifactsJson: string;
      sourceSessionId: bigint | undefined;
      sourceThreadId: string | undefined;
      targetOrg: string;
      targetProject: string | undefined;
      createdBy: IdentityLike;
    }): Promise<void> | void;
  };
}

export interface CreateHandoffBundleArgs {
  /** Domain switch for the resume skill's tail: 'incident' | 'twin' (extensible). */
  kind: 'incident' | 'twin' | (string & {});
  /** Distilled conversation/task summary. Never a transcript, never secrets. */
  summary: string;
  /** Structured artifacts (diagnosis, queries run, selected twins, open task, repo ref...). */
  artifacts?: Record<string, unknown>;
  /** Back-link: mp chat session id of the source conversation. */
  sourceSessionId?: bigint | null;
  /** Back-link: the emitting agent's checkpoint thread_id. */
  sourceThreadId?: string | null;
  /** MCP binding target for the resumed session. */
  targetOrg: string;
  targetProject?: string | null;
  /** The human principal being escalated for — the only identity that can see/claim the bundle. */
  createdBy: IdentityLike;
}

export interface CreateHandoffBundleResult {
  bundleId: string;
  /** The line the human runs locally, e.g. `/handoff 550e8400-...`. */
  resumeCommand: string;
}

/**
 * Emit a handoff bundle. Throws on server rejection (not an agent, payload
 * too big, etc.) — bounded by `awaitReducer` so a dropped socket can't hang
 * the agent turn.
 */
export async function createHandoffBundle(
  conn: HandoffConnectionLike,
  args: CreateHandoffBundleArgs,
): Promise<CreateHandoffBundleResult> {
  const bundleId = randomUUID();
  await awaitReducer(
    () =>
      conn.reducers.createHandoffBundle({
        bundleId,
        kind: args.kind,
        summary: args.summary,
        artifactsJson: JSON.stringify(args.artifacts ?? {}),
        sourceSessionId: args.sourceSessionId ?? undefined,
        sourceThreadId: args.sourceThreadId ?? undefined,
        targetOrg: args.targetOrg,
        targetProject: args.targetProject ?? undefined,
        createdBy: args.createdBy,
      }),
    'create_handoff_bundle',
  );
  return { bundleId, resumeCommand: `/handoff ${bundleId}` };
}

/**
 * The model retypes a tool's `/handoff <id>` command in its reply and can drop
 * or change characters, which leaves the user a command that resumes nothing.
 * Replace each `/handoff` token that shares the real id's first 8 characters
 * with the exact command, and append the command when the reply quotes none.
 */
export function repairHandoffCommands(reply: string, commands: readonly string[] = []): string {
  let out = reply;
  for (const cmd of commands) {
    const id = cmd.slice('/handoff '.length);
    out = out.replace(/\/handoff\s+([A-Za-z0-9_-]+)/g, (m, tok: string) =>
      tok !== id && tok.slice(0, 8) === id.slice(0, 8) ? cmd : m,
    );
    if (!out.includes(cmd)) out += `\n\n${cmd}`;
  }
  return out;
}
