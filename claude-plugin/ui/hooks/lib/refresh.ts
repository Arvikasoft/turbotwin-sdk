import { json, mcp, PAUSED } from './mcp'
import type { McpCall } from './mcp'

/**
 * One refresh tick, shared by every feature: get_connection_status and get_project_config,
 * parsed. `status` is undefined while the MCP does not answer. `focuses()` is the
 * my_player_focuses view, read at most once per tick and only when a feature asks for it.
 * `live` is false while the login is broken or no module is connected: then `config` is {},
 * `focuses()` is [], and a feature calls no other tool (see below). `call` is the tick's own
 * (gated: an allow-listed tool only) for a feature's further reads: `mcp(call, ...)`, never
 * `$.mcp.call`. `paused`: get_connection_status has no allow rule, so the tick read nothing.
 */
export type Snapshot = { status: any; config: any; live: boolean; focuses: () => Promise<any[]>; call: McpCall; paused: boolean }

// Every tool polled here reads the MCP's local subscription cache: the MCP subscribes a polled
// table on its first read and keeps it while the polls go on (released 5 minutes after the last),
// so a tick costs no server read after the first read of each table (presence_state is read
// one-off, one row, once per new presence id). But every tool except
// get_connection_status first passes the MCP's gate (session.ts beforeTool), which re-syncs
// (WorkOS refresh POSTs, platform HTTP, socket dials) whenever the token is missing or
// expired, past the MCP's own 30/60/120/300 s retry backoff. So a tick calls only the ungated
// get_connection_status until it reports `auth: 'ok'` and a connected module: a broken login
// costs at most one re-sync (it sets `auth`), and the MCP's own retry brings the tick back.
// Never poll query_temporal: it is a server-side /sql query.
// A tick calls only allow-listed tools (gated() in mcp.ts): without a rule the call would open a
// permission dialog every 5 s, or be refused in -p. /tt-ui-setup prints the rules.
export const POLL_MS = 5000

const features: Array<(snap: Snapshot) => Promise<unknown>> = []

/**
 * Subscribes a feature to the one refresh loop, from its own
 * `on('session.start', { isInteractive: [true, false] }, ...)` hook: `onRefresh(snap => refresh($, snap))`.
 * The closure keeps `$` in the feature's file, which is the only place the engine lets it go.
 */
export function onRefresh(refresh: (snap: Snapshot) => Promise<unknown>) {
  features.push(refresh)
}

/** One tick: reads the snapshot once and hands it to every feature; one feature's failure never stops another's. `call` is gated. */
export async function refreshAll(call: McpCall) {
  const first = await mcp(call, 'get_connection_status')
  const status = json(first)
  const live = status?.auth === 'ok' && Object.values(status.modules ?? {}).some((m: any) => m?.isConnected)
  let focuses: Promise<any[]> | undefined
  const snap: Snapshot = {
    call,
    paused: first.text === PAUSED,
    status,
    config: (live && json(await mcp(call, 'get_project_config'))) || {},
    live,
    // query_table cannot filter a u64 column by string: the caller finds its presence in the rows.
    focuses: () =>
      (focuses ??= live ? mcp(call, 'query_table', { tableName: 'my_player_focuses', limit: 500 }).then(r => json(r)?.rows ?? []) : Promise.resolve([])),
  }
  await Promise.allSettled(features.map(refresh => refresh(snap)))
}
