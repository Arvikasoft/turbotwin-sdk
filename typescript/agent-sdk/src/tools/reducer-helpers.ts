import type { SpacetimeConnections } from '@turbotwin/sdk';

/**
 * Resolves the connection set authenticated as the CURRENT chat caller (via the
 * user-token relay), or a string saying why it can't (not on a project page,
 * no relayed token, ...), or `null` for no stated reason. Read from the ambient
 * `AgentCallContext`, so it returns the right caller per tool invocation.
 *
 * When a write tool is given one of these, it runs the write on the caller's
 * connection so SERVER-SIDE RBAC evaluates the human's role — closing the
 * confused-deputy hole where a privileged agent token acted as a write proxy
 * for any chat participant. If it returns a string or `null`, the tool fails
 * closed (refuses, quoting the string) rather than falling back to the agent's
 * identity.
 */
export type CallerConnectionResolver = () => Promise<SpacetimeConnections | string | null>;

/**
 * Modules whose writes are caller-scoped by default — the confused-deputy
 * surface. `multiplayer`/`memory` stay on the agent connection: the agent
 * legitimately acts as itself there (UI/camera commands, its own memory).
 */
export const DEFAULT_CALLER_SCOPED_MODULES: ReadonlySet<string> = new Set(['core', 'telemetry']);

/**
 * Decide whether a reducer call runs as the caller or as the agent.
 *
 * - No resolver configured → `'agent'` (backward-compatible default).
 * - Reducer in the agent-privileged allowlist → `'agent'` (the onboarding /
 *   provisioning carve-out: operations the agent is legitimately empowered to
 *   do that the end-user cannot — e.g. first-run onboarding).
 * - Reducer's module is caller-scoped → `'caller'` (server RBAC checks the human).
 * - Otherwise → `'agent'` (mp/memory/unknown-module).
 */
export function routeReducer(opts: {
  module: string | undefined;
  reducerName: string;
  hasResolver: boolean;
  agentPrivileged: ReadonlySet<string>;
  callerScopedModules: ReadonlySet<string>;
}): 'caller' | 'agent' {
  if (!opts.hasResolver) return 'agent';
  if (opts.agentPrivileged.has(opts.reducerName.toLowerCase())) return 'agent';
  if (opts.module && opts.callerScopedModules.has(opts.module)) return 'caller';
  return 'agent';
}

/**
 * Shared helper for agent write tools.
 *
 * This SDK's generated reducer accessors (`conn.reducers.X(args)`) return a
 * `Promise<void>` that RESOLVES when the server acks the reducer as `Ok` and
 * REJECTS with a `SenderError` when the reducer returns `Err(String)` — auth
 * rejection, validation failure, "twin not found", etc.
 *
 * Fire-and-forget tool handlers used to drop that promise, so the model was told
 * a write succeeded even when the server rejected it, and the rejection surfaced
 * only as an unhandled promise rejection (a silent write failure, which made
 * the model retry without end). Every write tool must
 * `await awaitReducer(() => conn.reducers.X({...}), 'label')` inside its
 * try/catch so the real outcome reaches the LLM.
 *
 * The wait is bounded: if the socket drops mid-call the reducer-result message
 * never arrives and the promise would hang forever, stalling the agent turn. On
 * timeout we reject (the caller reports failure) instead of blocking. The same
 * holds for procedure calls, so `op` may return a value, which is passed through.
 */
export async function awaitReducer<T = void>(op: () => Promise<T> | T, label: string, timeoutMs = 15_000): Promise<T> {
  // `.then(op)` turns a synchronous throw inside `op` into a rejection too.
  const call = Promise.resolve().then(op);
  // If the timeout wins the race the reducer promise may still reject later;
  // swallow it here so it never becomes an unhandledRejection.
  call.catch(() => {});

  let timer: ReturnType<typeof setTimeout> | undefined;
  const timeout = new Promise<never>((_, reject) => {
    timer = setTimeout(
      () =>
        reject(new Error(`${label} timed out after ${timeoutMs}ms (the server may still apply it; check before retrying)`)),
      timeoutMs,
    );
  });

  try {
    return await Promise.race([call, timeout]);
  } finally {
    if (timer) clearTimeout(timer);
  }
}
