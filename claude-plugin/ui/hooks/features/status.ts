import { atom, read, update } from 'claude-code'
import type { EngineInterface, On } from 'claude-code'

import { onRefresh } from '../lib/refresh'
import type { Snapshot } from '../lib/refresh'

// In $.state, not a module variable: a hot reload would toast every pending action again.
const actionsSeen = atom({ plugin: 'turbotwin', key: 'actionsSeen' } as const, [])

let wasConnected = false
let boundTo: string | undefined

/**
 * The status line, a toast when the bound org/project changes, and the MCP's `actions` as toasts. The only caller of $.ui.status.
 * The line names no org or project: the band's TT row (target.tsx) shows them, with a Change button the status line cannot hold.
 */
async function refresh($: EngineInterface, { status: s, config: c, paused }: Snapshot) {
  // No allow rule for the tick's reads: one quiet line instead of a dialog every 5 s.
  if (paused) {
    $.ui.status('TT paused · /tt-ui-setup')
    return
  }
  if (!s) {
    // Quiet until the server answered once, so a session without TurboTwin shows nothing.
    $.ui.status(wasConnected ? 'TurboTwin: MCP not connected' : undefined)
    return
  }
  wasConnected = true

  // Only a config that names an org: a failed or not-yet-connected one is no change of target.
  const org = c.orgName ?? c.orgId
  if (org != null) {
    const where = `${org}/${c.projectName ?? '-'}`
    if (boundTo !== undefined && boundTo !== where) $.ui.toast(`TurboTwin target changed: ${boundTo} → ${where}`)
    boundTo = where
  }

  const modules = Object.values(s.modules ?? {}) as Array<{ isConnected?: boolean; schemaDrift?: unknown }>
  const up = modules.filter(m => m.isConnected).length
  const host = typeof s.server === 'string' ? s.server.replace(/^\w+:\/\//, '').replace(/\/.*$/, '') : 'no server'
  const problems = [
    s.auth !== 'ok' ? `auth: ${String(s.auth).slice(0, 40)}` : '',
    modules.some(m => m.schemaDrift) ? 'schema drift' : '',
  ].filter(Boolean)
  $.ui.status([`TT ${host}`, `${up}/${modules.length} modules`, ...problems].join(' · '))

  const seen = await read($, actionsSeen)
  const fresh = ((s.actions ?? []) as string[]).filter(a => !seen.includes(a))
  if (fresh.length > 0) {
    await update($, actionsSeen, old => [...(old ?? []), ...fresh])
    for (const a of fresh) $.ui.toast(a)
  }
}

export function statusHooks(on: On) {
  on('session.start', { isInteractive: [true, false] }, async ($, e, next) => {
    onRefresh(snap => refresh($, snap))
    return next(e)
  })
}
