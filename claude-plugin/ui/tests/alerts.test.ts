import { expect, mock } from 'claude-code/testing'
import type { On } from 'claude-code'

import { BAND, fakeServer, test } from './fake'

const status = (database: string) => ({
  auth: 'ok',
  modules: { telemetry: { isConnected: true, database } },
  presenceId: null,
})
const event = (id: string, acknowledgedAt: string | null = null) => ({ id, ruleId: '3', value: '91.5', resolvedAt: null, acknowledgedAt })

/** The alert tables as the MCP's local cache answers query_table, newest event first. Registered before fakeServer, so it answers first. */
function alertTables(on: On) {
  const tables: Record<string, unknown[]> = { alert_event: [event('7')], alert_rule: [{ id: '3', name: 'Pump overheat' }] }
  on('mcp.call', { tool: 'query_table', args: { tableName: /^alert_/ } }, (_$, e) => ({
    value: { content: [{ type: 'text', text: JSON.stringify({ rows: tables[e.args.tableName as string] }) }], isError: false },
  }))
  return tables
}

test('old events never toast; a new event toasts once with its rule name; a new telemetry database only seeds', async ($, on) => {
  const clock = mock.clock(on)
  const tables = alertTables(on)
  const fake = fakeServer(on, null, { get_connection_status: status('acme-plant-telemetry') })
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.settle()
  const ui = await $.ui.mount({ plugin: 'turbotwin', surface: 'terminal', ...BAND })
  expect(await ui.find({ type: 'Text', text: /1 unacknowledged/ })).toBeDefined()
  expect(fake.toasts.filter(t => t.includes('Pump overheat'))).toHaveLength(0)

  tables.alert_event = [event('8'), event('7')]
  await clock.advance(5000)
  await clock.settle()
  expect(await ui.find({ type: 'Text', text: /2 unacknowledged/ })).toBeDefined()
  expect(fake.toasts.filter(t => t.includes('Pump overheat (91.5)'))).toHaveLength(1)
  await clock.advance(5000)
  await clock.settle()
  expect(fake.toasts.filter(t => t.includes('Pump overheat'))).toHaveLength(1)

  // A project switch: the other database's events are old there, even with higher ids.
  fake.replies.get_connection_status = status('acme-other-telemetry')
  tables.alert_event = [event('50'), event('49')]
  await clock.advance(5000)
  await clock.settle()
  expect(await ui.find({ type: 'Text', text: /2 unacknowledged/ })).toBeDefined()
  expect(fake.toasts.filter(t => t.includes('Pump overheat'))).toHaveLength(1)
})

test("a failed telemetry subscription (connected, empty cache) never seeds, so its events don't toast once the retry applies", async ($, on) => {
  const clock = mock.clock(on)
  const tables = alertTables(on)
  tables.alert_event = []
  const failed = { ...status('acme-plant-telemetry'), modules: { telemetry: { isConnected: true, database: 'acme-plant-telemetry', subscriptionError: 'no such table' } } }
  const fake = fakeServer(on, null, { get_connection_status: failed })
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.settle()
  await clock.advance(5000)
  await clock.settle()

  tables.alert_event = [event('8'), event('7')]
  fake.replies.get_connection_status = status('acme-plant-telemetry')
  await clock.advance(5000)
  await clock.settle()
  const ui = await $.ui.mount({ plugin: 'turbotwin', surface: 'terminal', ...BAND })
  expect(await ui.find({ type: 'Text', text: /2 unacknowledged/ })).toBeDefined()
  expect(fake.toasts.filter(t => t.includes('Pump overheat'))).toHaveLength(0)
})

test('Ack acknowledges the newest event and toasts the reply or the refusal; the row hides at zero', async ($, on) => {
  const clock = mock.clock(on)
  const tables = alertTables(on)
  let refusal: string | undefined
  on('tool.call', { tool: /acknowledge_alert_event$/ }, (_$, e, next) => (refusal ? { deny: refusal } : next(e)))
  const fake = fakeServer(on, null, { get_connection_status: status('acme-plant-telemetry') })
  tables.alert_event = [event('8'), event('7'), event('6', '2026-10-03T10:00:00.000Z')]
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.settle()

  for (const surface of ['terminal', 'desktop'] as const) {
    const ui = await $.ui.mount({ plugin: 'turbotwin', surface, ...BAND })
    expect(await ui.find({ type: 'Text', text: /2 unacknowledged/ })).toBeDefined()
    refusal = undefined
    await ui.press({ key: 'alerts:ack' })
    expect(fake.toolCalls.at(-1)).toMatchObject({ tool: 'mcp__turbotwin__acknowledge_alert_event', eventId: '8' })
    expect(String(fake.toolCalls.at(-1)?.consent)).toContain('Ack')
    expect(fake.toasts.at(-1)).toContain('ok')
    refusal = 'the classifier refused this call'
    await ui.press({ key: 'alerts:ack' })
    expect(fake.toasts.at(-1)).toBe('TurboTwin: acknowledge_alert_event was refused (please run /tt-ui-setup): the classifier refused this call')
    await ui.unmount()
  }

  tables.alert_event = [event('8', '2026-10-03T11:00:00.000Z'), event('7', '2026-10-03T11:00:00.000Z')]
  await clock.advance(5000)
  await clock.settle()
  for (const surface of ['terminal', 'desktop'] as const) {
    const ui = await $.ui.mount({ plugin: 'turbotwin', surface, ...BAND })
    expect(await ui.find({ type: 'Text', text: /unacknowledged/ })).toBeUndefined()
    expect(await ui.find({ key: 'alerts:ack' })).toBeUndefined()
    await ui.unmount()
  }
})
