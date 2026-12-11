/**
 * MCP Tool Loader
 *
 * Thin wrapper over `@langchain/mcp-adapters` that connects to a single MCP
 * server over a long-lived stdio subprocess and exposes its tools as
 * `StructuredToolInterface[]` for use in an agent's `getTools()`.
 *
 * One subprocess is spawned per `createMcpTools()` call and kept alive for the
 * lifetime of the agent — there is NO spawn-per-message and NO reconnect-per-call.
 * The adapters' `MultiServerMCPClient` owns the stdio transport; we enable its
 * built-in guarded restart-on-crash so a single transport error triggers one
 * reconnect attempt rather than tearing the agent down.
 *
 * Intended usage from a `BaseAgent` subclass:
 *   - call `createMcpTools(spec)` in the subclass `start()` (before `initialize`)
 *     and feed the returned `tools` into `getTools()` / `initialize(extraTools)`;
 *   - surface `health()` in the subclass `getStatus()`;
 *   - call `close()` in the subclass `stop()` for clean teardown.
 */

import { DynamicStructuredTool, type StructuredToolInterface } from '@langchain/core/tools';
// Type-only — the value is loaded lazily inside createMcpTools (see below) so
// that importing this module (and therefore `@turbotwin/agent-sdk`) never runs
// @langchain/mcp-adapters' module top-level.
import type { MultiServerMCPClient } from '@langchain/mcp-adapters';

/** Specification for a single stdio MCP server. */
export interface McpServerSpec {
  /** Logical name for the server (used in logs and health). */
  name: string;
  /** The executable to run (e.g. `node`, `python`, `npx`). */
  command: string;
  /** Command-line arguments passed to the executable. */
  args?: string[];
  /** Extra environment variables for the spawned process. */
  env?: Record<string, string>;
  /** Working directory for the spawned process. */
  cwd?: string;
  /**
   * Liveness-probe interval in milliseconds (protocol-level MCP ping).
   * Defaults to 30_000; set to 0 to disable the monitor.
   */
  healthCheckMs?: number;
}

/** Lightweight status snapshot for an MCP tool loader. */
export interface McpHealth {
  /** Server name (echoes the spec). */
  name: string;
  /** Whether the loader currently believes the transport is connected. */
  connected: boolean;
  /** Subprocess PID, if it could be discovered (best-effort). */
  pid: number | null;
  /** Number of tools loaded from the server. */
  toolCount: number;
  /** Most recent error message observed, if any. */
  lastError: string | null;
  /**
   * Times the subprocess was observed to have been replaced (PID change —
   * the adapters' silent restart-on-crash). Server-side in-memory state
   * (conversation stores, caches) does NOT survive a restart; consumers can
   * watch this to know context may have been wiped.
   */
  restarts: number;
}

/** Handle returned by {@link createMcpTools}. */
export interface McpToolHandle {
  /** Tools loaded from the MCP server, ready for `getTools()`. */
  tools: StructuredToolInterface[];
  /** Tear down the subprocess and all connections. Call from `stop()`. */
  close: () => Promise<void>;
  /** Current health snapshot. Surface this in `getStatus()`. */
  health: () => McpHealth;
}

/** Mutable health state shared between the loader, the monitor, and health(). */
export interface McpLivenessState {
  connected: boolean;
  pid: number | null;
  lastError: string | null;
  restarts: number;
}

/**
 * Start a liveness monitor over an MCP connection: every `intervalMs` it runs a
 * protocol-level ping and re-probes the subprocess PID, mutating `state`:
 * - ping fails → `connected=false` + lastError (a dead/hung subprocess is
 *   finally VISIBLE — previously `connected` was a startup snapshot, so the
 *   agent's prompt kept advertising a dead tool forever);
 * - ping succeeds after a failure → `connected=true` (restart recovery);
 * - PID change → `restarts++` (the adapters' silent restart wipes server-side
 *   in-memory state; consumers can watch this).
 *
 * The interval is unref'd so it never holds the process open. Injectable
 * `ping`/`getPid` keep this unit-testable without spawning subprocesses.
 */
