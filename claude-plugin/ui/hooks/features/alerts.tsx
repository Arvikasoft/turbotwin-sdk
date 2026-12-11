import { atom, read, update } from 'claude-code'
import type { EngineInterface, On, RenderElement } from 'claude-code'

import { json, mcp, oneLine, write } from '../lib/mcp'
import { onRefresh } from '../lib/refresh'
import type { Snapshot } from '../lib/refresh'

// alerts: a toast per new alert event and, in the band, the unacknowledged count with an Ack for the newest.

const unacked = atom({ plugin: 'turbotwin', key: 'alertUnacked' } as const, [])
const LIMIT = 50

// The highest event id read from telemetry database `db`; ids are auto_inc, so a higher one is a new event.
let db: string | undefined
let newest: bigint | undefined
let shown = ''

async function refresh($: EngineInterface, { status: s, live, call }: Snapshot) {
  const tel = s?.modules?.telemetry
  // Seeding from an empty cache would toast every old event later: query_table answers alert_event from its applied
  // subscription (the MCP starts it on the first poll) or a one-off read, never an empty cache. A failed standing
  // subscription (an MCP that subscribes telemetry at connect) still reports isConnected, with subscriptionError.
  if (!live || !tel?.isConnected || tel.subscriptionError) return
  // query_table, not list_alert_events: that one needs the numeric project id, which neither snapshot
  // tool reports, and a telemetry database holds one project's events.
  // The newest LIMIT events only: the toasts miss older ones and the count shows "50+".
  const rows = json(await mcp(call, 'query_table', { tableName: 'alert_event', sortBy: 'id', sortOrder: 'desc', limit: LIMIT }))?.rows
  if (!Array.isArray(rows)) return

  // The first read of a telemetry database (session start, project switch) only seeds: old events never toast.
  const after = tel.database === db ? newest : undefined
  const top = rows.length > 0 ? BigInt(rows[0].id) : 0n
  db = tel.database
  newest = after === undefined || top > after ? top : after
  const fresh = after === undefined ? [] : rows.filter(r => BigInt(r.id) > after)
  if (fresh.length > 0) {
    const rules = (json(await mcp(call, 'query_table', { tableName: 'alert_rule', fields: ['id', 'name'], limit: 500 }))?.rows ?? []) as any[]
    // Rule names and values are server text: shown in a toast, never handed to the model.
    for (const r of fresh) {
      const name = rules.find(x => String(x.id) === String(r.ruleId))?.name ?? `rule ${r.ruleId}`
      $.ui.toast(oneLine(`TurboTwin alert: ${name}${r.value ? ` (${r.value})` : ''}`).slice(0, 160))
    }
  }

  const ids = rows.filter(r => r.acknowledgedAt == null).map(r => String(r.id))
  if (ids.join() !== shown) {
    shown = ids.join()
    await update($, unacked, () => ids)
  }
}

export function alertsHooks(on: On) {
  on('session.start', { isInteractive: [true, false] }, async ($, e, next) => {
    onRefresh(snap => refresh($, snap))
    return next(e)
  })

  on('ui.render', { component: 'AbovePrompt' }, async ($, e, next) => {
    if (e.props.hasSurvey) return next(e)
    const ids = await read($, unacked)
    if (ids.length === 0) return next(e)

    const { Box, Text, Button } = $.ui.resolve(e)
    // A write only from the press; acknowledge_alert_event has no allow rule, so a refusal is toasted as given.
    const ack = async () => {
      const r = await write(i => $.tool.call(i as never), 'Ack', 'acknowledge_alert_event', { eventId: ids[0] })
      $.ui.toast(r.text.slice(0, 160))
    }
    return (
      <Box flexDirection="column">
        <Box flexWrap="wrap" columnGap={1}>
          <Text dimColor>Alerts ▸</Text>
          <Text bold>{ids.length >= LIMIT ? `${LIMIT}+` : ids.length} unacknowledged</Text>
          <Button key="alerts:ack" hotkey="a" label="Ack newest" onPress={ack} />
        </Box>
        {await next(e)}
      </Box>
    ) as RenderElement
  })
}
