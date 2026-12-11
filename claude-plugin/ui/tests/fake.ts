import type { On, RenderElement } from 'claude-code'
import { test as kitTest } from 'claude-code/testing'
import type { TestBody, TestOptions } from 'claude-code/testing'

// The kit's 5 s default is too short on a 2-4 vCPU runner or a loaded machine, so every test gets 30 s.
// A test that must fail fast passes its own timeoutMs.
const TIMEOUT_MS = 30_000

/** The kit's `test`, with a budget a small CI runner keeps. */
export function test(name: string, a: TestBody | TestOptions, b?: TestBody) {
  return typeof a === 'function' ? kitTest(name, { timeoutMs: TIMEOUT_MS }, a) : kitTest(name, { timeoutMs: TIMEOUT_MS, ...a }, b as TestBody)
}

/** A reply the fake server answers with isError and this text (a missing tool, a refusal). */
export const errorReply = (text: string) => ({ __error: text })

/** A tool the session does not list: $.mcp.call throws as the engine does, before any server sees it. */
export const NOT_LISTED = { __notListed: true }

/** The band as the tests mount it. */
export const BAND = {
  component: 'AbovePrompt',
  props: { hasSurvey: false, isCollapsed: false, isWorking: false, maxRows: 6, bodyColumns: 120, scroll: { offset: 0, bodyRows: 6 }, view: {} },
} as const

/** The user's own presence id in the fake server's replies. */
export const ME = '4097'

/**
 * The surface beneath the plugin, in one call: a fake turbotwin MCP server that records
 * each call (`presenceId` is the user's own viewer), a status line, toasts, an empty band,
 * command registration and the tool beneath tool.call, which records each call's arguments.
 * `replies` holds each tool's JSON answer by tool name; a test adds or changes entries
 * (also after the start: the next refresh tick reads them). A tool with no entry answers `did <tool>`,
 * an `errorReply(text)` answers isError, NOT_LISTED throws. `servers` holds each call's server name. `$.mcp.connect`
 * answers not connected (the source repo's case): a test that wants the plugin's server answers it first.
 * `permission.decision` is what `$.tool.check` answers for every tool: 'allow' (the /tt-ui-setup rules) by default.
 */
export function fakeServer(on: On, presenceId: string | null, extra: Record<string, unknown> = {}) {
  const calls: Array<{ tool: string; args: Record<string, unknown> }> = []
  const replies: Record<string, unknown> = {
    get_connection_status: {
      server: 'https://dev.example.cloud',
      auth: 'ok',
      modules: { core: { isConnected: true }, multiplayer: { isConnected: true } },
      presenceId,
      profile: 'house',
      actions: ['Plugin auto-update is off.'],
    },
    get_project_config: { orgId: 'org_1', orgName: 'acme', projectName: 'plant' },
    // The target pane's reads, as the MCP answers them (list_my_orgs and find_my_viewers per their JSON contract).
    list_my_orgs: { profile: 'house', orgs: [{ id: 'org_1', name: 'acme', current: true }] },
    list_projects: { orgName: 'acme', projects: [{ name: 'plant', displayName: 'Plant' }] },
    find_my_viewers: { current: 'house', profiles: [{ profile: 'house', platformDb: 'example-platform', orgId: 'org_1', org: 'acme', viewers: [] }] },
    // A colleague who shares the session focuses another twin: never the band's.
    query_table: {
      rows: [
        { presenceId: '5000', currentTab: 'viewer', focusedTwinId: 'their-twin', selectedTwinIdsJson: '[]' },
        { presenceId: ME, currentTab: 'viewer', focusedTwinId: 'pump-12', selectedTwinIdsJson: '["pump-12","pump-14"]' },
      ],
    },
    ...extra,
  }
  const statuses: Array<string | undefined> = []
  const toasts: string[] = []
  const servers: string[] = []
  on('mcp.call', (_$, e) => {
    calls.push({ tool: e.tool, args: e.args })
    servers.push(e.server)
    const reply = replies[e.tool] as { __error?: string; __notListed?: true } | undefined
    // A deny is how a test hook makes the caller's $.mcp.call reject (a throw only skips the hook).
    if (reply?.__notListed) return { deny: `$.mcp.call: no connected MCP tool "${e.tool}" on a server named "${e.server}"` }
    if (reply?.__error !== undefined) return { value: { content: [{ type: 'text', text: reply.__error }], isError: true } }
    return { value: { content: [{ type: 'text', text: reply ? JSON.stringify(reply) : `did ${e.tool}` }], isError: false } }
  })
  const permission: { decision: 'allow' | 'ask' | 'deny' } = { decision: 'allow' }
  on('tool.check', () => ({ decision: permission.decision }))
  on('mcp.connect', () => ({ value: { isConnected: false, reason: 'unlisted', message: 'turbotwin is not in this plugin.' } }) as const)
  on('ui.status', (_$, e) => {
    statuses.push(e.text)
    return { value: undefined }
  })
  on('ui.toast', (_$, e) => {
    toasts.push(e.text)
    return { value: undefined }
  })
  on('ui.render', ($, e) => h($.ui.resolve(e).Box, {}) as RenderElement)
  on('session.start', (_$, e) => ({ cwd: e.cwd }))
  on('prompt.submit', (_$, e) => ({ text: e.text }))
  // Without an answer here a feature's session.start hook that registers a command is skipped.
  on('command.register', (_$, e) => ({ value: { command: e.name } }))
  const toolCalls: Array<Record<string, unknown>> = []
  // A tool call the UI makes with a press (a switch, a write) answers the same reply as the mcp.call.
  on('tool.call', (_$, e) => {
    toolCalls.push(e as unknown as Record<string, unknown>)
    const reply = replies[String(e.tool).replace(/^mcp__(plugin_turbotwin_)?turbotwin__/, '')]
    return reply === undefined ? { result: 'ok' } : { result: reply, text: JSON.stringify(reply) }
  })
  return Object.assign(calls, { toolCalls, replies, servers, statuses, toasts, permission })
}
