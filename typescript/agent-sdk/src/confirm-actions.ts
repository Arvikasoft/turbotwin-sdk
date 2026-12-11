/**
 * Deterministic destructive-action confirmation.
 *
 * Flow: `call_reducer` hits a confirm-required reducer → the prepared call is
 * stashed here and a `[[confirm:<token>]] <description>` chat line is posted
 * DIRECTLY by the agent (not via the LLM) → the webclient renders the prompt
 * as one-click Confirm/Cancel buttons → clicking sends
 * `[[confirmed:<token>]]` / `[[cancelled:<token>]]` as a normal chat message →
 * the agent's chat pipeline intercepts that decision BEFORE the LLM, verifies
 * the sender is the same human who asked (same session), and executes the
 * stashed call deterministically.
 *
 * The LLM is never in the confirm loop: it cannot mint a token, cannot see the
 * decision message, and cannot self-confirm — prompt injection can at worst
 * ask for a prompt the user still has to click.
 */

import { randomUUID } from 'node:crypto';

/** Agent→user prompt: `[[confirm:<token>]] <description>` */
export const CONFIRM_PROMPT_RE = /^\[\[confirm:([A-Za-z0-9-]+)\]\]\s*([\s\S]*)$/;
/** User→agent decision: `[[confirmed:<token>]]` / `[[cancelled:<token>]]` */
export const CONFIRM_DECISION_RE = /^\[\[(confirmed|cancelled):([A-Za-z0-9-]+)\]\]$/;

/**
 * Single-item destructive reducers allowed to run AFTER a one-click user
 * confirm — an agent that wires a confirm gate carves these out of the hard
 * denylist (see `blockedWithConfirmCarveOut`). Bulk/cascade/clear/admin
 * operations stay blocked outright and are deliberately NOT in this set.
 */
export const CONFIRM_REQUIRED_REDUCERS: ReadonlySet<string> = new Set([
  'DeleteTwin',
  'DeleteTwinProperty',
  'DeleteRelationship',
  'DeleteRelationshipByTwins',
  'DeleteTwinTelemetryLink',
  'DeleteModelVersion',
  'DeleteStreamByStreamName',
  'DeleteAnnotation',
]);

/**
 * The blocked set minus the confirm-required carve-out. Pass the result as
 * `blockedReducers` to `ReducerRegistry` ONLY alongside a wired confirm gate —
 * without the gate this simply unblocks destructive reducers.
 */
export function blockedWithConfirmCarveOut(blocked: ReadonlySet<string>): Set<string> {
  const carve = new Set([...CONFIRM_REQUIRED_REDUCERS].map((r) => r.toLowerCase()));
  return new Set([...blocked].filter((r) => !carve.has(r.toLowerCase())));
}

export interface PendingAction {
  token: string;
  /** Human-readable "what will happen" (shown on the Confirm prompt). */
  description: string;
  /** Session the prompt was posted to — the decision must arrive in it. */
  sessionId: bigint;
  /** Identity hex of the human who triggered the action — only they confirm. */
  requesterHex: string;
  /** The prepared call (connection already routed/bound). */
  execute: () => Promise<string>;
  expiresAt: number;
}

const DEFAULT_TTL_MS = 5 * 60_000;
const MAX_PENDING = 100;

/** In-memory one-shot store for actions awaiting a user click. */
export class PendingActionStore {
  private pending = new Map<string, PendingAction>();

  constructor(private readonly ttlMs: number = DEFAULT_TTL_MS) {}

  add(action: Omit<PendingAction, 'token' | 'expiresAt'>): PendingAction {
    this.sweep();
    // Bound the map — a runaway loop of confirm requests must not grow RAM.
    if (this.pending.size >= MAX_PENDING) {
      const oldest = this.pending.keys().next().value;
      if (oldest !== undefined) this.pending.delete(oldest);
    }
    const full: PendingAction = {
      ...action,
      token: randomUUID(),
      expiresAt: Date.now() + this.ttlMs,
    };
    this.pending.set(full.token, full);
    return full;
  }

  /** One-shot take: returns the action and removes it (expired ⇒ null). */
  take(token: string): PendingAction | null {
    const action = this.pending.get(token);
    if (!action) return null;
    this.pending.delete(token);
    return action.expiresAt >= Date.now() ? action : null;
  }

  private sweep(): void {
    const now = Date.now();
    for (const [token, action] of this.pending) {
      if (action.expiresAt < now) this.pending.delete(token);
    }
  }
}
