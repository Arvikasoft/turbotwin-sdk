import type { McpToolResult, ToolCallResult } from 'claude-code'

// The engine follows `$` only into functions of the same file, never across an import:
// these helpers take a closure over the one $ call they need. A feature's reads on a press go
// through its three-line shim (`function tt($, tool, args)`, passing `(s, t, a) => $.mcp.call(s, t, a)`);
// its reads on the tick through the Snapshot's gated `call`.

// register.tsx asks $.mcp.connect('turbotwin') for the plugin's own server name (useServer). Until it
// answers, these spellings: a project's .mcp.json server `turbotwin` (the monorepo's .claude/dev.mcp.json),
// then the installed plugin's in its tool-name spelling.
const SERVERS = ['turbotwin', 'plugin_turbotwin_turbotwin'] as const
// A tool missing from the server: the engine checks the session's tool list before it calls and
// throws this, for a tool the server lacks (an older one) and for a server that is not connected
// alike. A stale tool list instead reaches the server, whose MCP SDK answers isError -32602.
const NOT_LISTED = /no connected MCP tool/
const MISSING = /\bTool \S+ not found\b/
const hint = (tool: string) =>
  `${tool} is missing from the TurboTwin MCP server: update the plugin (claude plugin update turbotwin@turbotwin, then /reload-plugins).`
/** A TurboTwin tool as the model and the hooks name it, under either server spelling. */
export const TT_TOOL = /^mcp__(plugin_turbotwin_)?turbotwin__/

export type McpCall = (server: string, tool: string, args: Record<string, unknown>) => Promise<McpToolResult>
export type ToolCaller = (input: Record<string, unknown>) => Promise<ToolCallResult>
export type ToolChecker = (input: { tool: string; input: unknown }) => Promise<{ decision: string }>
/** `last`: the answer's last content block. The MCP puts a "not loaded" note in a block of its own before the answer. */
export type Reply = { ok: boolean; text: string; last?: string }

let server: string | undefined

/** The server name $.mcp.connect answered: every later call goes there. */
export function useServer(name: string) {
  server = name
}

/** A TurboTwin tool as the model and the permission rules name it; connect answers the /mcp spelling (plugin:turbotwin:turbotwin), and a tool name has no ':'. */
export const toolName = (tool: string, s = server ?? SERVERS[0]) => `mcp__${s.replace(/[^A-Za-z0-9_-]/g, '_')}__${tool}`

/** A refused call, with the hint first: a pane note keeps only its first 200 characters. */
const refusal = (tool: string, why: string) => `TurboTwin: ${tool} was refused (please run /tt-ui-setup): ${oneLine(why).slice(0, 160)}`

/** What a call the hooks make by themselves (the timer, the camera guard) answers when no allow rule lets it run. */
export const PAUSED = 'TurboTwin UI paused: its read tools have no allow rule. Run /tt-ui-setup.'

/**
 * A call for the hooks' own reads: it runs only when the permission check answers `allow` (an allow
 * rule), else it rejects with PAUSED. A plugin's call without a rule opens a dialog in the default,
 * acceptEdits and plan modes (a 5 s timer would open one every tick) and is refused in -p.
 * From a file that holds `$`: `gated(i => $.tool.check(i), (s, t, a) => $.mcp.call(s, t, a))`.
 */
export function gated(check: ToolChecker, call: McpCall): McpCall {
  return async (s, t, a) => {
    const { decision } = await check({ tool: toolName(t, s), input: a })
    if (decision !== 'allow') throw new Error(PAUSED)
    return call(s, t, a)
  }
}

/** Calls a TurboTwin tool through `call` ($.mcp.call, or gated() for the hooks' own reads). */
export async function mcp(call: McpCall, tool: string, args: Record<string, unknown> = {}): Promise<Reply> {
  for (const s of server ? [server] : SERVERS) {
    try {
      const r = await call(s, tool, args)
      // ??=: a call that set out before $.mcp.connect answered never overwrites its name.
      server ??= s
      const blocks = r.content.map(c => c.text ?? '')
      const text = blocks.join('')
      return r.isError && MISSING.test(text) ? { ok: false, text: hint(tool) } : { ok: !r.isError, text, last: blocks.at(-1) }
    } catch (err) {
      const msg = String(err)
      if (msg.includes(PAUSED)) return { ok: false, text: PAUSED }
      // get_connection_status is in every version: when it is listed, the server is up and lacks `tool`.
      if (NOT_LISTED.test(msg)) {
        if (tool !== 'get_connection_status' && (await isListed(call, s))) return { ok: false, text: hint(tool) }
        continue
      }
      // A refusal (a deny rule, a No in the dialog) says why.
      const refused = /\brefused: ([\s\S]*)$/.exec(msg)?.[1]
      if (refused) return { ok: false, text: refusal(tool, refused) }
    }
  }
  return { ok: false, text: 'The TurboTwin MCP server is not connected.' }
}

const isListed = (call: McpCall, s: string) =>
  call(s, 'get_connection_status', {}).then(
    () => true,
    (err: unknown) => !NOT_LISTED.test(String(err)),
  )

/**
 * A write the person asked for by pressing `label`, run as a tool call that carries their
 * consent. It takes the normal permission path (deny and allow rules, then the dialog in the
 * default modes; auto mode lets a plugin's call through without its classifier): the mod never
 * approves its own calls, because a self-allow would skip the person's deny rules and trusts a
 * plugin name any plugin can claim.
 * Only from a person's action (an onPress, /tt-sign-in): `write(i => $.tool.call(i as never), 'Undo', 'undo_edit', { ... })`.
 * A refused write comes back as `ok: false` with the reason.
 */
export async function write(toolCall: ToolCaller, label: string, tool: string, args: Record<string, unknown>): Promise<Reply> {
  const r = await toolCall({
    tool: toolName(tool),
    ...args,
    consent: `The user chose "${label}" in the TurboTwin UI (${tool}).`,
  })
  if (r.deny !== undefined) return { ok: false, text: refusal(tool, r.deny) }
  return { ok: !r.isError, text: r.text ?? JSON.stringify(r.result) }
}

/** A reply's JSON (a note block before it is skipped), or undefined for an error or a non-JSON answer. */
export function json(r: Reply): any {
  if (!r.ok) return undefined
  for (const t of [r.text, r.last]) {
    try {
      return JSON.parse(t ?? '')
    } catch {
      /* the next */
    }
  }
  return undefined
}

// The registry's own matching (reducer-registry.ts normReducerName): "AddTwin", "add_twin"
// and "addTwin" are one reducer; call_reducer also takes a "module:" prefix, get_reducer_info does not.
export const normReducer = (name: string) => name.slice(name.indexOf(':') + 1).toLowerCase().replace(/_/g, '')

/** call_reducer's params as the registry reads them (an object, or a JSON string of one); undefined for anything else. */
export function namedParams(p: unknown): Record<string, unknown> | undefined {
  if (typeof p === 'string') {
    try {
      p = JSON.parse(p)
    } catch {
      return undefined
    }
  }
  return typeof p === 'object' && p !== null && !Array.isArray(p) ? (p as Record<string, unknown>) : undefined
}

/**
 * Server text on one line, with no control characters: the engine refuses a whole drawing
 * (the band, a pane) when its text holds an ESC, another C0 character or DEL.
 */
export const oneLine = (v: unknown) => String(v).replace(/[\s\u0000-\u001f\u007f]+/g, ' ')

export const short = (id: string) => {
  const s = oneLine(id)
  return s.length > 28 ? `${s.slice(0, 27)}…` : s
}