export function startMcpLivenessMonitor(opts: {
  name: string;
  intervalMs: number;
  ping: () => Promise<void>;
  getPid: () => Promise<number | null>;
  state: McpLivenessState;
  /** Called after a PID change — the replacement child has a fresh stderr stream,
   *  so the pump must be re-attached or its output is lost from then on. */
  onRestart?: () => void | Promise<void>;
  /**
   * True while a tool call is outstanding; such a tick is SKIPPED.
   *
   * An MCP server processes requests serially, so a ping issued during a long
   * call (Genie routinely exceeds 10s) queues behind it and times out. The MCP
   * SDK answers its own timeout by sending `notifications/cancelled`
   * (shared/protocol.ts `cancel`) — and that notification tears the FastMCP
   * stdio session down mid-call: the next inbound message raises
   * BrokenResourceError in `stdin_reader`, the task group propagates it, and
   * the subprocess dies, taking the in-flight Genie conversation with it. The
   * agent then reports "the data connection isn't connected" for a query that
   * had in fact already started successfully.
   *
   * A tool call still being served is itself proof of life, so the probe adds
   * nothing while one is outstanding and can only do harm.
   */
  isBusy?: () => boolean;
}): { stop: () => void } {
  const { name, intervalMs, ping, getPid, state, onRestart, isBusy } = opts;
  // Reentrancy guard: a HUNG (not cleanly dead) transport makes ping wait for
  // its request timeout, which can exceed the tick interval — without the
  // guard, hanging pings stack up unboundedly against a wedged subprocess.
  let inFlight = false;
  const tick = async (): Promise<void> => {
    if (inFlight) return;
    if (isBusy?.()) return;
    inFlight = true;
    try {
      await ping();
      if (!state.connected) {
        console.log(`[agent-sdk] MCP server "${name}" liveness restored`);
      }
      state.connected = true;
      const pid = await getPid();
      if (pid !== null) {
        if (state.pid !== null && pid !== state.pid) {
          state.restarts += 1;
          console.warn(
            `[agent-sdk] MCP server "${name}" subprocess restarted (pid ${state.pid} → ${pid}); ` +
              'server-side in-memory state (conversations, caches) was wiped',
          );
          await onRestart?.();
        }
        state.pid = pid;
      }
    } catch (error) {
      const msg = error instanceof Error ? error.message : String(error);
      if (state.connected) {
        console.warn(`[agent-sdk] MCP server "${name}" liveness ping failed: ${msg}`);
      }
      state.connected = false;
      state.lastError = msg;
    } finally {
      inFlight = false;
    }
  };
  const timer = setInterval(() => {
    void tick();
  }, intervalMs);
  timer.unref?.();
  return {
    stop: () => clearInterval(timer),
  };
}

/** The adapters' underlying stdio transport, or null. Its exact shape is internal. */
async function getTransport(client: MultiServerMCPClient, name: string): Promise<any | null> {
  try {
    const mcpClient = await client.getClient(name);
    return (mcpClient as any)?.transport ?? null;
  } catch {
    return null;
  }
}

/** Best-effort PID extraction from the adapters' underlying transport/client. */
async function discoverPid(client: MultiServerMCPClient, name: string): Promise<number | null> {
  const transport = await getTransport(client, name);
  // The adapters keep the spawned ChildProcess on the stdio transport; the
  // exact path is internal, so probe a couple of plausible shapes defensively.
  const pid = (transport?._process ?? transport?.process ?? transport?._child)?.pid;
  return typeof pid === 'number' ? pid : null;
}

/**
 * Forward the subprocess's stderr into THIS process's stderr.
 *
 * The MCP SDK defaults a stdio child to `stderr: 'inherit'`, which hands the child
 * our raw fd 2. Every log-pane capture in the platform is a JS-level monkey-patch of
 * `process.stderr.write` (`@turbotwin/sdk` `service/log-capture.ts`), and a child
 * writing straight to the inherited fd bypasses it entirely — so MCP server output
 * reached the container's console but never the ring buffer, never the org's service log,
 * never the log pane. Spawning with `stderr: 'pipe'` and re-emitting through
 * `process.stderr.write` puts it back on the patched path.
 *
 * Idempotent: a re-attach after the adapters' silent restart replaces the listener on
 * a NEW stream, so no double-forwarding of the same bytes.
 */
export async function pipeStderr(client: MultiServerMCPClient, name: string): Promise<void> {
  try {
    const stderr = (await getTransport(client, name))?.stderr;
    if (!stderr?.on) return;
    stderr.removeAllListeners?.('data');
    stderr.on('data', (chunk: unknown) => {
      // One prefix per chunk, not per line: chunks are about a line each, and
      // splitting them changes nothing the log pane shows.
      process.stderr.write(`[mcp:${name}] ${String(chunk)}`);
    });
  } catch {
    // Diagnostics only — never let log plumbing break tool loading.
  }
}

/**
 * Spawn a single long-lived stdio MCP subprocess and load its tools.
 *
 * The subprocess is started immediately (connect-on-creation) and the returned
 * `tools` are loaded once. A guarded restart-on-crash path is enabled via the
 * adapters' `restart` option (single reconnect attempt); failures are surfaced
 * through `health()` rather than thrown after initial connection.
 *
 * @param spec - The stdio MCP server to connect to.
 * @returns A handle with the loaded `tools`, a `close()` teardown, and `health()`.
 */
export async function createMcpTools(spec: McpServerSpec): Promise<McpToolHandle> {
  const state: McpLivenessState = { connected: false, pid: null, lastError: null, restarts: 0 };

  let client: MultiServerMCPClient | null = null;
  let tools: StructuredToolInterface[] = [];
  // Outstanding tool calls. Gates the liveness probe — see `isBusy` on
  // startMcpLivenessMonitor for why a ping during a call is destructive.
  let inFlightCalls = 0;
  try {
    // Lazy-load the adapter. Importing @langchain/mcp-adapters executes module
    // top-level code that can throw (e.g. a Zod-version mismatch in
    // CallToolResultContentSchema); doing it here — only when an agent actually
    // requests MCP tools — keeps that fault contained instead of crashing every
    // consumer that merely imports the SDK. Construction + tool load are inside
    // the try so a broken adapter degrades to zero tools + a health error.
    const { MultiServerMCPClient } = await import('@langchain/mcp-adapters');
    client = new MultiServerMCPClient({
      // Keep adapter behavior conservative: do not throw on a single tool that
      // fails to load; we want the agent to come up with whatever loaded.
      throwOnLoadError: false,
      // Prefix tool names with the server name to avoid collisions with the
      // agent's native tools.
      prefixToolNameWithServerName: true,
      mcpServers: {
        [spec.name]: {
          transport: 'stdio',
          command: spec.command,
          args: spec.args ?? [],
          // NOT the default 'inherit' — see pipeStderr. Inheriting fd 2 routes the
          // child around the log-capture patch, so its output never reaches the pane.
          stderr: 'pipe',
          ...(spec.env ? { env: spec.env } : {}),
          ...(spec.cwd ? { cwd: spec.cwd } : {}),
          // Guarded restart-on-crash: a single transport error triggers one
          // reconnect attempt; state is surfaced via health().
          restart: {
            enabled: true,
            maxAttempts: 1,
            delayMs: 1000,
          },
        },
      },
    });

    // Spawns the subprocess and loads tools once. Long-lived from here on.
    const loaded = await client.getTools(spec.name);
    tools = (loaded as unknown as StructuredToolInterface[]).map((tool) =>
      withInFlightTracking(tool, {
        onStart: () => {
          inFlightCalls += 1;
        },
        onEnd: () => {
          inFlightCalls -= 1;
        },
      }),
    );
    state.connected = true;
  } catch (error) {
    state.lastError = error instanceof Error ? error.message : String(error);
    state.connected = false;
    console.warn(`[agent-sdk] MCP server "${spec.name}" failed to start: ${state.lastError}`);
  }

  state.pid = state.connected && client ? await discoverPid(client, spec.name) : null;
  if (state.connected && client) await pipeStderr(client, spec.name);

  // Liveness monitor: protocol-level ping + PID re-probe. Without it,
  // `connected` was a startup snapshot — a subprocess that died after the
  // adapters' single silent restart attempt was NEVER detected, so consumers
  // (system prompts, tool lists) kept advertising a dead tool.
  const intervalMs = spec.healthCheckMs ?? 30_000;
  let monitor: { stop: () => void } | null = null;
  if (state.connected && client && intervalMs > 0) {
    const liveClient = client;
    monitor = startMcpLivenessMonitor({
      name: spec.name,
      intervalMs,
      ping: async () => {
        const mcpClient = await liveClient.getClient(spec.name);
        if (!mcpClient) throw new Error('MCP client unavailable');
        // Explicit timeout: the MCP SDK's default request timeout is 60s —
        // useless as a liveness probe. A hung subprocess must be detected
        // within one tick, so cap the ping at the interval.
        //
        // This used to cap at 10s "well under the interval" for faster
        // detection. That traded a real hazard for a cosmetic gain: a ping
        // that times out CANCELS, and a cancellation mid-call kills the
        // session (see `isBusy`). `isBusy` closes the common case, but a call
        // that starts just after a tick still races the timeout, so the
        // timeout itself must not be shorter than a legitimate call.
        // Detection latency is bounded by the reentrancy guard regardless.
        const timeout = Math.max(1_000, intervalMs);
        await (
          mcpClient as unknown as {
            ping: (o?: { timeout?: number }) => Promise<unknown>;
          }
        ).ping({ timeout });
      },
      getPid: () => discoverPid(liveClient, spec.name),
      onRestart: () => pipeStderr(liveClient, spec.name),
      state,
      isBusy: () => inFlightCalls > 0,
    });
  }

  const close = async (): Promise<void> => {
    monitor?.stop();
    monitor = null;
    try {
      if (client) await client.close();
    } catch (error) {
      state.lastError = error instanceof Error ? error.message : String(error);
    } finally {
      state.connected = false;
      state.pid = null;
    }
  };

  const health = (): McpHealth => ({
    name: spec.name,
    connected: state.connected,
    pid: state.pid,
    toolCount: tools.length,
    lastError: state.lastError,
    restarts: state.restarts,
  });

  return { tools, close, health };
}

/**
 * Instrument a tool so the caller can count outstanding invocations.
 *
 * Used to gate the liveness probe: while any MCP tool call is in flight the
 * probe must stay quiet, because a ping queued behind a serially-processed
 * call times out and the resulting `notifications/cancelled` kills the stdio
 * session (see `isBusy` on {@link startMcpLivenessMonitor}).
 *
 * This patches `invoke` in place rather than re-wrapping in a fresh
 * DynamicStructuredTool. Re-wrapping silently drops everything the adapter
 * configured on the tool it built — `responseFormat: 'content_and_artifact'`
 * (without which artifacts collapse into message content),
 * `metadata.annotations`, and `defaultConfig` (the per-tool timeout) — and a
 * hand-written `func` cannot forward the `RunnableConfig` the adapter's own
 * func threads through to `_callTool`, so callbacks, tracing and abort
 * signals would be lost. Interception keeps all of it and touches only the
 * timing.
 *
 * Mutating is safe here: `client.getTools()` returns tools freshly built for
 * this handle, so nothing else holds a reference to the uninstrumented form.
 *
 * `onEnd` runs in a `finally`, so a throwing or rejecting tool still
 * decrements — otherwise one failed call would silence the probe forever.
 */
export function withInFlightTracking<T extends StructuredToolInterface>(
  tool: T,
  hooks: { onStart: () => void; onEnd: () => void },
): T {
  type Invoke = T['invoke'];
  const original = tool.invoke.bind(tool) as Invoke;

  (tool as { invoke: Invoke }).invoke = (async (input: Parameters<Invoke>[0], config?: Parameters<Invoke>[1]) => {
    hooks.onStart();
    try {
      return await original(input, config);
    } finally {
      hooks.onEnd();
    }
  }) as Invoke;

  return tool;
}

/**
 * Remove `keys` from a tool input schema (Zod object or plain JSON schema).
 * Returns the original schema unchanged when its shape isn't recognized.
 */
function stripSchemaKeys(schema: unknown, keys: string[]): unknown {
  if (!schema || typeof schema !== 'object') return schema;

  // Zod object schema — use .omit() so validation stays intact.
  const zodSchema = schema as { omit?: (mask: Record<string, true>) => unknown; _def?: unknown };
  if (typeof zodSchema.omit === 'function' && zodSchema._def) {
    try {
      const mask: Record<string, true> = {};
      for (const k of keys) mask[k] = true;
      return zodSchema.omit(mask);
    } catch {
      return schema;
    }
  }

  // Plain JSON schema object — shallow-clone and drop the keys.
  const json = schema as { properties?: Record<string, unknown>; required?: string[] };
  if (json.properties && typeof json.properties === 'object') {
    const properties = { ...json.properties };
    for (const k of keys) delete properties[k];
    const required = Array.isArray(json.required) ? json.required.filter((r) => !keys.includes(r)) : json.required;
    return { ...json, properties, ...(required !== undefined ? { required } : {}) };
  }

  return schema;
}

/**
 * Wrap a tool so that named arguments are stripped from the LLM-visible
 * schema and injected from ambient context at invoke time.
 *
 * Confused-deputy hygiene for sensitive parameters (auth tokens, tenant
 * pinning): the model can never see, fill, or fabricate the injected
 * arguments — they exist only between the agent runtime and the tool.
 *
 *   const wrapped = withInjectedArgs(dbTool, () => ({
 *     stdb_workos_token: this.getCallerToken('databricks'),
 *   }));
 *
 * Injected values may be promises; they're awaited before the call. The
 * injected keys are discovered by probing `inject()` once at wrap time
 * (values are discarded unawaited); pass `opts.keys` to skip the probe.
 * Injected values are NEVER logged.
 *
 * @param tool - The tool to wrap (e.g. from {@link createMcpTools}).
 * @param inject - Produces the arguments to merge in at invoke time.
 * @param opts.keys - Explicit key names to strip from the LLM-visible schema.
 */
export function withInjectedArgs(
  tool: StructuredToolInterface,
  inject: () => Record<string, unknown>,
  opts?: { keys?: string[] },
): StructuredToolInterface {
  let keys = opts?.keys;
  if (!keys) {
    try {
      keys = Object.keys(inject() ?? {});
    } catch {
      keys = [];
    }
  }
  if (keys.length === 0) {
    console.warn(`[agent-sdk] withInjectedArgs(${tool.name}): no keys to inject — returning tool unwrapped`);
    return tool;
  }

  const schema = stripSchemaKeys((tool as { schema?: unknown }).schema, keys);

  return new DynamicStructuredTool({
    name: tool.name,
    description: tool.description ?? '',
    schema: schema as any,
    func: async (llmArgs: Record<string, unknown>) => {
      const injected: Record<string, unknown> = {};
      const produced = inject() ?? {};
      for (const k of keys!) {
        injected[k] = await produced[k];
      }
      // llmArgs last would let the model override injected values — never
      // allow that; injected args win.
      return tool.invoke({ ...llmArgs, ...injected });
    },
  });
}
